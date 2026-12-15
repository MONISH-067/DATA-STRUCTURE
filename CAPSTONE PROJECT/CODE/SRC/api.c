#ifndef DDD_STATIC
#define DDD_BUILDING_DLL
#endif
#include "api.h"
#include "detect.h"
#include "report.h"
#include "buf.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

struct DddSession {
    volatile int stop_flag;
    ScanResult *last_result;
};

typedef struct PhaseBridgeCtx {
    DddPhaseCallback phase_cb;
    DddProgressJsonCallback progress_cb;
    void *user_data;
} PhaseBridgeCtx;

static void phase_bridge(int phase, const char *status, size_t count, void *ud) {
    PhaseBridgeCtx *ctx = (PhaseBridgeCtx *)ud;
    if (ctx && ctx->phase_cb) {
        ctx->phase_cb(phase, status, (uint64_t)count, ctx->user_data);
    }
}

static void progress_bridge(const DetectorProgress *p, void *ud) {
    PhaseBridgeCtx *ctx = (PhaseBridgeCtx *)ud;
    if (!ctx || !ctx->progress_cb || !p) return;
    char wasted_str[32];
    ddd_format_size(p->wasted_bytes, wasted_str, sizeof(wasted_str));
    char json_buf[512];
    snprintf(
        json_buf, sizeof(json_buf),
        "{\"phase\":%d,\"status\":\"%s\",\"current\":%zu,\"total\":%zu,"
        "\"filesScanned\":%zu,\"dirsScanned\":%zu,"
        "\"duplicates\":%zu,\"groups\":%zu,\"wastedBytes\":%llu,\"wastedStr\":\"%s\","
        "\"bloom\":{\"bits\":%zu,\"k\":%zu,\"items\":%zu,\"fill\":%.2f,\"fp\":%.4f}}",
        p->phase,
        p->status ? p->status : "running",
        p->phase_current,
        p->phase_total,
        p->files_scanned,
        p->dirs_scanned,
        p->duplicates,
        p->groups,
        (unsigned long long)p->wasted_bytes,
        wasted_str,
        p->bloom_bits,
        p->bloom_k,
        p->bloom_items,
        p->bloom_fill,
        p->bloom_fp
    );
    ctx->progress_cb(json_buf, ctx->user_data);
}

static int str_eq_ci(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

DDD_EXPORT DddSession *ddd_session_create(void) {
    DddSession *s = (DddSession *)calloc(1, sizeof(DddSession));
    return s;
}

DDD_EXPORT void ddd_session_request_stop(DddSession *sess) {
    if (sess) sess->stop_flag = 1;
}

DDD_EXPORT void ddd_session_destroy(DddSession *sess) {
    if (!sess) return;
    scan_result_destroy(sess->last_result);
    free(sess);
}

static char *scan_result_to_gui_json(const ScanResult *res) {
    DddStrBuf sb;
    sb_init(&sb, 4096);

    char wasted_str[32];
    ddd_format_size(res->total_wasted_bytes, wasted_str, sizeof(wasted_str));

    sb_append(&sb, "{");
    sb_appendf(&sb, "\"filesScanned\":%zu,", res->total_files_scanned);
    sb_appendf(&sb, "\"dirsScanned\":%zu,", res->total_dirs_scanned);
    sb_appendf(&sb, "\"filesSkipped\":%zu,", res->total_files_skipped);
    sb_appendf(&sb, "\"uniqueFiles\":%zu,", res->total_unique_files);
    sb_appendf(&sb, "\"duplicates\":%zu,", res->total_duplicates);
    sb_appendf(&sb, "\"groups\":%zu,", res->group_count);
    sb_appendf(&sb, "\"wastedBytes\":%llu,", (unsigned long long)res->total_wasted_bytes);
    sb_append(&sb, "\"wastedStr\":");
    sb_append_json_str(&sb, wasted_str);
    sb_appendf(&sb, ",\"elapsedSec\":%.3f,", res->elapsed_seconds);

    sb_append(&sb, "\"bloom\":{");
    sb_appendf(&sb, "\"bits\":%zu,", res->bloom_bits);
    sb_appendf(&sb, "\"k\":%zu,", res->bloom_k);
    sb_appendf(&sb, "\"items\":%zu,", res->bloom_items);
    sb_appendf(&sb, "\"fill\":%.2f,", res->bloom_fill_ratio * 100.0);
    sb_appendf(&sb, "\"fp\":%.4f", res->bloom_fp_rate * 100.0);
    sb_append(&sb, "},");

    sb_append(&sb, "\"groupData\":[");
    for (size_t i = 0; i < res->group_count; i++) {
        const DuplicateGroup *g = res->groups[i];
        char fsize_str[32], gwasted_str[32];
        ddd_format_size(g->file_size, fsize_str, sizeof(fsize_str));
        ddd_format_size(g->wasted_bytes, gwasted_str, sizeof(gwasted_str));

        if (i > 0) sb_append(&sb, ",");
        sb_append(&sb, "{");
        sb_append(&sb, "\"hash\":");
        sb_append_json_str(&sb, g->hash_digest);
        sb_appendf(&sb, ",\"size\":%llu,", (unsigned long long)g->file_size);
        sb_append(&sb, "\"sizeStr\":");
        sb_append_json_str(&sb, fsize_str);
        sb_appendf(&sb, ",\"count\":%zu,", g->count);
        sb_appendf(&sb, "\"wasted\":%llu,", (unsigned long long)g->wasted_bytes);
        sb_append(&sb, "\"wastedStr\":");
        sb_append_json_str(&sb, gwasted_str);
        sb_append(&sb, ",\"paths\":[");
        for (size_t j = 0; j < g->count; j++) {
            if (j > 0) sb_append(&sb, ",");
            sb_append_json_str(&sb, g->paths[j]);
        }
        sb_append(&sb, "]}");
    }
    sb_append(&sb, "]}");

    return sb_detach(&sb);
}

DDD_EXPORT char *ddd_session_scan_json_live(
    DddSession *sess,
    const char *root_dir,
    const char *traversal,
    const char *algorithm,
    uint64_t min_size,
    int64_t max_size,
    const char *include_exts,
    const char *exclude_exts,
    int follow_symlinks,
    DddPhaseCallback phase_cb,
    DddProgressJsonCallback progress_cb,
    void *user_data,
    char *err_buf,
    int err_buf_len
) {
    if (!sess) {
        if (err_buf && err_buf_len > 0) snprintf(err_buf, (size_t)err_buf_len, "Null session");
        return NULL;
    }
    sess->stop_flag = 0;
    scan_result_destroy(sess->last_result);
    sess->last_result = NULL;

    DetectorOptions opts;
    detector_options_init(&opts);
    opts.config.min_size = min_size;
    if (max_size >= 0) {
        opts.config.has_max_size = 1;
        opts.config.max_size = (uint64_t)max_size;
    }
    opts.config.follow_symlinks = follow_symlinks ? 1 : 0;
    opts.use_bfs = str_eq_ci(traversal, "bfs") ? 1 : 0;
    opts.algorithm = algorithm ? parse_hash_algorithm(algorithm) : HASH_ALGO_SHA256;

    if (scan_config_set_extensions_csv(&opts.config, include_exts, exclude_exts) != 0) {
        if (err_buf && err_buf_len > 0) snprintf(err_buf, (size_t)err_buf_len, "Out of memory parsing extensions");
        return NULL;
    }

    PhaseBridgeCtx bridge = { phase_cb, progress_cb, user_data };
    opts.on_phase = phase_cb ? phase_bridge : NULL;
    opts.phase_user_data = &bridge;
    opts.on_progress = progress_cb ? progress_bridge : NULL;
    opts.progress_user_data = &bridge;
    opts.stop_flag = &sess->stop_flag;

    char local_err[512] = {0};
    ScanResult *res = detector_scan(root_dir, &opts, local_err, sizeof(local_err));
    scan_config_free_extensions(&opts.config);

    if (!res) {
        if (err_buf && err_buf_len > 0) {
            snprintf(err_buf, (size_t)err_buf_len, "%s", local_err[0] ? local_err : "Scan failed");
        }
        return NULL;
    }

    sess->last_result = res;
    char *json = scan_result_to_gui_json(res);
    if (!json && err_buf && err_buf_len > 0) {
        snprintf(err_buf, (size_t)err_buf_len, "Out of memory serializing scan result");
    }
    return json;
}

DDD_EXPORT char *ddd_session_scan_json(
    DddSession *sess,
    const char *root_dir,
    const char *traversal,
    const char *algorithm,
    uint64_t min_size,
    int64_t max_size,
    const char *include_exts,
    const char *exclude_exts,
    int follow_symlinks,
    DddPhaseCallback phase_cb,
    void *user_data,
    char *err_buf,
    int err_buf_len
) {
    return ddd_session_scan_json_live(
        sess, root_dir, traversal, algorithm, min_size, max_size,
        include_exts, exclude_exts, follow_symlinks,
        phase_cb, NULL, user_data, err_buf, err_buf_len
    );
}

DDD_EXPORT int ddd_session_export(
    DddSession *sess,
    const char *filepath,
    const char *fmt,
    size_t top_n,
    char *err_buf,
    int err_buf_len
) {
    if (!sess || !sess->last_result) {
        if (err_buf && err_buf_len > 0) snprintf(err_buf, (size_t)err_buf_len, "No scan result available");
        return -1;
    }
    return report_save(sess->last_result, filepath, fmt, top_n, err_buf, (err_buf_len > 0) ? (size_t)err_buf_len : 0);
}

DDD_EXPORT char *ddd_session_render_report(DddSession *sess, const char *fmt, size_t top_n) {
    if (!sess || !sess->last_result) return NULL;
    if (!fmt || str_eq_ci(fmt, "text") || str_eq_ci(fmt, "txt")) {
        return report_to_text(sess->last_result, top_n);
    }
    if (str_eq_ci(fmt, "json")) return report_to_json(sess->last_result);
    if (str_eq_ci(fmt, "csv")) return report_to_csv(sess->last_result);
    return NULL;
}

static int remove_regular_file_utf8(const char *path, char *err_buf, size_t err_sz) {
    if (!path || !*path) {
        if (err_buf && err_sz) snprintf(err_buf, err_sz, "Empty path");
        return -1;
    }
#ifdef _WIN32
    int wlen = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    if (wlen <= 0) {
        if (err_buf && err_sz) snprintf(err_buf, err_sz, "Invalid UTF-8 path");
        return -1;
    }
    wchar_t *wp = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!wp) return -1;
    MultiByteToWideChar(CP_UTF8, 0, path, -1, wp, wlen);
    DWORD attr = GetFileAttributesW(wp);
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) {
        free(wp);
        if (err_buf && err_sz) snprintf(err_buf, err_sz, "Not a regular file");
        return -1;
    }
    BOOL ok = DeleteFileW(wp);
    DWORD err = ok ? 0 : GetLastError();
    free(wp);
    if (!ok) {
        if (err_buf && err_sz) snprintf(err_buf, err_sz, "Win32 error %lu", (unsigned long)err);
        return -1;
    }
    return 0;
#else
    struct stat st;
    if (lstat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        if (err_buf && err_sz) snprintf(err_buf, err_sz, "Not a regular file");
        return -1;
    }
    if (unlink(path) != 0) {
        if (err_buf && err_sz) snprintf(err_buf, err_sz, "Unlink failed");
        return -1;
    }
    return 0;
#endif
}

static const char *path_basename_c(const char *p) {
    const char *s1 = strrchr(p, '/');
    const char *s2 = strrchr(p, '\\');
    const char *b = (s1 > s2) ? s1 : s2;
    return b ? (b + 1) : p;
}

DDD_EXPORT char *ddd_delete_paths_json(const char *const *paths, size_t count) {
    DddStrBuf del_sb, err_sb, out_sb;
    sb_init(&del_sb, 256);
    sb_init(&err_sb, 128);
    sb_init(&out_sb, 512);

    size_t del_n = 0, err_n = 0;
    for (size_t i = 0; i < count; i++) {
        char ebuf[128] = {0};
        if (remove_regular_file_utf8(paths[i], ebuf, sizeof(ebuf)) == 0) {
            if (del_n > 0) sb_append(&del_sb, ",");
            sb_append_json_str(&del_sb, paths[i]);
            del_n++;
        } else {
            char full_err[256];
            snprintf(full_err, sizeof(full_err), "%s: %s", path_basename_c(paths[i]), ebuf);
            if (err_n > 0) sb_append(&err_sb, ",");
            sb_append_json_str(&err_sb, full_err);
            err_n++;
        }
    }

    int ok = (err_n > 0 && del_n == 0) ? 0 : 1;
    sb_appendf(&out_sb, "{\"ok\":%s,\"count\":%zu,\"deleted\":[", ok ? "true" : "false", del_n);
    if (del_sb.len > 0 && del_sb.data) sb_append_n(&out_sb, del_sb.data, del_sb.len);
    sb_append(&out_sb, "],\"errors\":[");
    if (err_sb.len > 0 && err_sb.data) sb_append_n(&out_sb, err_sb.data, err_sb.len);
    sb_append(&out_sb, "]");
    if (!ok) {
        sb_append(&out_sb, ",\"error\":\"Failed to delete selected files\"");
    }
    sb_append(&out_sb, "}");

    sb_free(&del_sb);
    sb_free(&err_sb);
    return sb_detach(&out_sb);
}

DDD_EXPORT char *ddd_session_delete_all_json(DddSession *sess) {
    if (!sess || !sess->last_result || sess->last_result->group_count == 0) {
        DddStrBuf sb;
        sb_init(&sb, 64);
        sb_append(&sb, "{\"ok\":false,\"error\":\"No scan results available\"}");
        return sb_detach(&sb);
    }
    const ScanResult *res = sess->last_result;
    size_t cap = 64, total = 0;
    const char **to_del = (const char **)malloc(cap * sizeof(char *));
    if (!to_del) return NULL;
    for (size_t i = 0; i < res->group_count; i++) {
        const DuplicateGroup *g = res->groups[i];
        for (size_t j = 1; j < g->count; j++) {
            if (total == cap) {
                cap *= 2;
                const char **tmp = (const char **)realloc((void *)to_del, cap * sizeof(char *));
                if (!tmp) { free((void *)to_del); return NULL; }
                to_del = tmp;
            }
            to_del[total++] = g->paths[j];
        }
    }
    if (total == 0) {
        free((void *)to_del);
        DddStrBuf sb;
        sb_init(&sb, 64);
        sb_append(&sb, "{\"ok\":false,\"error\":\"No duplicate copies found\"}");
        return sb_detach(&sb);
    }
    char *out = ddd_delete_paths_json(to_del, total);
    free((void *)to_del);
    return out;
}

DDD_EXPORT void ddd_free_str(char *s) {
    free(s);
}
