#define DDD_BUILDING_DLL
#include "c_api.h"
#include "detector.h"
#include "report.h"
#include "strbuf.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

DDD_EXPORT void ddd_free_str(char *s) {
    free(s);
}
