#ifndef DDD_HASH_TABLE_H
#define DDD_HASH_TABLE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*HashValueFreeFn)(void *value);

typedef struct HashNode {
    char *key;
    void *value;
    struct HashNode *next;
} HashNode;

typedef struct HashTable {
    size_t capacity;
    size_t size;
    HashNode **buckets;
    HashValueFreeFn free_val;
} HashTable;

HashTable *ht_create(size_t initial_capacity, HashValueFreeFn free_val);
void ht_destroy(HashTable *ht);

size_t ht_hash_djb2(const char *key, size_t capacity);
int ht_put(HashTable *ht, const char *key, void *value);
void *ht_get(const HashTable *ht, const char *key);
int ht_contains(const HashTable *ht, const char *key);
int ht_delete(HashTable *ht, const char *key);
double ht_load_factor(const HashTable *ht);
size_t ht_size(const HashTable *ht);

/* Diagnostics: caller provides array of length ht->capacity */
void ht_bucket_distribution(const HashTable *ht, size_t *out_lengths);

/* Iteration callback: return non-zero to stop early */
typedef int (*HashIterFn)(const char *key, void *value, void *user_data);
void ht_foreach(const HashTable *ht, HashIterFn fn, void *user_data);

#ifdef __cplusplus
}
#endif

#endif /* DDD_HASH_TABLE_H */
