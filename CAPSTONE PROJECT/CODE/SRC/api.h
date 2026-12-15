#ifndef DDD_C_API_H
#define DDD_C_API_H

#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32
  #ifdef DDD_BUILDING_DLL
    #define DDD_EXPORT __declspec(dllexport)
  #else
    #define DDD_EXPORT
  #endif
#else
  #define DDD_EXPORT __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct DddSession DddSession;
typedef void (*DddPhaseCallback)(int phase, const char *status, uint64_t count, void *user_data);
typedef void (*DddProgressJsonCallback)(const char *progress_json, void *user_data);

/* Allocate/free a cancellable scan session. */
DDD_EXPORT DddSession *ddd_session_create(void);
DDD_EXPORT void ddd_session_request_stop(DddSession *sess);
DDD_EXPORT void ddd_session_destroy(DddSession *sess);

/* Execute scan inside session (thread-safe per distinct session).
 * Returns heap-allocated UTF-8 JSON string (must be freed with ddd_free_str),
 * or NULL on error/stop (message written into err_buf). */
DDD_EXPORT char *ddd_session_scan_json(
    DddSession *sess,
    const char *root_dir,
    const char *traversal,      /* "dfs" or "bfs" */
    const char *algorithm,      /* "sha256", "md5", "sha1" */
    uint64_t min_size,
    int64_t max_size,           /* < 0 means unlimited */
    const char *include_exts,   /* comma-separated or NULL/"" */
    const char *exclude_exts,   /* comma-separated or NULL/"" */
    int follow_symlinks,
    DddPhaseCallback phase_cb,
    void *user_data,
    char *err_buf,
    int err_buf_len
);

/* Extended scan emitting live throttled JSON progress updates (counters + bloom stats). */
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
);

/* Export the last completed scan in session to filepath ("text", "json", "csv").
 * Returns 0 on success, -1 on error. */
DDD_EXPORT int ddd_session_export(
    DddSession *sess,
    const char *filepath,
    const char *fmt,
    size_t top_n,
    char *err_buf,
    int err_buf_len
);

/* Format report text/json/csv in memory for the last completed scan. Caller frees via ddd_free_str. */
DDD_EXPORT char *ddd_session_render_report(DddSession *sess, const char *fmt, size_t top_n);

/* Delete staged regular files and return JSON {"ok":..., "deleted":[...], "errors":[...], "count":N}. */
DDD_EXPORT char *ddd_delete_paths_json(const char *const *paths, size_t count);

/* Delete all duplicate copies (paths[1..]) from last completed scan. Caller frees via ddd_free_str. */
DDD_EXPORT char *ddd_session_delete_all_json(DddSession *sess);

/* Free string returned by this library. */
DDD_EXPORT void ddd_free_str(char *s);

#ifdef __cplusplus
}
#endif

#endif /* DDD_C_API_H */
