#include "sorting.h"
#include <stdlib.h>
#include <string.h>

static int sort_cmp_dir(const void *a, const void *b, SortCmpFn cmp, void *ctx, int reverse) {
    int c = cmp(a, b, ctx);
    return reverse ? -c : c;
}

static void merge_sort_rec(void **arr, void **tmp, size_t left, size_t right, SortCmpFn cmp, void *ctx, int reverse) {
    if (right - left <= 1) return;
    size_t mid = left + (right - left) / 2;
    merge_sort_rec(arr, tmp, left, mid, cmp, ctx, reverse);
    merge_sort_rec(arr, tmp, mid, right, cmp, ctx, reverse);

    size_t i = left, j = mid, k = left;
    while (i < mid && j < right) {
        if (sort_cmp_dir(arr[i], arr[j], cmp, ctx, reverse) <= 0) {
            tmp[k++] = arr[i++];
        } else {
            tmp[k++] = arr[j++];
        }
    }
    while (i < mid) tmp[k++] = arr[i++];
    while (j < right) tmp[k++] = arr[j++];
    memcpy(arr + left, tmp + left, (right - left) * sizeof(void *));
}

int ddd_merge_sort(void **arr, size_t n, SortCmpFn cmp, void *ctx, int reverse) {
    if (!arr || n <= 1) return 0;
    void **tmp = (void **)malloc(n * sizeof(void *));
    if (!tmp) return -1;
    merge_sort_rec(arr, tmp, 0, n, cmp, ctx, reverse);
    free(tmp);
    return 0;
}

static void insertion_sort_range(void **arr, size_t low, size_t high, SortCmpFn cmp, void *ctx, int reverse) {
    for (size_t i = low + 1; i <= high; i++) {
        void *temp = arr[i];
        size_t j = i;
        while (j > low && sort_cmp_dir(arr[j - 1], temp, cmp, ctx, reverse) > 0) {
            arr[j] = arr[j - 1];
            j--;
        }
        arr[j] = temp;
    }
}

static size_t median_of_three(void **arr, size_t low, size_t high, SortCmpFn cmp, void *ctx, int reverse) {
    size_t mid = low + (high - low) / 2;
    int ab = sort_cmp_dir(arr[low], arr[mid], cmp, ctx, reverse);
    int bc = sort_cmp_dir(arr[mid], arr[high], cmp, ctx, reverse);
    int ac = sort_cmp_dir(arr[low], arr[high], cmp, ctx, reverse);

    if ((ab <= 0 && bc <= 0) || (ab >= 0 && bc >= 0)) return mid;
    if ((ab >= 0 && ac <= 0) || (ab <= 0 && ac >= 0)) return low;
    return high;
}

static size_t lomuto_partition(void **arr, size_t low, size_t high, SortCmpFn cmp, void *ctx, int reverse) {
    size_t piv_idx = median_of_three(arr, low, high, cmp, ctx, reverse);
    void *tmp = arr[piv_idx];
    arr[piv_idx] = arr[high];
    arr[high] = tmp;

    void *pivot = arr[high];
    size_t i = low;
    for (size_t j = low; j < high; j++) {
        if (sort_cmp_dir(arr[j], pivot, cmp, ctx, reverse) <= 0) {
            tmp = arr[i];
            arr[i] = arr[j];
            arr[j] = tmp;
            i++;
        }
    }
    tmp = arr[i];
    arr[i] = arr[high];
    arr[high] = tmp;
    return i;
}

static void quick_sort_rec(void **arr, size_t low, size_t high, SortCmpFn cmp, void *ctx, int reverse) {
    while (low < high) {
        if (high - low < 16) {
            insertion_sort_range(arr, low, high, cmp, ctx, reverse);
            return;
        }
        size_t p = lomuto_partition(arr, low, high, cmp, ctx, reverse);
        if (p > 0 && (p - low) < (high - p)) {
            if (p > low) quick_sort_rec(arr, low, p - 1, cmp, ctx, reverse);
            low = p + 1;
        } else {
            if (p < high) quick_sort_rec(arr, p + 1, high, cmp, ctx, reverse);
            if (p == 0) break;
            high = p - 1;
        }
    }
}

void ddd_quick_sort(void **arr, size_t n, SortCmpFn cmp, void *ctx, int reverse) {
    if (!arr || n <= 1) return;
    quick_sort_rec(arr, 0, n - 1, cmp, ctx, reverse);
}
