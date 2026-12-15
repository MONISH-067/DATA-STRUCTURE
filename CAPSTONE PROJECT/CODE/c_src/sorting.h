#ifndef DDD_SORTING_H
#define DDD_SORTING_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*SortCmpFn)(const void *a, const void *b, void *ctx);

/* Stable Merge Sort on pointer array */
int ddd_merge_sort(void **arr, size_t n, SortCmpFn cmp, void *ctx, int reverse);

/* In-place Quick Sort with median-of-three pivot and insertion-sort cutoff */
void ddd_quick_sort(void **arr, size_t n, SortCmpFn cmp, void *ctx, int reverse);

#ifdef __cplusplus
}
#endif

#endif /* DDD_SORTING_H */
