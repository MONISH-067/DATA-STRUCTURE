#include "bloom_filter.h"
#include "hashing.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static size_t bf_optimal_size(size_t n, double p) {
    double ln2 = log(2.0);
    double m = -((double)n * log(p)) / (ln2 * ln2);
    size_t res = (size_t)ceil(m);
    return res < 1 ? 1 : res;
}

static size_t bf_optimal_hash_count(size_t m, size_t n) {
    double k = ((double)m / (double)n) * log(2.0);
    long rounded = lround(k);
    return rounded < 1 ? 1 : (size_t)rounded;
}

BloomFilter *bf_create(size_t expected_items, double fp_rate) {
    if (expected_items == 0 || fp_rate <= 0.0 || fp_rate >= 1.0) return NULL;
    BloomFilter *bf = (BloomFilter *)calloc(1, sizeof(BloomFilter));
    if (!bf) return NULL;

    bf->expected_items = expected_items;
    bf->fp_rate = fp_rate;
    bf->m = bf_optimal_size(expected_items, fp_rate);
    bf->k = bf_optimal_hash_count(bf->m, expected_items);
    bf->byte_len = (bf->m + 7) / 8;
    bf->bits = (uint8_t *)calloc(bf->byte_len, sizeof(uint8_t));
    if (!bf->bits) {
        free(bf);
        return NULL;
    }
    bf->count = 0;
    return bf;
}

void bf_destroy(BloomFilter *bf) {
    if (!bf) return;
    free(bf->bits);
    free(bf);
}

static uint64_t read_be64(const uint8_t b[8]) {
    return ((uint64_t)b[0] << 56) | ((uint64_t)b[1] << 48) |
           ((uint64_t)b[2] << 40) | ((uint64_t)b[3] << 32) |
           ((uint64_t)b[4] << 24) | ((uint64_t)b[5] << 16) |
           ((uint64_t)b[6] << 8)  | (uint64_t)b[7];
}

static void bf_get_hashes(const char *item, uint64_t *h1_out, uint64_t *h2_out) {
    uint8_t digest[16];
    md5_bytes((const uint8_t *)item, strlen(item), digest);
    *h1_out = read_be64(digest);
    *h2_out = read_be64(digest + 8);
}

static size_t bf_position(uint64_t h1, uint64_t h2, size_t i, size_t m) {
#if defined(__SIZEOF_INT128__)
    __uint128_t pos = ((__uint128_t)h1 + (__uint128_t)i * (__uint128_t)h2) % (__uint128_t)m;
    return (size_t)pos;
#else
    uint64_t hm1 = h1 % (uint64_t)m;
    uint64_t hm2 = h2 % (uint64_t)m;
    return (size_t)((hm1 + ((uint64_t)i * hm2) % (uint64_t)m) % (uint64_t)m);
#endif
}

void bf_add(BloomFilter *bf, const char *item) {
    if (!bf || !item) return;
    uint64_t h1, h2;
    bf_get_hashes(item, &h1, &h2);
    for (size_t i = 0; i < bf->k; i++) {
        size_t pos = bf_position(h1, h2, i, bf->m);
        bf->bits[pos >> 3] |= (uint8_t)(1U << (pos & 7U));
    }
    bf->count++;
}

int bf_might_contain(const BloomFilter *bf, const char *item) {
    if (!bf || !item) return 0;
    uint64_t h1, h2;
    bf_get_hashes(item, &h1, &h2);
    for (size_t i = 0; i < bf->k; i++) {
        size_t pos = bf_position(h1, h2, i, bf->m);
        if ((bf->bits[pos >> 3] & (uint8_t)(1U << (pos & 7U))) == 0) {
            return 0;
        }
    }
    return 1;
}

double bf_estimated_fp_rate(const BloomFilter *bf) {
    if (!bf || bf->count == 0 || bf->m == 0) return 0.0;
    double exponent = -((double)bf->k * (double)bf->count) / (double)bf->m;
    return pow(1.0 - exp(exponent), (double)bf->k);
}

double bf_fill_ratio(const BloomFilter *bf) {
    if (!bf || bf->m == 0) return 0.0;
    size_t set_bits = 0;
    for (size_t i = 0; i < bf->byte_len; i++) {
        uint8_t v = bf->bits[i];
#if defined(__GNUC__) || defined(__clang__)
        set_bits += (size_t)__builtin_popcount((unsigned int)v);
#else
        while (v) {
            set_bits += (v & 1U);
            v >>= 1;
        }
#endif
    }
    return (double)set_bits / (double)bf->m;
}
