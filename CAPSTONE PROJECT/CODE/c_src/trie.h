#ifndef DDD_TRIE_H
#define DDD_TRIE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct TrieChild {
    char *component;
    struct TrieNode *node;
} TrieChild;

typedef struct TrieNode {
    TrieChild *children;
    size_t child_count;
    size_t child_cap;
    int is_end;
    char **file_paths;
    size_t file_count;
    size_t file_cap;
    size_t count; /* Total files in this subtree */
} TrieNode;

typedef struct DirectoryTrie {
    TrieNode *root;
} DirectoryTrie;

DirectoryTrie *trie_create(void);
void trie_destroy(DirectoryTrie *trie);

int trie_insert(DirectoryTrie *trie, const char *file_path);

/* Caller frees the returned array (and its strings via trie_free_paths) */
char **trie_search_prefix(const DirectoryTrie *trie, const char *prefix_path, size_t *out_count);
void trie_free_paths(char **paths, size_t count);

size_t trie_count_under(const DirectoryTrie *trie, const char *prefix_path);
size_t trie_depth(const DirectoryTrie *trie);
size_t trie_total_files(const DirectoryTrie *trie);

#ifdef __cplusplus
}
#endif

#endif /* DDD_TRIE_H */
