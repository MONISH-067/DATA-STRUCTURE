#ifndef DDD_HASHING_H
#define DDD_HASHING_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DDD_CHUNK_SIZE 65536
#define DDD_QUICK_HASH_SIZE 4096
#define DDD_MAX_HEX_LEN 65

typedef enum {
    HASH_ALGO_SHA256 = 0,
    HASH_ALGO_MD5    = 1,
    HASH_ALGO_SHA1   = 2
} HashAlgorithm;

HashAlgorithm parse_hash_algorithm(const char *name);
const char *hash_algorithm_name(HashAlgorithm algo);

/* Raw digest helpers (used by BloomFilter and file hashers) */
void md5_bytes(const uint8_t *data, size_t len, uint8_t out16[16]);
void sha1_bytes(const uint8_t *data, size_t len, uint8_t out20[20]);
void sha256_bytes(const uint8_t *data, size_t len, uint8_t out32[32]);

void bytes_to_hex(const uint8_t *bytes, size_t len, char *out_hex);

/* File hashing API matching Python hashing.py */
int compute_quick_hash(const char *file_path, HashAlgorithm algo, char *out_hex, char *err_buf, size_t err_sz);
int compute_full_hash(const char *file_path, HashAlgorithm algo, char *out_hex, char *err_buf, size_t err_sz, const volatile int *stop_flag);

#ifdef __cplusplus
}
#endif

#endif /* DDD_HASHING_H */
