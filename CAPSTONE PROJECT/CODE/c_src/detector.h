#ifndef DDD_DETECTOR_H
#define DDD_DETECTOR_H

#include "bloom_filter.h"
#include "hashing.h"
#include "hash_table.h"
#include "trie.h"
#include "walker.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct DuplicateGroup {
    char hash_digest[DDD_MAX_HEX_LEN];
    uint64_t file_size;
    char **paths;
    size_t count;
    uint64_t wasted_bytes; /* (count - 1) * file_size */
} DuplicateGroup;

typedef struct ScanResult {
    DuplicateGroup **groups;
    size_t group_count;

    size_t total_files_scanned;
    size_t total_dirs_scanned;
    size_t total_files_skipped;
    size_t total_duplicates;
    uint64_t total_wasted_bytes;
    size_t total_unique_files;

    char **scan_errors;
    size_t scan_error_count;
    double elapsed_seconds;

    /* Phase statistics */
    size_t phase1_size_groups;
    size_t phase2_bloom_candidates;
    size_t phase3_quick_hash_groups;
    size_t phase4_full_hash_groups;

    /* Diagnostics retained from detector */
    size_t bloom_bits;
    size_t bloom_k;
    size_t bloom_items;
    double bloom_fill_ratio;
    double bloom_fp_rate;

    size_t trie_total_files;
    size_t trie_depth;
} ScanResult;

typedef void (*DetectorPhaseCb)(int phase, const char *status, size_t count, void *user_data);

typedef struct DetectorProgress {
    int phase;              /* 1..4 */
    const char *status;     /* "running" or "done" */
    size_t phase_current;
    size_t phase_total;
    size_t files_scanned;
    size_t dirs_scanned;
    size_t bloom_bits;
    size_t bloom_k;
    size_t bloom_items;
    double bloom_fill;      /* 0..100 % */
    double bloom_fp;        /* 0..100 % */
    size_t duplicates;
    size_t groups;
    uint64_t wasted_bytes;
} DetectorProgress;

typedef void (*DetectorProgressCb)(const DetectorProgress *prog, void *user_data);

typedef struct DetectorOptions {
    ScanConfig config;
    int use_bfs;              /* 0 = DFS (default), 1 = BFS */
    HashAlgorithm algorithm;  /* HASH_ALGO_SHA256 default */
    DetectorPhaseCb on_phase;
    void *phase_user_data;
    DetectorProgressCb on_progress;
    void *progress_user_data;
    const volatile int *stop_flag;
} DetectorOptions;

void detector_options_init(DetectorOptions *opts);

ScanResult *detector_scan(const char *root_directory, const DetectorOptions *opts, char *err_buf, size_t err_sz);
void scan_result_destroy(ScanResult *res);

/* Top-K via custom Binary Max-Heap */
size_t detector_get_top_k(const ScanResult *res, size_t k, DuplicateGroup **out_groups);

/* Human-readable size matching Python format_size() */
void ddd_format_size(uint64_t size_bytes, char *out_buf, size_t out_sz);

#ifdef __cplusplus
}
#endif

#endif /* DDD_DETECTOR_H */
