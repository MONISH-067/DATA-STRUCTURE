#include "detect.h"
#include "heap.h"
#include "sort.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static double ddd_now_sec(void) {
    static LARGE_INTEGER freq = {0};
    LARGE_INTEGER now;
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart / (double)freq.QuadPart;
}
#else
#include <time.h>
static double ddd_now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}
#endif

static char *det_strdup(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s) + 1;
    char *p = (char *)malloc(len);
    if (p) memcpy(p, s, len);
    return p;
}

typedef struct {
    char **paths;
    uint64_t size;
    size_t count;
    size_t cap;
} FileList;

static FileList *filelist_create(uint64_t size) {
    FileList *fl = (FileList *)calloc(1, sizeof(FileList));
    if (!fl) return NULL;
    fl->size = size;
    fl->cap = 4;
    fl->paths = (char **)malloc(fl->cap * sizeof(char *));
    if (!fl->paths) { free(fl); return NULL; }
    return fl;
}

static int filelist_append(FileList *fl, const char *path) {
    if (fl->count == fl->cap) {
        size_t nc = fl->cap * 2;
        char **np = (char **)realloc(fl->paths, nc * sizeof(char *));
        if (!np) return -1;
        fl->paths = np;
        fl->cap = nc;
    }
    fl->paths[fl->count++] = det_strdup(path);
    return 0;
}

static void filelist_destroy_void(void *ptr) {
    FileList *fl = (FileList *)ptr;
    if (!fl) return;
    for (size_t i = 0; i < fl->count; i++) free(fl->paths[i]);
    free(fl->paths);
    free(fl);
}

/* Light container borrowing paths from Phase 1 FileLists for Phases 3 & 4 */
typedef struct {
    const char **paths;
    uint64_t size;
    size_t count;
    size_t cap;
} RefList;

static RefList *reflist_create(uint64_t size) {
    RefList *rl = (RefList *)calloc(1, sizeof(RefList));
    if (!rl) return NULL;
    rl->size = size;
    rl->cap = 4;
    rl->paths = (const char **)malloc(rl->cap * sizeof(char *));
    if (!rl->paths) { free(rl); return NULL; }
    return rl;
}

static int reflist_append(RefList *rl, const char *path) {
    if (rl->count == rl->cap) {
        size_t nc = rl->cap * 2;
        const char **np = (const char **)realloc(rl->paths, nc * sizeof(char *));
        if (!np) return -1;
        rl->paths = np;
        rl->cap = nc;
    }
    rl->paths[rl->count++] = path;
    return 0;
}

static void reflist_destroy_void(void *ptr) {
    RefList *rl = (RefList *)ptr;
    if (!rl) return;
    free((void *)rl->paths);
    free(rl);
}

typedef struct {
    HashTable *size_table;
    DirectoryTrie *trie;
    const DetectorOptions *opts;
    const WalkerStats *wstats;
    const BloomFilter *bloom;
    double last_emit_t;
    size_t files_seen;
} Phase1Ctx;

static void emit_progress_val(
    const DetectorOptions *opts,
    int phase,
    const char *status,
    size_t phase_current,
    size_t phase_total,
    size_t files_scanned,
    size_t dirs_scanned,
    const BloomFilter *bloom,
    size_t duplicates,
    size_t groups,
    uint64_t wasted_bytes
) {
    if (!opts || !opts->on_progress) return;
    DetectorProgress p;
    memset(&p, 0, sizeof(p));
    p.phase = phase;
    p.status = status;
    p.phase_current = phase_current;
    p.phase_total = phase_total;
    p.files_scanned = files_scanned;
    p.dirs_scanned = dirs_scanned;
    if (bloom) {
        p.bloom_bits = bloom->m;
        p.bloom_k = bloom->k;
        p.bloom_items = bloom->count;
        p.bloom_fill = bf_fill_ratio(bloom) * 100.0;
        p.bloom_fp = bf_estimated_fp_rate(bloom) * 100.0;
    }
    p.duplicates = duplicates;
    p.groups = groups;
    p.wasted_bytes = wasted_bytes;
    opts->on_progress(&p, opts->progress_user_data);
}

static void on_file_phase1(const FileInfo *fi, void *user_data) {
    Phase1Ctx *ctx = (Phase1Ctx *)user_data;
    char key[32];
    snprintf(key, sizeof(key), "%llu", (unsigned long long)fi->size);

    FileList *existing = (FileList *)ht_get(ctx->size_table, key);
    if (!existing) {
        existing = filelist_create(fi->size);
        if (!existing) return;
        ht_put(ctx->size_table, key, existing);
    }
    filelist_append(existing, fi->path);
    trie_insert(ctx->trie, fi->path);

    ctx->files_seen++;
    if (ctx->opts && ctx->opts->on_progress && (ctx->files_seen & 31) == 0) {
        double now = ddd_now_sec();
        if (now - ctx->last_emit_t >= 0.06) {
            ctx->last_emit_t = now;
            emit_progress_val(ctx->opts, 1, "running",
                              ctx->wstats->files_scanned, 0,
                              ctx->wstats->files_scanned, ctx->wstats->dirs_scanned,
                              ctx->bloom, 0, 0, 0);
        }
    }
}

typedef struct {
    FileList **items;
    size_t count;
    size_t cap;
} FileListVec;

static int collect_size_groups_cb(const char *key, void *value, void *user_data) {
    (void)key;
    FileList *fl = (FileList *)value;
    FileListVec *vec = (FileListVec *)user_data;
    if (fl->count >= 2) {
        if (vec->count == vec->cap) {
            vec->cap = vec->cap ? vec->cap * 2 : 64;
            vec->items = (FileList **)realloc(vec->items, vec->cap * sizeof(FileList *));
        }
        vec->items[vec->count++] = fl;
    }
    return 0;
}

typedef struct {
    RefList **items;
    size_t count;
    size_t cap;
} RefListVec;

typedef struct {
    RefListVec *out_vec;
    HashTable *dest_table; /* optional */
    size_t live_dupes;
    size_t live_groups;
    uint64_t live_wasted;
} SubCollectCtx;

static int collect_subgroups_cb(const char *key, void *value, void *user_data) {
    RefList *rl = (RefList *)value;
    SubCollectCtx *sctx = (SubCollectCtx *)user_data;
    if (rl->count >= 2) {
        sctx->live_groups++;
        sctx->live_dupes += rl->count - 1;
        sctx->live_wasted += (uint64_t)(rl->count - 1) * rl->size;

        /* Transfer ownership if collecting into vec, else clone into dest_table */
        RefList *copy = reflist_create(rl->size);
        for (size_t i = 0; i < rl->count; i++) reflist_append(copy, rl->paths[i]);

        if (sctx->out_vec) {
            RefListVec *v = sctx->out_vec;
            if (v->count == v->cap) {
                v->cap = v->cap ? v->cap * 2 : 64;
                v->items = (RefList **)realloc(v->items, v->cap * sizeof(RefList *));
            }
            v->items[v->count++] = copy;
        } else if (sctx->dest_table) {
            ht_put(sctx->dest_table, key, copy);
        } else {
            reflist_destroy_void(copy);
        }
    }
    return 0;
}

typedef struct {
    DuplicateGroup **groups;
    size_t count;
    size_t cap;
} GroupVec;

static int collect_final_groups_cb(const char *key, void *value, void *user_data) {
    RefList *rl = (RefList *)value;
    GroupVec *gv = (GroupVec *)user_data;
    DuplicateGroup *g = (DuplicateGroup *)calloc(1, sizeof(DuplicateGroup));
    if (!g) return 0;
    snprintf(g->hash_digest, sizeof(g->hash_digest), "%s", key);
    g->file_size = rl->size;
    g->count = rl->count;
    g->wasted_bytes = (g->count > 0) ? (uint64_t)(g->count - 1) * g->file_size : 0;
    g->paths = (char **)malloc(g->count * sizeof(char *));
    for (size_t i = 0; i < g->count; i++) {
        g->paths[i] = det_strdup(rl->paths[i]);
    }
    if (gv->count == gv->cap) {
        gv->cap = gv->cap ? gv->cap * 2 : 64;
        gv->groups = (DuplicateGroup **)realloc(gv->groups, gv->cap * sizeof(DuplicateGroup *));
    }
    gv->groups[gv->count++] = g;
    return 0;
}

static int cmp_group_wasted(const void *a, const void *b, void *ctx) {
    (void)ctx;
    const DuplicateGroup *ga = (const DuplicateGroup *)a;
    const DuplicateGroup *gb = (const DuplicateGroup *)b;
    if (ga->wasted_bytes < gb->wasted_bytes) return -1;
    if (ga->wasted_bytes > gb->wasted_bytes) return 1;
    return 0;
}

void detector_options_init(DetectorOptions *opts) {
    if (!opts) return;
    memset(opts, 0, sizeof(*opts));
    scan_config_init_defaults(&opts->config);
    opts->use_bfs = 0;
    opts->algorithm = HASH_ALGO_SHA256;
}

void ddd_format_size(uint64_t size_bytes, char *out_buf, size_t out_sz) {
    if (size_bytes < 1024ULL) {
        snprintf(out_buf, out_sz, "%llu B", (unsigned long long)size_bytes);
    } else if (size_bytes < 1024ULL * 1024ULL) {
        snprintf(out_buf, out_sz, "%.1f KB", (double)size_bytes / 1024.0);
    } else if (size_bytes < 1024ULL * 1024ULL * 1024ULL) {
        snprintf(out_buf, out_sz, "%.1f MB", (double)size_bytes / (1024.0 * 1024.0));
    } else {
        snprintf(out_buf, out_sz, "%.2f GB", (double)size_bytes / (1024.0 * 1024.0 * 1024.0));
    }
}

static void emit_phase(const DetectorOptions *opts, int phase, const char *status, size_t count) {
    if (opts && opts->on_phase) {
        opts->on_phase(phase, status, count, opts->phase_user_data);
    }
}

ScanResult *detector_scan(const char *root_directory, const DetectorOptions *opts_in, char *err_buf, size_t err_sz) {
    DetectorOptions default_opts;
    if (!opts_in) {
        detector_options_init(&default_opts);
        opts_in = &default_opts;
    }

    char abs_root[4096];
    if (!root_directory || ddd_abspath(root_directory, abs_root, sizeof(abs_root)) != 0 || !ddd_is_dir(abs_root)) {
        if (err_buf && err_sz > 0) snprintf(err_buf, err_sz, "Not a valid directory: %s", root_directory ? root_directory : "(null)");
        return NULL;
    }

    double t_start = ddd_now_sec();

    HashTable *size_table = ht_create(1024, filelist_destroy_void);
    BloomFilter *bloom = bf_create(50000, 0.01);
    DirectoryTrie *trie = trie_create();

    if (!size_table || !bloom || !trie) {
        ht_destroy(size_table);
        bf_destroy(bloom);
        trie_destroy(trie);
        return NULL;
    }

    /* ======================== PHASE 1 ======================== */
    emit_phase(opts_in, 1, "running", 0);
    emit_progress_val(opts_in, 1, "running", 0, 0, 0, 0, bloom, 0, 0, 0);
    WalkerStats wstats;
    Phase1Ctx p1ctx = { size_table, trie, opts_in, &wstats, bloom, t_start, 0 };
    int wrc = walk_directory(abs_root, opts_in->use_bfs, &opts_in->config, on_file_phase1, &p1ctx, &wstats, opts_in->stop_flag);
    if (wrc == -2) {
        walker_stats_free(&wstats);
        ht_destroy(size_table);
        bf_destroy(bloom);
        trie_destroy(trie);
        if (err_buf && err_sz > 0) snprintf(err_buf, err_sz, "Scan stopped");
        return NULL;
    }

    FileListVec size_groups = {0};
    ht_foreach(size_table, collect_size_groups_cb, &size_groups);
    emit_phase(opts_in, 1, "done", size_groups.count);
    emit_progress_val(opts_in, 1, "done", size_groups.count, size_groups.count,
                      wstats.files_scanned, wstats.dirs_scanned, bloom, 0, 0, 0);

    /* ======================== PHASE 2 ======================== */
    size_t total_bloom_target = 0;
    size_t total_p3_files = 0;
    for (size_t i = 0; i < size_groups.count; i++) {
        total_p3_files += size_groups.items[i]->count;
        if (size_groups.items[i]->size > 0) total_bloom_target += size_groups.items[i]->count;
    }

    emit_phase(opts_in, 2, "running", 0);
    emit_progress_val(opts_in, 2, "running", 0, total_bloom_target,
                      wstats.files_scanned, wstats.dirs_scanned, bloom, 0, 0, 0);
    size_t bloom_candidates = 0;
    char key_buf[4608];
    double last_prog_t = ddd_now_sec();
    RefListVec quick_groups = {0};
    for (size_t i = 0; i < size_groups.count; i++) {
        FileList *fl = size_groups.items[i];
        if (fl->size > 0) {
            for (size_t j = 0; j < fl->count; j++) {
                if (opts_in->stop_flag && *opts_in->stop_flag) goto aborted;
                snprintf(key_buf, sizeof(key_buf), "%llu:%s", (unsigned long long)fl->size, fl->paths[j]);
                bf_add(bloom, key_buf);
                bloom_candidates++;
                if (opts_in->on_progress && (bloom_candidates & 63) == 0) {
                    double now = ddd_now_sec();
                    if (now - last_prog_t >= 0.06) {
                        last_prog_t = now;
                        emit_progress_val(opts_in, 2, "running", bloom_candidates, total_bloom_target,
                                          wstats.files_scanned, wstats.dirs_scanned, bloom, 0, 0, 0);
                    }
                }
            }
        }
    }
    emit_phase(opts_in, 2, "done", bloom_candidates);
    emit_progress_val(opts_in, 2, "done", bloom_candidates, total_bloom_target,
                      wstats.files_scanned, wstats.dirs_scanned, bloom, 0, 0, 0);

    /* ======================== PHASE 3 ======================== */
    emit_phase(opts_in, 3, "running", 0);
    emit_progress_val(opts_in, 3, "running", 0, total_p3_files,
                      wstats.files_scanned, wstats.dirs_scanned, bloom, 0, 0, 0);
    size_t p3_done = 0;
    for (size_t i = 0; i < size_groups.count; i++) {
        FileList *fl = size_groups.items[i];
        size_t cap_sub = fl->count < 4 ? 4 : fl->count;
        HashTable *sub = ht_create(cap_sub, reflist_destroy_void);
        for (size_t j = 0; j < fl->count; j++) {
            if (opts_in->stop_flag && *opts_in->stop_flag) { ht_destroy(sub); goto aborted; }
            char qhex[DDD_MAX_HEX_LEN];
            p3_done++;
            if (compute_quick_hash(fl->paths[j], opts_in->algorithm, qhex, NULL, 0) == 0) {
                snprintf(key_buf, sizeof(key_buf), "%llu:%s", (unsigned long long)fl->size, qhex);
                RefList *rl = (RefList *)ht_get(sub, key_buf);
                if (!rl) {
                    rl = reflist_create(fl->size);
                    ht_put(sub, key_buf, rl);
                }
                reflist_append(rl, fl->paths[j]);
            }
            if (opts_in->on_progress) {
                double now = ddd_now_sec();
                if (now - last_prog_t >= 0.06) {
                    last_prog_t = now;
                    emit_progress_val(opts_in, 3, "running", p3_done, total_p3_files,
                                      wstats.files_scanned, wstats.dirs_scanned, bloom, 0, 0, 0);
                }
            }
        }
        SubCollectCtx sc = { &quick_groups, NULL, 0, 0, 0 };
        ht_foreach(sub, collect_subgroups_cb, &sc);
        ht_destroy(sub);
    }
    emit_phase(opts_in, 3, "done", quick_groups.count);
    emit_progress_val(opts_in, 3, "done", quick_groups.count, quick_groups.count,
                      wstats.files_scanned, wstats.dirs_scanned, bloom, 0, 0, 0);

    /* ======================== PHASE 4 ======================== */
    size_t total_p4_files = 0;
    for (size_t i = 0; i < quick_groups.count; i++) total_p4_files += quick_groups.items[i]->count;

    emit_phase(opts_in, 4, "running", 0);
    emit_progress_val(opts_in, 4, "running", 0, total_p4_files,
                      wstats.files_scanned, wstats.dirs_scanned, bloom, 0, 0, 0);
    HashTable *full_table = ht_create(256, reflist_destroy_void);
    size_t p4_done = 0, live_dupes = 0, live_groups = 0;
    uint64_t live_wasted = 0;
    for (size_t i = 0; i < quick_groups.count; i++) {
        RefList *rl = quick_groups.items[i];
        size_t cap_sub = rl->count < 4 ? 4 : rl->count;
        HashTable *sub = ht_create(cap_sub, reflist_destroy_void);
        for (size_t j = 0; j < rl->count; j++) {
            if (opts_in->stop_flag && *opts_in->stop_flag) {
                ht_destroy(sub);
                ht_destroy(full_table);
                goto aborted;
            }
            char fhex[DDD_MAX_HEX_LEN];
            int hrc = compute_full_hash(rl->paths[j], opts_in->algorithm, fhex, NULL, 0, opts_in->stop_flag);
            if (hrc == -2) {
                ht_destroy(sub);
                ht_destroy(full_table);
                goto aborted;
            }
            p4_done++;
            if (hrc == 0) {
                RefList *frl = (RefList *)ht_get(sub, fhex);
                if (!frl) {
                    frl = reflist_create(rl->size);
                    ht_put(sub, fhex, frl);
                }
                reflist_append(frl, rl->paths[j]);
            }
            if (opts_in->on_progress) {
                double now = ddd_now_sec();
                if (now - last_prog_t >= 0.06) {
                    last_prog_t = now;
                    emit_progress_val(opts_in, 4, "running", p4_done, total_p4_files,
                                      wstats.files_scanned, wstats.dirs_scanned, bloom,
                                      live_dupes, live_groups, live_wasted);
                }
            }
        }
        SubCollectCtx sc = { NULL, full_table, 0, 0, 0 };
        ht_foreach(sub, collect_subgroups_cb, &sc);
        ht_destroy(sub);
        live_dupes += sc.live_dupes;
        live_groups += sc.live_groups;
        live_wasted += sc.live_wasted;
        if (opts_in->on_progress && sc.live_groups > 0) {
            double now = ddd_now_sec();
            if (now - last_prog_t >= 0.06) {
                last_prog_t = now;
                emit_progress_val(opts_in, 4, "running", p4_done, total_p4_files,
                                  wstats.files_scanned, wstats.dirs_scanned, bloom,
                                  live_dupes, live_groups, live_wasted);
            }
        }
    }

    size_t phase3_count = quick_groups.count;
    for (size_t i = 0; i < quick_groups.count; i++) reflist_destroy_void(quick_groups.items[i]);
    free(quick_groups.items);
    quick_groups.items = NULL;
    quick_groups.count = 0;

    /* ======================== PHASE 5 ======================== */
    GroupVec gvec = {0};
    ht_foreach(full_table, collect_final_groups_cb, &gvec);
    emit_phase(opts_in, 4, "done", gvec.count);

    if (gvec.count > 1) {
        ddd_merge_sort((void **)gvec.groups, gvec.count, cmp_group_wasted, NULL, 1);
    }

    ScanResult *res = (ScanResult *)calloc(1, sizeof(ScanResult));
    res->groups = gvec.groups;
    res->group_count = gvec.count;
    res->total_files_scanned = wstats.files_scanned;
    res->total_dirs_scanned = wstats.dirs_scanned;
    res->total_files_skipped = wstats.files_skipped;

    size_t dupes = 0;
    uint64_t wasted = 0;
    for (size_t i = 0; i < gvec.count; i++) {
        dupes += (gvec.groups[i]->count > 0) ? (gvec.groups[i]->count - 1) : 0;
        wasted += gvec.groups[i]->wasted_bytes;
    }
    res->total_duplicates = dupes;
    res->total_wasted_bytes = wasted;
    res->total_unique_files = (wstats.files_scanned >= dupes) ? (wstats.files_scanned - dupes) : 0;

    res->scan_errors = wstats.errors;
    res->scan_error_count = wstats.error_count;
    wstats.errors = NULL;
    wstats.error_count = 0;
    walker_stats_free(&wstats);

    res->elapsed_seconds = ddd_now_sec() - t_start;
    res->phase1_size_groups = size_groups.count;
    res->phase2_bloom_candidates = bloom_candidates;
    res->phase3_quick_hash_groups = phase3_count;
    res->phase4_full_hash_groups = gvec.count;

    res->bloom_bits = bloom->m;
    res->bloom_k = bloom->k;
    res->bloom_items = bloom->count;
    res->bloom_fill_ratio = bf_fill_ratio(bloom);
    res->bloom_fp_rate = bf_estimated_fp_rate(bloom);

    res->trie_total_files = trie_total_files(trie);
    res->trie_depth = trie_depth(trie);

    emit_progress_val(opts_in, 4, "done", gvec.count, gvec.count,
                      res->total_files_scanned, res->total_dirs_scanned, bloom,
                      dupes, gvec.count, wasted);

    free(size_groups.items);
    ht_destroy(full_table);
    ht_destroy(size_table);
    bf_destroy(bloom);
    trie_destroy(trie);
    return res;

aborted:
    for (size_t i = 0; i < quick_groups.count; i++) reflist_destroy_void(quick_groups.items[i]);
    free(quick_groups.items);
    free(size_groups.items);
    walker_stats_free(&wstats);
    ht_destroy(size_table);
    bf_destroy(bloom);
    trie_destroy(trie);
    if (err_buf && err_sz > 0) snprintf(err_buf, err_sz, "Scan stopped");
    return NULL;
}

void scan_result_destroy(ScanResult *res) {
    if (!res) return;
    for (size_t i = 0; i < res->group_count; i++) {
        DuplicateGroup *g = res->groups[i];
        if (g) {
            for (size_t j = 0; j < g->count; j++) free(g->paths[j]);
            free(g->paths);
            free(g);
        }
    }
    free(res->groups);
    for (size_t i = 0; i < res->scan_error_count; i++) free(res->scan_errors[i]);
    free(res->scan_errors);
    free(res);
}

size_t detector_get_top_k(const ScanResult *res, size_t k, DuplicateGroup **out_groups) {
    if (!res || !out_groups || k == 0 || res->group_count == 0) return 0;
    BinaryHeap *heap = heap_heapify((void *const *)res->groups, res->group_count, 1, cmp_group_wasted, NULL);
    if (!heap) return 0;
    size_t got = heap_top_k(heap, k, (void **)out_groups);
    heap_destroy(heap);
    return got;
}
