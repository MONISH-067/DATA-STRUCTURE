#include "report.h"
#include "strbuf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#endif

void ddd_format_commas(uint64_t val, char *out_buf, size_t out_sz) {
    if (!out_buf || out_sz == 0) return;
    char raw[32];
    int len = snprintf(raw, sizeof(raw), "%llu", (unsigned long long)val);
    if (len < 0) {
        out_buf[0] = '\0';
        return;
    }
    char tmp[48];
    int pos = 0;
    for (int i = 0; i < len; i++) {
        if (i > 0 && (len - i) % 3 == 0) tmp[pos++] = ',';
        tmp[pos++] = raw[i];
    }
    tmp[pos] = '\0';
    snprintf(out_buf, out_sz, "%s", tmp);
}

static void get_local_timestamp(char *buf, size_t sz, int iso) {
    time_t now = time(NULL);
    struct tm tm_val;
#ifdef _WIN32
    localtime_s(&tm_val, &now);
#else
    localtime_r(&now, &tm_val);
#endif
    if (iso) {
        strftime(buf, sz, "%Y-%m-%dT%H:%M:%S", &tm_val);
    } else {
        strftime(buf, sz, "%Y-%m-%d %H:%M:%S", &tm_val);
    }
}

char *report_to_text(const ScanResult *res, size_t top_n) {
    if (!res) return NULL;
    DddStrBuf sb;
    sb_init(&sb, 4096);

    char ts[32];
    get_local_timestamp(ts, sizeof(ts), 0);

    char c_scanned[48], c_dirs[48], c_skipped[48], c_unique[48];
    char c_dups[48], c_groups[48], c_errors[48];
    char c_p1[48], c_p2[48], c_p3[48], c_p4[48];
    char wasted_str[32];

    ddd_format_commas(res->total_files_scanned, c_scanned, sizeof(c_scanned));
    ddd_format_commas(res->total_dirs_scanned, c_dirs, sizeof(c_dirs));
    ddd_format_commas(res->total_files_skipped, c_skipped, sizeof(c_skipped));
    ddd_format_commas(res->total_unique_files, c_unique, sizeof(c_unique));
    ddd_format_commas(res->total_duplicates, c_dups, sizeof(c_dups));
    ddd_format_commas(res->group_count, c_groups, sizeof(c_groups));
    ddd_format_commas(res->scan_error_count, c_errors, sizeof(c_errors));

    ddd_format_commas(res->phase1_size_groups, c_p1, sizeof(c_p1));
    ddd_format_commas(res->phase2_bloom_candidates, c_p2, sizeof(c_p2));
    ddd_format_commas(res->phase3_quick_hash_groups, c_p3, sizeof(c_p3));
    ddd_format_commas(res->phase4_full_hash_groups, c_p4, sizeof(c_p4));
    ddd_format_size(res->total_wasted_bytes, wasted_str, sizeof(wasted_str));

    const char *sep72 = "========================================================================";

    sb_appendf(&sb, "%s\n", sep72);
    sb_append(&sb, "  DATASTRUCTURE DUPLICATE FILE DETECTION SYSTEM REPORT\n");
    sb_appendf(&sb, "  Generated: %s\n", ts);
    sb_appendf(&sb, "%s\n\n", sep72);

    sb_append(&sb, "\xE2\x94\x80\xE2\x94\x80 SCAN SUMMARY \xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\n");
    sb_appendf(&sb, "  Files scanned       : %s\n", c_scanned);
    sb_appendf(&sb, "  Directories scanned : %s\n", c_dirs);
    sb_appendf(&sb, "  Files skipped       : %s\n", c_skipped);
    sb_appendf(&sb, "  Unique files        : %s\n", c_unique);
    sb_appendf(&sb, "  Duplicate files     : %s\n", c_dups);
    sb_appendf(&sb, "  Duplicate groups    : %s\n", c_groups);
    sb_appendf(&sb, "  Wasted disk space   : %s\n", wasted_str);
    sb_appendf(&sb, "  Scan time           : %.2f seconds\n", res->elapsed_seconds);
    sb_appendf(&sb, "  Scan errors         : %s\n\n", c_errors);

    sb_append(&sb, "\xE2\x94\x80\xE2\x94\x80 PIPELINE STATISTICS \xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\n");
    sb_appendf(&sb, "  Phase 1 \xE2\x80\x94 Size groups (\xE2\x89\xA5" "2 files) : %s\n", c_p1);
    sb_appendf(&sb, "  Phase 2 \xE2\x80\x94 Bloom filter candidates : %s\n", c_p2);
    sb_appendf(&sb, "  Phase 3 \xE2\x80\x94 Quick-hash groups       : %s\n", c_p3);
    sb_appendf(&sb, "  Phase 4 \xE2\x80\x94 Full-hash groups (dupes): %s\n\n", c_p4);

    if (res->group_count == 0) {
        sb_append(&sb, "  No duplicate files found!\n");
    } else {
        size_t show = res->group_count;
        if (top_n > 0 && top_n < show) show = top_n;
        sb_appendf(&sb, "\xE2\x94\x80\xE2\x94\x80 DUPLICATE GROUPS (Top %zu) \xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\n\n", show);

        for (size_t i = 0; i < show; i++) {
            const DuplicateGroup *g = res->groups[i];
            char fsize_str[32], gwasted_str[32];
            ddd_format_size(g->file_size, fsize_str, sizeof(fsize_str));
            ddd_format_size(g->wasted_bytes, gwasted_str, sizeof(gwasted_str));
            sb_appendf(&sb, "  Group %zu: %zu copies \xE2\x94\x82 Size: %s \xE2\x94\x82 Wasted: %s\n",
                       i + 1, g->count, fsize_str, gwasted_str);
            sb_appendf(&sb, "  Hash: %s\n", g->hash_digest);
            for (size_t j = 0; j < g->count; j++) {
                sb_appendf(&sb, "    \xE2\x80\xA2 %s\n", g->paths[j]);
            }
            sb_append(&sb, "\n");
        }

        if (res->group_count > show) {
            sb_appendf(&sb, "  ... and %zu more duplicate groups.\n", res->group_count - show);
        }
    }

    if (res->scan_error_count > 0) {
        sb_append(&sb, "\n\xE2\x94\x80\xE2\x94\x80 SCAN ERRORS \xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\n");
        size_t max_errs = res->scan_error_count < 20 ? res->scan_error_count : 20;
        for (size_t i = 0; i < max_errs; i++) {
            sb_appendf(&sb, "  \xE2\x9A\xA0 %s\n", res->scan_errors[i]);
        }
    }

    sb_appendf(&sb, "%s\n", sep72);
    sb_append(&sb, "  End of report\n");
    sb_appendf(&sb, "%s", sep72);

    return sb_detach(&sb);
}

char *report_to_json(const ScanResult *res) {
    if (!res) return NULL;
    DddStrBuf sb;
    sb_init(&sb, 4096);

    char ts[32], wasted_str[32];
    get_local_timestamp(ts, sizeof(ts), 1);
    ddd_format_size(res->total_wasted_bytes, wasted_str, sizeof(wasted_str));

    sb_append(&sb, "{\n");
    sb_append(&sb, "  \"report_date\": ");
    sb_append_json_str(&sb, ts);
    sb_append(&sb, ",\n");

    sb_append(&sb, "  \"summary\": {\n");
    sb_appendf(&sb, "    \"files_scanned\": %zu,\n", res->total_files_scanned);
    sb_appendf(&sb, "    \"dirs_scanned\": %zu,\n", res->total_dirs_scanned);
    sb_appendf(&sb, "    \"files_skipped\": %zu,\n", res->total_files_skipped);
    sb_appendf(&sb, "    \"unique_files\": %zu,\n", res->total_unique_files);
    sb_appendf(&sb, "    \"duplicate_files\": %zu,\n", res->total_duplicates);
    sb_appendf(&sb, "    \"duplicate_groups\": %zu,\n", res->group_count);
    sb_appendf(&sb, "    \"wasted_bytes\": %llu,\n", (unsigned long long)res->total_wasted_bytes);
    sb_append(&sb, "    \"wasted_human\": ");
    sb_append_json_str(&sb, wasted_str);
    sb_append(&sb, ",\n");
    sb_appendf(&sb, "    \"elapsed_seconds\": %.3f\n", res->elapsed_seconds);
    sb_append(&sb, "  },\n");

    sb_append(&sb, "  \"pipeline\": {\n");
    sb_appendf(&sb, "    \"phase1_size_groups\": %zu,\n", res->phase1_size_groups);
    sb_appendf(&sb, "    \"phase2_bloom_candidates\": %zu,\n", res->phase2_bloom_candidates);
    sb_appendf(&sb, "    \"phase3_quick_hash_groups\": %zu,\n", res->phase3_quick_hash_groups);
    sb_appendf(&sb, "    \"phase4_full_hash_groups\": %zu\n", res->phase4_full_hash_groups);
    sb_append(&sb, "  },\n");

    sb_append(&sb, "  \"duplicate_groups\": [\n");
    for (size_t i = 0; i < res->group_count; i++) {
        const DuplicateGroup *g = res->groups[i];
        char fsize_str[32];
        ddd_format_size(g->file_size, fsize_str, sizeof(fsize_str));
        sb_append(&sb, "    {\n");
        sb_append(&sb, "      \"hash\": ");
        sb_append_json_str(&sb, g->hash_digest);
        sb_append(&sb, ",\n");
        sb_appendf(&sb, "      \"file_size\": %llu,\n", (unsigned long long)g->file_size);
        sb_append(&sb, "      \"file_size_human\": ");
        sb_append_json_str(&sb, fsize_str);
        sb_append(&sb, ",\n");
        sb_appendf(&sb, "      \"copies\": %zu,\n", g->count);
        sb_appendf(&sb, "      \"wasted_bytes\": %llu,\n", (unsigned long long)g->wasted_bytes);
        sb_append(&sb, "      \"paths\": [\n");
        for (size_t j = 0; j < g->count; j++) {
            sb_append(&sb, "        ");
            sb_append_json_str(&sb, g->paths[j]);
            if (j + 1 < g->count) sb_append(&sb, ",");
            sb_append(&sb, "\n");
        }
        sb_append(&sb, "      ]\n");
        sb_append(&sb, (i + 1 < res->group_count) ? "    },\n" : "    }\n");
    }
    sb_append(&sb, "  ]\n");
    sb_append(&sb, "}\n");

    return sb_detach(&sb);
}

char *report_to_csv(const ScanResult *res) {
    if (!res) return NULL;
    DddStrBuf sb;
    sb_init(&sb, 4096);

    sb_append(&sb, "Group,Hash,File Size (bytes),File Size,Copies,Wasted (bytes),Wasted,File Path\n");
    for (size_t i = 0; i < res->group_count; i++) {
        const DuplicateGroup *g = res->groups[i];
        char fsize_str[32], gwasted_str[32];
        ddd_format_size(g->file_size, fsize_str, sizeof(fsize_str));
        ddd_format_size(g->wasted_bytes, gwasted_str, sizeof(gwasted_str));
        for (size_t j = 0; j < g->count; j++) {
            sb_appendf(&sb, "%zu,", i + 1);
            sb_append_csv_field(&sb, g->hash_digest);
            sb_appendf(&sb, ",%llu,", (unsigned long long)g->file_size);
            sb_append_csv_field(&sb, fsize_str);
            sb_appendf(&sb, ",%zu,%llu,", g->count, (unsigned long long)g->wasted_bytes);
            sb_append_csv_field(&sb, gwasted_str);
            sb_append(&sb, ",");
            sb_append_csv_field(&sb, g->paths[j]);
            sb_append(&sb, "\n");
        }
    }
    return sb_detach(&sb);
}

static FILE *open_utf8_write(const char *path) {
#ifdef _WIN32
    int wlen = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    if (wlen <= 0) return fopen(path, "wb");
    wchar_t *wpath = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!wpath) return NULL;
    MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, wlen);
    FILE *fp = _wfopen(wpath, L"wb");
    free(wpath);
    return fp;
#else
    return fopen(path, "wb");
#endif
}

int report_save(const ScanResult *res, const char *filepath, const char *fmt, size_t top_n, char *err_buf, size_t err_sz) {
    if (!res || !filepath || !*filepath) {
        if (err_buf && err_sz > 0) snprintf(err_buf, err_sz, "Invalid report arguments");
        return -1;
    }
    char *content = NULL;
    if (!fmt || strcmp(fmt, "text") == 0 || strcmp(fmt, "txt") == 0) {
        content = report_to_text(res, top_n);
    } else if (strcmp(fmt, "json") == 0) {
        content = report_to_json(res);
    } else if (strcmp(fmt, "csv") == 0) {
        content = report_to_csv(res);
    } else {
        if (err_buf && err_sz > 0) snprintf(err_buf, err_sz, "Unsupported format: %s", fmt);
        return -1;
    }

    if (!content) {
        if (err_buf && err_sz > 0) snprintf(err_buf, err_sz, "Out of memory generating report");
        return -1;
    }

    FILE *fp = open_utf8_write(filepath);
    if (!fp) {
        free(content);
        if (err_buf && err_sz > 0) snprintf(err_buf, err_sz, "Cannot open file for writing: %s", filepath);
        return -1;
    }
    size_t len = strlen(content);
    size_t written = fwrite(content, 1, len, fp);
    fclose(fp);
    free(content);

    if (written != len) {
        if (err_buf && err_sz > 0) snprintf(err_buf, err_sz, "Short write while saving report");
        return -1;
    }
    return 0;
}
