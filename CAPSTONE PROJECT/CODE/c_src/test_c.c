#include "bloom_filter.h"
#include "c_api.h"
#include "detector.h"
#include "hash_table.h"
#include "hashing.h"
#include "heap.h"
#include "report.h"
#include "sorting.h"
#include "trie.h"
#include "walker.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_tests_run = 0;
static int g_tests_failed = 0;

#define ASSERT_TRUE(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "  [FAIL] %s:%d: assertion failed: %s\n", __FILE__, __LINE__, #cond); \
        return 1; \
    } \
} while (0)

#define RUN_TEST(fn) do { \
    g_tests_run++; \
    if ((fn)() == 0) { \
        printf("  [PASS] %s\n", #fn); \
    } else { \
        g_tests_failed++; \
    } \
} while (0)

/* ---------------- HashTable Tests ---------------- */
static int test_hash_table_basic(void) {
    HashTable *ht = ht_create(8, NULL);
    ASSERT_TRUE(ht != NULL);
    int v1 = 10, v2 = 20, v3 = 30;
    ASSERT_TRUE(ht_put(ht, "alpha", &v1) == 0);
    ASSERT_TRUE(ht_put(ht, "beta", &v2) == 0);
    ASSERT_TRUE(ht_size(ht) == 2);
    ASSERT_TRUE(ht_get(ht, "alpha") == &v1);
    ASSERT_TRUE(ht_get(ht, "gamma") == NULL);
    ASSERT_TRUE(ht_contains(ht, "beta") == 1);
    ASSERT_TRUE(ht_contains(ht, "gamma") == 0);

    /* Overwrite key */
    ASSERT_TRUE(ht_put(ht, "alpha", &v3) == 0);
    ASSERT_TRUE(ht_size(ht) == 2);
    ASSERT_TRUE(ht_get(ht, "alpha") == &v3);

    /* Delete */
    ASSERT_TRUE(ht_delete(ht, "beta") == 1);
    ASSERT_TRUE(ht_delete(ht, "beta") == 0);
    ASSERT_TRUE(ht_size(ht) == 1);
    ASSERT_TRUE(ht_contains(ht, "beta") == 0);

    ht_destroy(ht);
    return 0;
}

static int test_hash_table_resize(void) {
    HashTable *ht = ht_create(8, free);
    ASSERT_TRUE(ht != NULL);
    for (int i = 0; i < 500; i++) {
        char key[32];
        snprintf(key, sizeof(key), "item_%d", i);
        int *val = (int *)malloc(sizeof(int));
        *val = i * 3;
        ASSERT_TRUE(ht_put(ht, key, val) == 0);
    }
    ASSERT_TRUE(ht_size(ht) == 500);
    ASSERT_TRUE(ht_load_factor(ht) <= 0.75);
    ASSERT_TRUE(ht->capacity >= 512);
    for (int i = 0; i < 500; i++) {
        char key[32];
        snprintf(key, sizeof(key), "item_%d", i);
        int *val = (int *)ht_get(ht, key);
        ASSERT_TRUE(val != NULL && *val == i * 3);
    }
    ht_destroy(ht);
    return 0;
}

/* ---------------- BloomFilter Tests ---------------- */
static int test_bloom_filter(void) {
    BloomFilter *bf = bf_create(1000, 0.01);
    ASSERT_TRUE(bf != NULL);
    ASSERT_TRUE(bf->m > 9000);
    ASSERT_TRUE(bf->k >= 6 && bf->k <= 8);
    ASSERT_TRUE(bf_might_contain(bf, "missing") == 0);

    for (int i = 0; i < 500; i++) {
        char item[32];
        snprintf(item, sizeof(item), "bf_key_%d", i);
        bf_add(bf, item);
    }
    /* Zero false negatives guaranteed */
    for (int i = 0; i < 500; i++) {
        char item[32];
        snprintf(item, sizeof(item), "bf_key_%d", i);
        ASSERT_TRUE(bf_might_contain(bf, item) == 1);
    }
    /* Empirical FP rate on unseen items should stay well below 3% */
    int fp = 0;
    for (int i = 10000; i < 12000; i++) {
        char item[32];
        snprintf(item, sizeof(item), "unseen_%d", i);
        if (bf_might_contain(bf, item)) fp++;
    }
    ASSERT_TRUE(fp < 60);
    ASSERT_TRUE(bf_fill_ratio(bf) > 0.0);
    ASSERT_TRUE(bf_estimated_fp_rate(bf) > 0.0 && bf_estimated_fp_rate(bf) < 0.05);

    bf_destroy(bf);
    return 0;
}

/* ---------------- BinaryHeap Tests ---------------- */
static int cmp_int_ptr(const void *a, const void *b, void *ctx) {
    (void)ctx;
    int va = *(const int *)a;
    int vb = *(const int *)b;
    return (va > vb) - (va < vb);
}

static int test_binary_heap(void) {
    int vals[7] = { 40, 10, 85, 5, 60, 25, 100 };
    void *ptrs[7];
    for (int i = 0; i < 7; i++) ptrs[i] = &vals[i];

    /* Max-heap via Floyd heapify */
    BinaryHeap *maxh = heap_heapify(ptrs, 7, 1, cmp_int_ptr, NULL);
    ASSERT_TRUE(maxh != NULL && heap_size(maxh) == 7);

    void *top_k[3] = {0};
    ASSERT_TRUE(heap_top_k(maxh, 3, top_k) == 3);
    ASSERT_TRUE(*(int *)top_k[0] == 100);
    ASSERT_TRUE(*(int *)top_k[1] == 85);
    ASSERT_TRUE(*(int *)top_k[2] == 60);
    ASSERT_TRUE(heap_size(maxh) == 7); /* non-destructive */

    int expected_desc[7] = { 100, 85, 60, 40, 25, 10, 5 };
    for (int i = 0; i < 7; i++) {
        void *out = NULL;
        ASSERT_TRUE(heap_pop(maxh, &out) == 0);
        ASSERT_TRUE(*(int *)out == expected_desc[i]);
    }
    void *empty_out = NULL;
    ASSERT_TRUE(heap_pop(maxh, &empty_out) != 0);
    heap_destroy(maxh);

    /* Min-heap push/pop */
    BinaryHeap *minh = heap_create(4, 0, cmp_int_ptr, NULL);
    for (int i = 0; i < 7; i++) ASSERT_TRUE(heap_push(minh, &vals[i]) == 0);
    int expected_asc[7] = { 5, 10, 25, 40, 60, 85, 100 };
    for (int i = 0; i < 7; i++) {
        void *out = NULL;
        ASSERT_TRUE(heap_pop(minh, &out) == 0);
        ASSERT_TRUE(*(int *)out == expected_asc[i]);
    }
    heap_destroy(minh);
    return 0;
}

/* ---------------- Sorting Tests ---------------- */
typedef struct Pair {
    int key;
    int order;
} Pair;

static int cmp_pair_key(const void *a, const void *b, void *ctx) {
    (void)ctx;
    const Pair *pa = (const Pair *)a;
    const Pair *pb = (const Pair *)b;
    return (pa->key > pb->key) - (pa->key < pb->key);
}

static int test_sorting_algorithms(void) {
    Pair items[10] = {
        {3, 0}, {1, 1}, {4, 2}, {1, 3}, {5, 4},
        {9, 5}, {2, 6}, {6, 7}, {5, 8}, {1, 9}
    };
    void *marr[10], *qarr[10];
    for (int i = 0; i < 10; i++) { marr[i] = &items[i]; qarr[i] = &items[i]; }

    /* Merge sort ascending + stability on equal keys */
    ASSERT_TRUE(ddd_merge_sort(marr, 10, cmp_pair_key, NULL, 0) == 0);
    for (int i = 0; i < 9; i++) {
        const Pair *a = (const Pair *)marr[i];
        const Pair *b = (const Pair *)marr[i + 1];
        ASSERT_TRUE(a->key <= b->key);
        if (a->key == b->key) ASSERT_TRUE(a->order < b->order);
    }

    /* Quick sort descending */
    ddd_quick_sort(qarr, 10, cmp_pair_key, NULL, 1);
    for (int i = 0; i < 9; i++) {
        const Pair *a = (const Pair *)qarr[i];
        const Pair *b = (const Pair *)qarr[i + 1];
        ASSERT_TRUE(a->key >= b->key);
    }
    return 0;
}

/* ---------------- DirectoryTrie Tests ---------------- */
static int test_directory_trie(void) {
    DirectoryTrie *t = trie_create();
    ASSERT_TRUE(t != NULL);
    ASSERT_TRUE(trie_insert(t, "A:\\root\\docs\\a.pdf") == 0);
    ASSERT_TRUE(trie_insert(t, "A:\\root\\docs\\sub\\b.pdf") == 0);
    ASSERT_TRUE(trie_insert(t, "A:\\root\\images\\c.png") == 0);
    ASSERT_TRUE(trie_total_files(t) == 3);
    ASSERT_TRUE(trie_count_under(t, "A:\\root\\docs") == 2);
    ASSERT_TRUE(trie_count_under(t, "A:\\root\\missing") == 0);
    ASSERT_TRUE(trie_depth(t) >= 4);

    size_t found = 0;
    char **paths = trie_search_prefix(t, "A:\\root\\docs", &found);
    ASSERT_TRUE(found == 2 && paths != NULL);
    trie_free_paths(paths, found);

    trie_destroy(t);
    return 0;
}

/* ---------------- Hashing Vectors & Partial Hashing ---------------- */
static int test_hashing_vectors(void) {
    const uint8_t *abc = (const uint8_t *)"abc";
    uint8_t md5d[16], sha1d[20], sha256d[32];
    char hex[DDD_MAX_HEX_LEN];

    md5_bytes(abc, 3, md5d);
    bytes_to_hex(md5d, 16, hex);
    ASSERT_TRUE(strcmp(hex, "900150983cd24fb0d6963f7d28e17f72") == 0);

    sha1_bytes(abc, 3, sha1d);
    bytes_to_hex(sha1d, 20, hex);
    ASSERT_TRUE(strcmp(hex, "a9993e364706816aba3e25717850c26c9cd0d89d") == 0);

    sha256_bytes(abc, 3, sha256d);
    bytes_to_hex(sha256d, 32, hex);
    ASSERT_TRUE(strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0);

    /* Verify quick hash matches when first 4KB are identical even if tail differs, while full hash differs */
    const char *p1 = "_tmp_c_test_1.bin";
    const char *p2 = "_tmp_c_test_2.bin";
    uint8_t buf[5000];
    memset(buf, 'A', sizeof(buf));
    FILE *f1 = fopen(p1, "wb");
    ASSERT_TRUE(f1 != NULL);
    fwrite(buf, 1, sizeof(buf), f1);
    fclose(f1);

    buf[4500] = 'B';
    FILE *f2 = fopen(p2, "wb");
    ASSERT_TRUE(f2 != NULL);
    fwrite(buf, 1, sizeof(buf), f2);
    fclose(f2);

    char q1[DDD_MAX_HEX_LEN], q2[DDD_MAX_HEX_LEN];
    char full1[DDD_MAX_HEX_LEN], full2[DDD_MAX_HEX_LEN];
    ASSERT_TRUE(compute_quick_hash(p1, HASH_ALGO_SHA256, q1, NULL, 0) == 0);
    ASSERT_TRUE(compute_quick_hash(p2, HASH_ALGO_SHA256, q2, NULL, 0) == 0);
    ASSERT_TRUE(strcmp(q1, q2) == 0);

    ASSERT_TRUE(compute_full_hash(p1, HASH_ALGO_SHA256, full1, NULL, 0, NULL) == 0);
    ASSERT_TRUE(compute_full_hash(p2, HASH_ALGO_SHA256, full2, NULL, 0, NULL) == 0);
    ASSERT_TRUE(strcmp(full1, full2) != 0);

    remove(p1);
    remove(p2);
    return 0;
}

/* ---------------- Integration Test on TEST Corpus ---------------- */
static int test_detector_and_reports_on_corpus(void) {
    if (!ddd_is_dir("TEST")) {
        fprintf(stderr, "  [SKIP/FAIL] TEST directory not found in cwd\n");
        return 1;
    }

    DetectorOptions opts;
    detector_options_init(&opts);
    opts.config.min_size = 1;
    opts.use_bfs = 0;
    opts.algorithm = HASH_ALGO_SHA256;

    char err[256] = {0};
    ScanResult *dfs_res = detector_scan("TEST", &opts, err, sizeof(err));
    ASSERT_TRUE(dfs_res != NULL);
    ASSERT_TRUE(dfs_res->total_files_scanned == 32);
    ASSERT_TRUE(dfs_res->total_dirs_scanned == 9);
    ASSERT_TRUE(dfs_res->total_files_skipped == 0);
    ASSERT_TRUE(dfs_res->total_unique_files == 16);
    ASSERT_TRUE(dfs_res->total_duplicates == 16);
    ASSERT_TRUE(dfs_res->group_count == 7);
    ASSERT_TRUE(dfs_res->total_wasted_bytes == 1761206ULL);
    ASSERT_TRUE(dfs_res->phase1_size_groups == 8);
    ASSERT_TRUE(dfs_res->phase2_bloom_candidates == 27);
    ASSERT_TRUE(dfs_res->phase3_quick_hash_groups == 8);
    ASSERT_TRUE(dfs_res->phase4_full_hash_groups == 7);

    /* Top-3 Max-Heap */
    DuplicateGroup *top3[3] = {0};
    ASSERT_TRUE(detector_get_top_k(dfs_res, 3, top3) == 3);
    ASSERT_TRUE(top3[0]->wasted_bytes >= top3[1]->wasted_bytes);
    ASSERT_TRUE(top3[1]->wasted_bytes >= top3[2]->wasted_bytes);
    ASSERT_TRUE(top3[0]->wasted_bytes == 1048576ULL);

    /* BFS parity */
    opts.use_bfs = 1;
    ScanResult *bfs_res = detector_scan("TEST", &opts, err, sizeof(err));
    ASSERT_TRUE(bfs_res != NULL);
    ASSERT_TRUE(bfs_res->group_count == dfs_res->group_count);
    ASSERT_TRUE(bfs_res->total_duplicates == dfs_res->total_duplicates);
    ASSERT_TRUE(bfs_res->total_wasted_bytes == dfs_res->total_wasted_bytes);

    /* Report generation */
    char *txt = report_to_text(dfs_res, 0);
    char *jsn = report_to_json(dfs_res);
    char *csv = report_to_csv(dfs_res);
    ASSERT_TRUE(txt != NULL && strstr(txt, "42a9148e0e5f0e824927ff5d965f5236764fd0398971ca06c1e2e46f044c484e") != NULL);
    ASSERT_TRUE(jsn != NULL && strstr(jsn, "\"wasted_bytes\": 1761206") != NULL);
    ASSERT_TRUE(csv != NULL && strstr(csv, "Group,Hash,File Size (bytes)") != NULL);
    free(txt);
    free(jsn);
    free(csv);

    scan_result_destroy(dfs_res);
    scan_result_destroy(bfs_res);

    /* C API session scan + export */
    DddSession *sess = ddd_session_create();
    ASSERT_TRUE(sess != NULL);
    char *gui_json = ddd_session_scan_json(sess, "TEST", "dfs", "md5", 1, -1, NULL, NULL, 0, NULL, NULL, err, sizeof(err));
    ASSERT_TRUE(gui_json != NULL && strstr(gui_json, "\"duplicates\":16") != NULL);
    ddd_free_str(gui_json);
    ddd_session_destroy(sess);

    return 0;
}

int main(void) {
    printf("Running DDD C Engine Test Suite...\n");
    RUN_TEST(test_hash_table_basic);
    RUN_TEST(test_hash_table_resize);
    RUN_TEST(test_bloom_filter);
    RUN_TEST(test_binary_heap);
    RUN_TEST(test_sorting_algorithms);
    RUN_TEST(test_directory_trie);
    RUN_TEST(test_hashing_vectors);
    RUN_TEST(test_detector_and_reports_on_corpus);
    printf("\nSummary: %d/%d tests passed.\n", g_tests_run - g_tests_failed, g_tests_run);
    return g_tests_failed ? 1 : 0;
}
