#include "heap.h"
#include <stdlib.h>
#include <string.h>

static int heap_should_precede(const BinaryHeap *h, const void *a, const void *b) {
    int c = h->cmp(a, b, h->ctx);
    return h->max_heap ? (c > 0) : (c < 0);
}

static void heap_sift_up(BinaryHeap *h, size_t idx) {
    while (idx > 0) {
        size_t parent = (idx - 1) / 2;
        if (heap_should_precede(h, h->data[idx], h->data[parent])) {
            void *tmp = h->data[idx];
            h->data[idx] = h->data[parent];
            h->data[parent] = tmp;
            idx = parent;
        } else {
            break;
        }
    }
}

static void heap_sift_down(BinaryHeap *h, size_t idx) {
    size_t n = h->size;
    while (1) {
        size_t target = idx;
        size_t left = 2 * idx + 1;
        size_t right = 2 * idx + 2;

        if (left < n && heap_should_precede(h, h->data[left], h->data[target])) {
            target = left;
        }
        if (right < n && heap_should_precede(h, h->data[right], h->data[target])) {
            target = right;
        }
        if (target == idx) break;
        void *tmp = h->data[idx];
        h->data[idx] = h->data[target];
        h->data[target] = tmp;
        idx = target;
    }
}

BinaryHeap *heap_create(size_t initial_cap, int max_heap, HeapCmpFn cmp, void *ctx) {
    if (initial_cap < 8) initial_cap = 8;
    BinaryHeap *h = (BinaryHeap *)calloc(1, sizeof(BinaryHeap));
    if (!h) return NULL;
    h->data = (void **)malloc(initial_cap * sizeof(void *));
    if (!h->data) {
        free(h);
        return NULL;
    }
    h->size = 0;
    h->capacity = initial_cap;
    h->max_heap = max_heap ? 1 : 0;
    h->cmp = cmp;
    h->ctx = ctx;
    return h;
}

BinaryHeap *heap_heapify(void *const *items, size_t n, int max_heap, HeapCmpFn cmp, void *ctx) {
    size_t cap = n > 8 ? n : 8;
    BinaryHeap *h = heap_create(cap, max_heap, cmp, ctx);
    if (!h) return NULL;
    if (n > 0 && items) {
        memcpy(h->data, items, n * sizeof(void *));
        h->size = n;
        for (size_t i = n / 2; i > 0; i--) {
            heap_sift_down(h, i - 1);
        }
    }
    return h;
}

void heap_destroy(BinaryHeap *heap) {
    if (!heap) return;
    free(heap->data);
    free(heap);
}

int heap_push(BinaryHeap *heap, void *item) {
    if (!heap) return -1;
    if (heap->size == heap->capacity) {
        size_t new_cap = heap->capacity * 2;
        void **nd = (void **)realloc(heap->data, new_cap * sizeof(void *));
        if (!nd) return -1;
        heap->data = nd;
        heap->capacity = new_cap;
    }
    heap->data[heap->size++] = item;
    heap_sift_up(heap, heap->size - 1);
    return 0;
}

int heap_pop(BinaryHeap *heap, void **out_item) {
    if (!heap || heap->size == 0) return -1;
    if (out_item) *out_item = heap->data[0];
    void *last = heap->data[--heap->size];
    if (heap->size > 0) {
        heap->data[0] = last;
        heap_sift_down(heap, 0);
    }
    return 0;
}

int heap_peek(const BinaryHeap *heap, void **out_item) {
    if (!heap || heap->size == 0) return -1;
    if (out_item) *out_item = heap->data[0];
    return 0;
}

size_t heap_size(const BinaryHeap *heap) {
    return heap ? heap->size : 0;
}

size_t heap_top_k(const BinaryHeap *heap, size_t k, void **out_items) {
    if (!heap || !out_items || k == 0 || heap->size == 0) return 0;
    BinaryHeap *tmp = heap_heapify(heap->data, heap->size, heap->max_heap, heap->cmp, heap->ctx);
    if (!tmp) return 0;
    size_t limit = k < tmp->size ? k : tmp->size;
    size_t count = 0;
    for (size_t i = 0; i < limit; i++) {
        void *item = NULL;
        if (heap_pop(tmp, &item) == 0) {
            out_items[count++] = item;
        }
    }
    heap_destroy(tmp);
    return count;
}
