#include "hash_table.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define HT_DEFAULT_CAPACITY 16
#define HT_LOAD_FACTOR_THRESHOLD 0.75

static char *ddd_strdup(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s) + 1;
    char *copy = (char *)malloc(len);
    if (copy) memcpy(copy, s, len);
    return copy;
}

size_t ht_hash_djb2(const char *key, size_t capacity) {
    uint64_t h = 5381;
    const unsigned char *p = (const unsigned char *)key;
    while (*p) {
        h = ((h << 5) + h) + (uint64_t)(*p);
        p++;
    }
    return (size_t)(h % (uint64_t)capacity);
}

HashTable *ht_create(size_t initial_capacity, HashValueFreeFn free_val) {
    if (initial_capacity < 1) initial_capacity = HT_DEFAULT_CAPACITY;
    HashTable *ht = (HashTable *)calloc(1, sizeof(HashTable));
    if (!ht) return NULL;
    ht->capacity = initial_capacity;
    ht->size = 0;
    ht->free_val = free_val;
    ht->buckets = (HashNode **)calloc(initial_capacity, sizeof(HashNode *));
    if (!ht->buckets) {
        free(ht);
        return NULL;
    }
    return ht;
}

void ht_destroy(HashTable *ht) {
    if (!ht) return;
    for (size_t i = 0; i < ht->capacity; i++) {
        HashNode *node = ht->buckets[i];
        while (node) {
            HashNode *next = node->next;
            free(node->key);
            if (ht->free_val && node->value) {
                ht->free_val(node->value);
            }
            free(node);
            node = next;
        }
    }
    free(ht->buckets);
    free(ht);
}

static int ht_resize(HashTable *ht) {
    size_t old_cap = ht->capacity;
    HashNode **old_buckets = ht->buckets;

    size_t new_cap = old_cap * 2;
    HashNode **new_buckets = (HashNode **)calloc(new_cap, sizeof(HashNode *));
    if (!new_buckets) return -1;

    for (size_t i = 0; i < old_cap; i++) {
        HashNode *node = old_buckets[i];
        while (node) {
            HashNode *next = node->next;
            size_t idx = ht_hash_djb2(node->key, new_cap);
            node->next = new_buckets[idx];
            new_buckets[idx] = node;
            node = next;
        }
    }

    free(old_buckets);
    ht->buckets = new_buckets;
    ht->capacity = new_cap;
    return 0;
}

int ht_put(HashTable *ht, const char *key, void *value) {
    if (!ht || !key) return -1;
    size_t idx = ht_hash_djb2(key, ht->capacity);
    HashNode *node = ht->buckets[idx];
    while (node) {
        if (strcmp(node->key, key) == 0) {
            if (ht->free_val && node->value && node->value != value) {
                ht->free_val(node->value);
            }
            node->value = value;
            return 0;
        }
        node = node->next;
    }

    HashNode *new_node = (HashNode *)malloc(sizeof(HashNode));
    if (!new_node) return -1;
    new_node->key = ddd_strdup(key);
    if (!new_node->key) {
        free(new_node);
        return -1;
    }
    new_node->value = value;
    new_node->next = ht->buckets[idx];
    ht->buckets[idx] = new_node;
    ht->size++;

    if ((double)ht->size / (double)ht->capacity > HT_LOAD_FACTOR_THRESHOLD) {
        if (ht_resize(ht) != 0) return -1;
    }
    return 0;
}

void *ht_get(const HashTable *ht, const char *key) {
    if (!ht || !key) return NULL;
    size_t idx = ht_hash_djb2(key, ht->capacity);
    HashNode *node = ht->buckets[idx];
    while (node) {
        if (strcmp(node->key, key) == 0) {
            return node->value;
        }
        node = node->next;
    }
    return NULL;
}

int ht_contains(const HashTable *ht, const char *key) {
    if (!ht || !key) return 0;
    size_t idx = ht_hash_djb2(key, ht->capacity);
    HashNode *node = ht->buckets[idx];
    while (node) {
        if (strcmp(node->key, key) == 0) return 1;
        node = node->next;
    }
    return 0;
}

int ht_delete(HashTable *ht, const char *key) {
    if (!ht || !key) return 0;
    size_t idx = ht_hash_djb2(key, ht->capacity);
    HashNode *node = ht->buckets[idx];
    HashNode *prev = NULL;
    while (node) {
        if (strcmp(node->key, key) == 0) {
            if (prev) {
                prev->next = node->next;
            } else {
                ht->buckets[idx] = node->next;
            }
            free(node->key);
            if (ht->free_val && node->value) {
                ht->free_val(node->value);
            }
            free(node);
            ht->size--;
            return 1;
        }
        prev = node;
        node = node->next;
    }
    return 0;
}

double ht_load_factor(const HashTable *ht) {
    if (!ht || ht->capacity == 0) return 0.0;
    return (double)ht->size / (double)ht->capacity;
}

size_t ht_size(const HashTable *ht) {
    return ht ? ht->size : 0;
}

void ht_bucket_distribution(const HashTable *ht, size_t *out_lengths) {
    if (!ht || !out_lengths) return;
    for (size_t i = 0; i < ht->capacity; i++) {
        size_t len = 0;
        HashNode *node = ht->buckets[i];
        while (node) {
            len++;
            node = node->next;
        }
        out_lengths[i] = len;
    }
}

void ht_foreach(const HashTable *ht, HashIterFn fn, void *user_data) {
    if (!ht || !fn) return;
    for (size_t i = 0; i < ht->capacity; i++) {
        HashNode *node = ht->buckets[i];
        while (node) {
            HashNode *next = node->next;
            if (fn(node->key, node->value, user_data) != 0) {
                return;
            }
            node = next;
        }
    }
}
