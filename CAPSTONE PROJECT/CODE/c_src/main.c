#include "detector.h"
#include "report.h"
#include "walker.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#endif

static void print_usage(const char *prog) {
    printf(
        "usage: %s [-h] [-t {dfs,bfs}] [--min-size MIN_SIZE] [--max-size MAX_SIZE]\n"
        "       [--include-ext INCLUDE_EXT] [--exclude-ext EXCLUDE_EXT] [-k TOP]\n"
        "       [-o EXPORT] [-f {text,json,csv}] [--algorithm {sha256,md5,sha1}]\n"
        "       [--follow-symlinks] [--show-bloom-stats]\n"
        "       directory\n\n"
        "Datastructure Duplicate File Detection System (C Engine) -- Find & report duplicate files.\n\n"
        "positional arguments:\n"
        "  directory             Root directory to scan for duplicate files\n\n"
        "options:\n"
        "  -h, --help            show this help message and exit\n"
        "  -t, --traversal {dfs,bfs}\n"
        "                        Directory traversal strategy (default: dfs)\n"
        "  --min-size MIN_SIZE   Minimum file size in bytes (default: 1)\n"
        "  --max-size MAX_SIZE   Maximum file size in bytes (default: unlimited)\n"
        "  --include-ext INCLUDE_EXT\n"
        "                        Comma-separated extensions to include (e.g., .jpg,.png)\n"
        "  --exclude-ext EXCLUDE_EXT\n"
        "                        Comma-separated extensions to exclude (e.g., .tmp,.log)\n"
        "  -k, --top TOP         Show only the top N duplicate groups\n"
        "  -o, --export EXPORT   Export report to a file path\n"
        "  -f, --format {text,json,csv}\n"
        "                        Report export format (default: text)\n"
        "  --algorithm {sha256,md5,sha1}\n"
        "                        Hash algorithm for content verification (default: sha256)\n"
        "  --follow-symlinks     Follow symbolic links during traversal\n"
        "  --show-bloom-stats    Display Bloom filter diagnostics\n",
        prog
    );
}

static int parse_u64(const char *s, uint64_t *out) {
    if (!s || !*s || *s == '-') return -1;
    errno = 0;
    char *end = NULL;
    unsigned long long v = strtoull(s, &end, 10);
    if (errno != 0 || !end || *end != '\0') return -1;
    *out = (uint64_t)v;
    return 0;
}

static int str_eq_ci(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

static void str_upper(const char *in, char *out, size_t sz) {
    size_t i = 0;
    for (; in[i] && i < sz - 1; i++) out[i] = (char)toupper((unsigned char)in[i]);
    out[i] = '\0';
}

#ifdef _WIN32
static char **get_utf8_argv(int *out_argc) {
    int wargc = 0;
    LPWSTR *wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    if (!wargv) return NULL;
    char **argv = (char **)calloc((size_t)wargc, sizeof(char *));
    if (!argv) { LocalFree(wargv); return NULL; }
    for (int i = 0; i < wargc; i++) {
        int len = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, NULL, 0, NULL, NULL);
        argv[i] = (char *)malloc((size_t)(len > 0 ? len : 1));
        if (argv[i]) WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, argv[i], len, NULL, NULL);
    }
    LocalFree(wargv);
    *out_argc = wargc;
    return argv;
}

static void free_utf8_argv(char **argv, int argc) {
    if (!argv) return;
    for (int i = 0; i < argc; i++) free(argv[i]);
    free(argv);
}
#endif

static int run_cli(int argc, char **argv) {
    const char *directory = NULL;
    const char *traversal = "dfs";
    uint64_t min_size = 1;
    int has_max_size = 0;
    uint64_t max_size = 0;
    const char *include_ext = NULL;
    const char *exclude_ext = NULL;
    size_t top_n = 0;
    const char *export_path = NULL;
    const char *fmt = "text";
    const char *algo_str = "sha256";
    int follow_symlinks = 0;
    int show_bloom = 0;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        } else if (strcmp(a, "-t") == 0 || strcmp(a, "--traversal") == 0) {
            if (++i >= argc) { fprintf(stderr, "Error: %s requires a value\n", a); return 2; }
            traversal = argv[i];
            if (!str_eq_ci(traversal, "dfs") && !str_eq_ci(traversal, "bfs")) {
                fprintf(stderr, "Error: invalid traversal '%s' (choose dfs or bfs)\n", traversal);
                return 2;
            }
        } else if (strcmp(a, "--min-size") == 0) {
            if (++i >= argc || parse_u64(argv[i], &min_size) != 0) {
                fprintf(stderr, "Error: invalid --min-size\n"); return 2;
            }
        } else if (strcmp(a, "--max-size") == 0) {
            if (++i >= argc || parse_u64(argv[i], &max_size) != 0) {
                fprintf(stderr, "Error: invalid --max-size\n"); return 2;
            }
            has_max_size = 1;
        } else if (strcmp(a, "--include-ext") == 0) {
            if (++i >= argc) { fprintf(stderr, "Error: --include-ext requires a value\n"); return 2; }
            include_ext = argv[i];
        } else if (strcmp(a, "--exclude-ext") == 0) {
            if (++i >= argc) { fprintf(stderr, "Error: --exclude-ext requires a value\n"); return 2; }
            exclude_ext = argv[i];
        } else if (strcmp(a, "-k") == 0 || strcmp(a, "--top") == 0) {
            uint64_t tmp = 0;
            if (++i >= argc || parse_u64(argv[i], &tmp) != 0) {
                fprintf(stderr, "Error: invalid --top value\n"); return 2;
            }
            top_n = (size_t)tmp;
        } else if (strcmp(a, "-o") == 0 || strcmp(a, "--export") == 0) {
            if (++i >= argc) { fprintf(stderr, "Error: %s requires a path\n", a); return 2; }
            export_path = argv[i];
        } else if (strcmp(a, "-f") == 0 || strcmp(a, "--format") == 0) {
            if (++i >= argc) { fprintf(stderr, "Error: %s requires a value\n", a); return 2; }
            fmt = argv[i];
            if (!str_eq_ci(fmt, "text") && !str_eq_ci(fmt, "json") && !str_eq_ci(fmt, "csv")) {
                fprintf(stderr, "Error: invalid format '%s' (choose text, json, csv)\n", fmt);
                return 2;
            }
        } else if (strcmp(a, "--algorithm") == 0) {
            if (++i >= argc) { fprintf(stderr, "Error: --algorithm requires a value\n"); return 2; }
            algo_str = argv[i];
            if (!str_eq_ci(algo_str, "sha256") && !str_eq_ci(algo_str, "md5") && !str_eq_ci(algo_str, "sha1")) {
                fprintf(stderr, "Error: invalid algorithm '%s' (choose sha256, md5, sha1)\n", algo_str);
                return 2;
            }
        } else if (strcmp(a, "--follow-symlinks") == 0) {
            follow_symlinks = 1;
        } else if (strcmp(a, "--show-bloom-stats") == 0) {
            show_bloom = 1;
        } else if (a[0] == '-') {
            fprintf(stderr, "Error: unrecognized argument '%s'\n", a);
            return 2;
        } else {
            if (!directory) directory = a;
            else { fprintf(stderr, "Error: unexpected positional argument '%s'\n", a); return 2; }
        }
    }

    if (!directory) {
        print_usage(argv[0]);
        fprintf(stderr, "\nError: the following arguments are required: directory\n");
        return 2;
    }

    char abs_dir[4096];
    if (ddd_abspath(directory, abs_dir, sizeof(abs_dir)) != 0 || !ddd_is_dir(abs_dir)) {
        fprintf(stderr, "\xE2\x9D\x8C Error: Not a valid directory: %s\n", directory);
        return 1;
    }

    DetectorOptions opts;
    detector_options_init(&opts);
    opts.config.min_size = min_size;
    opts.config.has_max_size = has_max_size;
    opts.config.max_size = max_size;
    opts.config.follow_symlinks = follow_symlinks;
    opts.use_bfs = str_eq_ci(traversal, "bfs") ? 1 : 0;
    opts.algorithm = parse_hash_algorithm(algo_str);

    if (scan_config_set_extensions_csv(&opts.config, include_ext, exclude_ext) != 0) {
        fprintf(stderr, "Error: failed parsing extension filters\n");
        return 1;
    }

    char trav_upper[16], algo_upper[16], min_sz_str[32];
    str_upper(traversal, trav_upper, sizeof(trav_upper));
    str_upper(algo_str, algo_upper, sizeof(algo_upper));
    ddd_format_size(min_size, min_sz_str, sizeof(min_sz_str));

    printf("\xF0\x9F\x94\x8D Scanning: %s\n", abs_dir);
    printf("   Traversal: %s | Hash: %s\n", trav_upper, algo_upper);
    printf("   Min size: %s | Follow symlinks: %s\n\n", min_sz_str, follow_symlinks ? "True" : "False");

    char err_buf[512] = {0};
    ScanResult *res = detector_scan(abs_dir, &opts, err_buf, sizeof(err_buf));
    scan_config_free_extensions(&opts.config);

    if (!res) {
        fprintf(stderr, "\xE2\x9D\x8C Error: %s\n", err_buf[0] ? err_buf : "Scan failed");
        return 1;
    }

    char *text_rep = report_to_text(res, top_n);
    if (text_rep) {
        printf("%s\n", text_rep);
        free(text_rep);
    }

    if (show_bloom) {
        char c_bits[48], c_bytes[48], c_items[48];
        ddd_format_commas(res->bloom_bits, c_bits, sizeof(c_bits));
        ddd_format_commas(res->bloom_bits / 8, c_bytes, sizeof(c_bytes));
        ddd_format_commas(res->bloom_items, c_items, sizeof(c_items));
        printf("\n\xE2\x94\x80\xE2\x94\x80 BLOOM FILTER DIAGNOSTICS \xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\n");
        printf("  Bit array size   : %s bits (%s bytes)\n", c_bits, c_bytes);
        printf("  Hash functions   : %zu\n", res->bloom_k);
        printf("  Items inserted   : %s\n", c_items);
        printf("  Fill ratio       : %.2f%%\n", res->bloom_fill_ratio * 100.0);
        printf("  Est. FP rate     : %.4f%%\n\n", res->bloom_fp_rate * 100.0);
    }

    if (res->group_count > 0) {
        DuplicateGroup *top3[3] = {0};
        size_t got = detector_get_top_k(res, 3, top3);
        if (got > 0) {
            printf("\n\xE2\x94\x80\xE2\x94\x80 TOP SPACE-WASTERS (via Max-Heap) \xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\n");
            for (size_t i = 0; i < got; i++) {
                char w_str[32], s_str[32];
                ddd_format_size(top3[i]->wasted_bytes, w_str, sizeof(w_str));
                ddd_format_size(top3[i]->file_size, s_str, sizeof(s_str));
                printf("  #%zu: %s wasted (%zu copies of %s file)\n", i + 1, w_str, top3[i]->count, s_str);
            }
        }
    }

    if (export_path) {
        char lower_fmt[16];
        size_t fi = 0;
        for (; fmt[fi] && fi < sizeof(lower_fmt) - 1; fi++) {
            lower_fmt[fi] = (char)tolower((unsigned char)fmt[fi]);
        }
        lower_fmt[fi] = '\0';

        char exp_err[512] = {0};
        if (report_save(res, export_path, lower_fmt, top_n, exp_err, sizeof(exp_err)) != 0) {
            fprintf(stderr, "\xE2\x9D\x8C Export failed: %s\n", exp_err);
            scan_result_destroy(res);
            return 1;
        }
        printf("\n\xF0\x9F\x93\x84 Report exported to: %s\n", export_path);
    }

    if (res->total_duplicates > 0) {
        char c_dups[48], c_grps[48], w_str[32];
        ddd_format_commas(res->total_duplicates, c_dups, sizeof(c_dups));
        ddd_format_commas(res->group_count, c_grps, sizeof(c_grps));
        ddd_format_size(res->total_wasted_bytes, w_str, sizeof(w_str));
        printf("\n\xE2\x9A\xA0\xEF\xB8\x8F  Found %s duplicate files in %s groups\n", c_dups, c_grps);
        printf("   Potential space savings: %s\n", w_str);
    } else {
        printf("\n\xE2\x9C\x85 No duplicate files found!\n");
    }

    scan_result_destroy(res);
    return 0;
}

int main(int argc, char **argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    int uargc = 0;
    char **uargv = get_utf8_argv(&uargc);
    if (uargv) {
        int rc = run_cli(uargc, uargv);
        free_utf8_argv(uargv, uargc);
        return rc;
    }
#endif
    return run_cli(argc, argv);
}
