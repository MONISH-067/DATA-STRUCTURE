#ifndef DDD_WALKER_H
#define DDD_WALKER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FileInfo {
    char *path;
    uint64_t size;
    char *name;
    char *extension; /* lowercase with leading dot, or "" */
} FileInfo;

typedef struct ScanConfig {
    uint64_t min_size;
    int has_max_size;
    uint64_t max_size;
    const char **include_extensions;
    size_t include_ext_count;
    const char **exclude_extensions;
    size_t exclude_ext_count;
    const char **exclude_patterns;
    size_t exclude_pattern_count;
    int follow_symlinks;
} ScanConfig;

typedef struct WalkerStats {
    size_t files_scanned;
    size_t dirs_scanned;
    size_t files_skipped;
    char **errors;
    size_t error_count;
    size_t error_cap;
} WalkerStats;

typedef void (*FileVisitFn)(const FileInfo *fi, void *user_data);

void scan_config_init_defaults(ScanConfig *cfg);
int scan_config_set_extensions_csv(ScanConfig *cfg, const char *include_csv, const char *exclude_csv);
void scan_config_free_extensions(ScanConfig *cfg);
int ddd_abspath(const char *path, char *out_buf, size_t out_sz);
int ddd_is_dir(const char *path);

int walk_directory(
    const char *root,
    int use_bfs,
    const ScanConfig *cfg,
    FileVisitFn on_file,
    void *user_data,
    WalkerStats *stats,
    const volatile int *stop_flag
);

void walker_stats_free(WalkerStats *stats);

#ifdef __cplusplus
}
#endif

#endif /* DDD_WALKER_H */
