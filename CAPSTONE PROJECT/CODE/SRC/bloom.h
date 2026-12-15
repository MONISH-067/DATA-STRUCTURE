#ifndef DDD_BLOOM_FILTER_H
#define DDD_BLOOM_FILTER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BloomFilter {
    size_t expected_items;
    double fp_rate;
    size_t m;           /* Bit array size in bits */
    size_t k;           /* Number of hash functions */
    size_t byte_len;    /* ceil(m / 8) */
    uint8_t *bits;
    size_t count;       /* Items inserted */
} BloomFilter;

BloomFilter *bf_create(size_t expected_items, double fp_rate);
void bf_destroy(BloomFilter *bf);

void bf_add(BloomFilter *bf, const char *item);
int bf_might_contain(const BloomFilter *bf, const char *item);

double bf_estimated_fp_rate(const BloomFilter *bf);
double bf_fill_ratio(const BloomFilter *bf);

#ifdef __cplusplus
}
#endif

#endif /* DDD_BLOOM_FILTER_H */
