#ifndef DDD_REPORT_H
#define DDD_REPORT_H

#include "detector.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Caller must free() the returned heap-allocated UTF-8 string. */
char *report_to_text(const ScanResult *res, size_t top_n);
char *report_to_json(const ScanResult *res);
char *report_to_csv(const ScanResult *res);

/* Save report to path in format "text" | "json" | "csv". Returns 0 on success. */
int report_save(const ScanResult *res, const char *filepath, const char *fmt, size_t top_n, char *err_buf, size_t err_sz);

/* Format unsigned integer with thousands commas into out_buf (e.g. "479,253"). */
void ddd_format_commas(uint64_t val, char *out_buf, size_t out_sz);

#ifdef __cplusplus
}
#endif

#endif /* DDD_REPORT_H */
