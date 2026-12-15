#include "walker.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static const char *DEFAULT_EXCLUDES[] = {
    ".git", "__pycache__", "node_modules", ".DS_Store", "Thumbs.db"
};

void scan_config_init_defaults(ScanConfig *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    cfg->min_size = 0;
    cfg->has_max_size = 0;
    cfg->exclude_patterns = DEFAULT_EXCLUDES;
    cfg->exclude_pattern_count = sizeof(DEFAULT_EXCLUDES) / sizeof(DEFAULT_EXCLUDES[0]);
    cfg->follow_symlinks = 0;
}

static char *w_strdup(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s) + 1;
    char *p = (char *)malloc(len);
    if (p) memcpy(p, s, len);
    return p;
}

/* Simple fnmatch supporting '*' and '?' (case-sensitive on POSIX, exact pattern match) */
static int ddd_fnmatch(const char *pat, const char *str) {
    while (*pat) {
        if (*pat == '*') {
            while (*pat == '*') pat++;
            if (!*pat) return 1;
            while (*str) {
                if (ddd_fnmatch(pat, str)) return 1;
                str++;
            }
            return 0;
        } else if (*pat == '?') {
            if (!*str) return 0;
            pat++; str++;
        } else {
            if (*pat != *str) return 0;
            pat++; str++;
        }
    }
    return *str == '\0';
}

static int should_exclude(const char *name, const ScanConfig *cfg) {
    for (size_t i = 0; i < cfg->exclude_pattern_count; i++) {
        if (ddd_fnmatch(cfg->exclude_patterns[i], name)) return 1;
    }
    return 0;
}

static void extract_ext_lower(const char *name, char *out_ext, size_t out_sz) {
    const char *dot = strrchr(name, '.');
    if (!dot || dot == name) {
        out_ext[0] = '\0';
        return;
    }
    size_t i = 0;
    for (; dot[i] && i < out_sz - 1; i++) {
        out_ext[i] = (char)tolower((unsigned char)dot[i]);
    }
    out_ext[i] = '\0';
}

static int passes_filters(uint64_t size, const char *ext, const ScanConfig *cfg) {
    if (size < cfg->min_size) return 0;
    if (cfg->has_max_size && size > cfg->max_size) return 0;
    if (cfg->include_ext_count > 0) {
        int matched = 0;
        for (size_t i = 0; i < cfg->include_ext_count; i++) {
            if (strcmp(ext, cfg->include_extensions[i]) == 0) {
                matched = 1;
                break;
            }
        }
        if (!matched) return 0;
    }
    if (cfg->exclude_ext_count > 0) {
        for (size_t i = 0; i < cfg->exclude_ext_count; i++) {
            if (strcmp(ext, cfg->exclude_extensions[i]) == 0) return 0;
        }
    }
    return 1;
}

static void stats_add_error(WalkerStats *stats, const char *msg) {
    if (!stats || !msg) return;
    if (stats->error_count == stats->error_cap) {
        size_t nc = stats->error_cap ? stats->error_cap * 2 : 16;
        char **na = (char **)realloc(stats->errors, nc * sizeof(char *));
        if (!na) return;
        stats->errors = na;
        stats->error_cap = nc;
    }
    stats->errors[stats->error_count++] = w_strdup(msg);
}

void walker_stats_free(WalkerStats *stats) {
    if (!stats) return;
    for (size_t i = 0; i < stats->error_count; i++) free(stats->errors[i]);
    free(stats->errors);
    memset(stats, 0, sizeof(*stats));
}

#ifdef _WIN32
static wchar_t *utf8_to_wide(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (n <= 0) return NULL;
    wchar_t *w = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}

static char *wide_to_utf8(const wchar_t *w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (n <= 0) return NULL;
    char *s = (char *)malloc((size_t)n);
    if (s) WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return s;
}

int ddd_abspath(const char *path, char *out_buf, size_t out_sz) {
    wchar_t *wp = utf8_to_wide(path);
    if (!wp) return -1;
    wchar_t wfull[MAX_PATH * 4];
    DWORD len = GetFullPathNameW(wp, MAX_PATH * 4, wfull, NULL);
    free(wp);
    if (len == 0 || len >= MAX_PATH * 4) return -1;
    /* Strip trailing backslash unless drive root like A:\ */
    if (len > 3 && wfull[len - 1] == L'\\') wfull[len - 1] = L'\0';
    char *u8 = wide_to_utf8(wfull);
    if (!u8) return -1;
    snprintf(out_buf, out_sz, "%s", u8);
    free(u8);
    return 0;
}

int ddd_is_dir(const char *path) {
    wchar_t *wp = utf8_to_wide(path);
    if (!wp) return 0;
    DWORD attr = GetFileAttributesW(wp);
    free(wp);
    return (attr != INVALID_FILE_ATTRIBUTES) && (attr & FILE_ATTRIBUTE_DIRECTORY);
}
#else
int ddd_abspath(const char *path, char *out_buf, size_t out_sz) {
    char resolved[4096];
    if (!realpath(path, resolved)) {
        snprintf(out_buf, out_sz, "%s", path);
        return 0;
    }
    snprintf(out_buf, out_sz, "%s", resolved);
    return 0;
}

int ddd_is_dir(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    return S_ISDIR(st.st_mode);
}
#endif

typedef struct {
    char *name;
    char *full_path;
    int is_dir;
    uint64_t size;
} RawEntry;

static int cmp_raw_entry(const void *a, const void *b) {
    const RawEntry *ea = (const RawEntry *)a;
    const RawEntry *eb = (const RawEntry *)b;
    return strcmp(ea->name, eb->name);
}

static int list_dir_entries(const char *dir_path, const ScanConfig *cfg, int sort_entries, RawEntry **out_arr, size_t *out_n, WalkerStats *stats, const volatile int *stop_flag) {
    *out_arr = NULL;
    *out_n = 0;

    size_t cap = 32, cnt = 0;
    RawEntry *arr = (RawEntry *)malloc(cap * sizeof(RawEntry));
    if (!arr) return -1;

#ifdef _WIN32
    size_t plen = strlen(dir_path);
    char *pat_utf8 = (char *)malloc(plen + 8);
    if (!pat_utf8) { free(arr); return -1; }
    if (plen > 0 && (dir_path[plen - 1] == '\\' || dir_path[plen - 1] == '/'))
        snprintf(pat_utf8, plen + 8, "%s*", dir_path);
    else
        snprintf(pat_utf8, plen + 8, "%s\\*", dir_path);

    wchar_t *wpat = utf8_to_wide(pat_utf8);
    free(pat_utf8);
    if (!wpat) { free(arr); return -1; }

    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileExW(wpat, FindExInfoBasic, &fd, FindExSearchNameMatch, NULL, FIND_FIRST_EX_LARGE_FETCH);
    free(wpat);
    if (h == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        if (err != ERROR_FILE_NOT_FOUND && err != ERROR_NO_MORE_FILES) {
            char msg[512];
            snprintf(msg, sizeof(msg), "Cannot open directory %s (Win32 error %lu)", dir_path, (unsigned long)err);
            stats_add_error(stats, msg);
        }
        free(arr);
        return -1;
    }

    do {
        if (stop_flag && *stop_flag) break;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        char *name = wide_to_utf8(fd.cFileName);
        if (!name) continue;
        if (should_exclude(name, cfg)) { free(name); continue; }

        int is_reparse = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        if (is_reparse && !cfg->follow_symlinks) { free(name); continue; }

        size_t flen = plen + strlen(name) + 4;
        char *full = (char *)malloc(flen);
        if (!full) { free(name); continue; }
        if (plen > 0 && (dir_path[plen - 1] == '\\' || dir_path[plen - 1] == '/'))
            snprintf(full, flen, "%s%s", dir_path, name);
        else
            snprintf(full, flen, "%s\\%s", dir_path, name);

        if (cnt == cap) {
            cap *= 2;
            RawEntry *na = (RawEntry *)realloc(arr, cap * sizeof(RawEntry));
            if (!na) { free(name); free(full); break; }
            arr = na;
        }
        arr[cnt].name = name;
        arr[cnt].full_path = full;
        arr[cnt].is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        arr[cnt].size = ((uint64_t)fd.nFileSizeHigh << 32) | (uint64_t)fd.nFileSizeLow;
        cnt++;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
#else
    DIR *dp = opendir(dir_path);
    if (!dp) {
        char msg[512];
        snprintf(msg, sizeof(msg), "Cannot open directory %s: %s", dir_path, strerror(errno));
        stats_add_error(stats, msg);
        free(arr);
        return -1;
    }
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (stop_flag && *stop_flag) break;
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        if (should_exclude(de->d_name, cfg)) continue;
        size_t flen = strlen(dir_path) + strlen(de->d_name) + 4;
        char *full = (char *)malloc(flen);
        snprintf(full, flen, "%s/%s", dir_path, de->d_name);
        struct stat st;
        int rc = cfg->follow_symlinks ? stat(full, &st) : lstat(full, &st);
        if (rc != 0) { free(full); continue; }
        if (!cfg->follow_symlinks && S_ISLNK(st.st_mode)) { free(full); continue; }
        if (cnt == cap) {
            cap *= 2;
            arr = (RawEntry *)realloc(arr, cap * sizeof(RawEntry));
        }
        arr[cnt].name = w_strdup(de->d_name);
        arr[cnt].full_path = full;
        arr[cnt].is_dir = S_ISDIR(st.st_mode);
        arr[cnt].size = (uint64_t)st.st_size;
        cnt++;
    }
    closedir(dp);
#endif

    if (sort_entries && cnt > 1) {
        qsort(arr, cnt, sizeof(RawEntry), cmp_raw_entry);
    }
    *out_arr = arr;
    *out_n = cnt;
    return 0;
}

static void free_raw_entries(RawEntry *arr, size_t n) {
    if (!arr) return;
    for (size_t i = 0; i < n; i++) {
        free(arr[i].name);
        free(arr[i].full_path);
    }
    free(arr);
}

/* BFS using dynamic ring queue */
static int walk_bfs_impl(const char *root, const ScanConfig *cfg, FileVisitFn on_file, void *user_data, WalkerStats *stats, const volatile int *stop_flag) {
    size_t qcap = 64, qhead = 0, qtail = 0, qcount = 0;
    char **queue = (char **)malloc(qcap * sizeof(char *));
    if (!queue) return -1;
    queue[qtail++] = w_strdup(root);
    qcount++;

    while (qcount > 0) {
        if (stop_flag && *stop_flag) break;
        char *cur_dir = queue[qhead];
        qhead = (qhead + 1) % qcap;
        qcount--;

        stats->dirs_scanned++;
        RawEntry *entries = NULL;
        size_t n = 0;
        if (list_dir_entries(cur_dir, cfg, 0, &entries, &n, stats, stop_flag) != 0) {
            free(cur_dir);
            continue;
        }
        free(cur_dir);

        for (size_t i = 0; i < n; i++) {
            if (stop_flag && *stop_flag) break;
            if (entries[i].is_dir) {
                if (qcount == qcap) {
                    size_t ncap = qcap * 2;
                    char **nq = (char **)malloc(ncap * sizeof(char *));
                    for (size_t k = 0; k < qcount; k++) {
                        nq[k] = queue[(qhead + k) % qcap];
                    }
                    free(queue);
                    queue = nq;
                    qcap = ncap;
                    qhead = 0;
                    qtail = qcount;
                }
                queue[qtail] = entries[i].full_path;
                entries[i].full_path = NULL;
                qtail = (qtail + 1) % qcap;
                qcount++;
            } else {
                char ext[64];
                extract_ext_lower(entries[i].name, ext, sizeof(ext));
                if (passes_filters(entries[i].size, ext, cfg)) {
                    stats->files_scanned++;
                    FileInfo fi = { entries[i].full_path, entries[i].size, entries[i].name, ext };
                    on_file(&fi, user_data);
                } else {
                    stats->files_skipped++;
                }
            }
        }
        free_raw_entries(entries, n);
    }

    while (qcount > 0) {
        free(queue[qhead]);
        qhead = (qhead + 1) % qcap;
        qcount--;
    }
    free(queue);
    return (stop_flag && *stop_flag) ? -2 : 0;
}

static int walk_dfs_rec(const char *dir, const ScanConfig *cfg, FileVisitFn on_file, void *user_data, WalkerStats *stats, const volatile int *stop_flag) {
    if (stop_flag && *stop_flag) return -2;
    stats->dirs_scanned++;

    RawEntry *entries = NULL;
    size_t n = 0;
    if (list_dir_entries(dir, cfg, 1, &entries, &n, stats, stop_flag) != 0) {
        return 0;
    }

    for (size_t i = 0; i < n; i++) {
        if (stop_flag && *stop_flag) {
            free_raw_entries(entries, n);
            return -2;
        }
        if (entries[i].is_dir) {
            int rc = walk_dfs_rec(entries[i].full_path, cfg, on_file, user_data, stats, stop_flag);
            if (rc == -2) {
                free_raw_entries(entries, n);
                return -2;
            }
        } else {
            char ext[64];
            extract_ext_lower(entries[i].name, ext, sizeof(ext));
            if (passes_filters(entries[i].size, ext, cfg)) {
                stats->files_scanned++;
                FileInfo fi = { entries[i].full_path, entries[i].size, entries[i].name, ext };
                on_file(&fi, user_data);
            } else {
                stats->files_skipped++;
            }
        }
    }
    free_raw_entries(entries, n);
    return (stop_flag && *stop_flag) ? -2 : 0;
}

int walk_directory(const char *root, int use_bfs, const ScanConfig *cfg, FileVisitFn on_file, void *user_data, WalkerStats *stats, const volatile int *stop_flag) {
    if (!root || !cfg || !on_file || !stats) return -1;
    memset(stats, 0, sizeof(*stats));

    char abs_root[4096];
    if (ddd_abspath(root, abs_root, sizeof(abs_root)) != 0 || !ddd_is_dir(abs_root)) {
        return -1;
    }
    if (use_bfs) {
        return walk_bfs_impl(abs_root, cfg, on_file, user_data, stats, stop_flag);
    } else {
        return walk_dfs_rec(abs_root, cfg, on_file, user_data, stats, stop_flag);
    }
}

static int parse_ext_csv(const char *csv, const char ***out_arr, size_t *out_cnt) {
    *out_arr = NULL;
    *out_cnt = 0;
    if (!csv || !*csv) return 0;

    size_t cap = 8, cnt = 0;
    const char **arr = (const char **)malloc(cap * sizeof(char *));
    if (!arr) return -1;

    const char *p = csv;
    while (*p) {
        while (*p == ',' || isspace((unsigned char)*p)) p++;
        if (!*p) break;
        const char *start = p;
        while (*p && *p != ',') p++;
        const char *end = p;
        while (end > start && isspace((unsigned char)end[-1])) end--;

        size_t tok_len = (size_t)(end - start);
        if (tok_len > 0) {
            int need_dot = (start[0] != '.');
            char *ext = (char *)malloc(tok_len + (size_t)need_dot + 1);
            if (!ext) {
                for (size_t i = 0; i < cnt; i++) free((void *)arr[i]);
                free((void *)arr);
                return -1;
            }
            size_t pos = 0;
            if (need_dot) ext[pos++] = '.';
            for (size_t i = 0; i < tok_len; i++) {
                ext[pos++] = (char)tolower((unsigned char)start[i]);
            }
            ext[pos] = '\0';

            if (cnt == cap) {
                cap *= 2;
                const char **tmp = (const char **)realloc((void *)arr, cap * sizeof(char *));
                if (!tmp) {
                    free(ext);
                    for (size_t i = 0; i < cnt; i++) free((void *)arr[i]);
                    free((void *)arr);
                    return -1;
                }
                arr = tmp;
            }
            arr[cnt++] = ext;
        }
        if (*p == ',') p++;
    }
    if (cnt == 0) {
        free((void *)arr);
        arr = NULL;
    }
    *out_arr = arr;
    *out_cnt = cnt;
    return 0;
}

int scan_config_set_extensions_csv(ScanConfig *cfg, const char *include_csv, const char *exclude_csv) {
    if (!cfg) return -1;
    scan_config_free_extensions(cfg);
    if (parse_ext_csv(include_csv, &cfg->include_extensions, &cfg->include_ext_count) != 0) {
        return -1;
    }
    if (parse_ext_csv(exclude_csv, &cfg->exclude_extensions, &cfg->exclude_ext_count) != 0) {
        scan_config_free_extensions(cfg);
        return -1;
    }
    return 0;
}

void scan_config_free_extensions(ScanConfig *cfg) {
    if (!cfg) return;
    for (size_t i = 0; i < cfg->include_ext_count; i++) free((void *)cfg->include_extensions[i]);
    free((void *)cfg->include_extensions);
    cfg->include_extensions = NULL;
    cfg->include_ext_count = 0;

    for (size_t i = 0; i < cfg->exclude_ext_count; i++) free((void *)cfg->exclude_extensions[i]);
    free((void *)cfg->exclude_extensions);
    cfg->exclude_extensions = NULL;
    cfg->exclude_ext_count = 0;
}
