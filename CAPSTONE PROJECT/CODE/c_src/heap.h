#ifndef DDD_HEAP_H
#define DDD_HEAP_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Returns < 0 if a < b, 0 if a == b, > 0 if a > b */
typedef int (*HeapCmpFn)(const void *a, const void *b, void *ctx);

typedef struct BinaryHeap {
    void **data;
    size_t size;
    size_t capacity;
    int max_heap;
    HeapCmpFn cmp;
    void *ctx;
} BinaryHeap;

BinaryHeap *heap_create(size_t initial_cap, int max_heap, HeapCmpFn cmp, void *ctx);
BinaryHeap *heap_heapify(void *const *items, size_t n, int max_heap, HeapCmpFn cmp, void *ctx);
void heap_destroy(BinaryHeap *heap);

int heap_push(BinaryHeap *heap, void *item);
int heap_pop(BinaryHeap *heap, void **out_item);
int heap_peek(const BinaryHeap *heap, void **out_item);
size_t heap_size(const BinaryHeap *heap);

/* Non-destructive Top-K extraction into out_items (caller allocates >= k slots).
 * Returns actual number of elements extracted. */
size_t heap_top_k(const BinaryHeap *heap, size_t k, void **out_items);

#ifdef __cplusplus
}
#endif

#endif /* DDD_HEAP_H */
