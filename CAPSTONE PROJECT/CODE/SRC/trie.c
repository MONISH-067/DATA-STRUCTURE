#include "trie.h"
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define PATH_SEP '\\'
#else
#define PATH_SEP '/'
#endif

static char *trie_strdup(const char *s) {
    size_t len = strlen(s) + 1;
    char *p = (char *)malloc(len);
    if (p) memcpy(p, s, len);
    return p;
}

static TrieNode *trie_node_create(void) {
    return (TrieNode *)calloc(1, sizeof(TrieNode));
}

static void trie_node_destroy(TrieNode *node) {
    if (!node) return;
    for (size_t i = 0; i < node->child_count; i++) {
        free(node->children[i].component);
        trie_node_destroy(node->children[i].node);
    }
    free(node->children);
    for (size_t i = 0; i < node->file_count; i++) {
        free(node->file_paths[i]);
    }
    free(node->file_paths);
    free(node);
}

static TrieNode *trie_find_child(const TrieNode *node, const char *comp) {
    for (size_t i = 0; i < node->child_count; i++) {
        if (strcmp(node->children[i].component, comp) == 0) {
            return node->children[i].node;
        }
    }
    return NULL;
}

static TrieNode *trie_get_or_add_child(TrieNode *node, const char *comp) {
    TrieNode *existing = trie_find_child(node, comp);
    if (existing) return existing;

    if (node->child_count == node->child_cap) {
        size_t nc = node->child_cap ? node->child_cap * 2 : 4;
        TrieChild *arr = (TrieChild *)realloc(node->children, nc * sizeof(TrieChild));
        if (!arr) return NULL;
        node->children = arr;
        node->child_cap = nc;
    }
    TrieNode *child = trie_node_create();
    if (!child) return NULL;
    node->children[node->child_count].component = trie_strdup(comp);
    node->children[node->child_count].node = child;
    node->child_count++;
    return child;
}

static int trie_split_components(const char *dir_path, char ***out_parts, size_t *out_n) {
    char *copy = trie_strdup(dir_path);
    if (!copy) return -1;

    size_t cap = 8, count = 0;
    char **parts = (char **)malloc(cap * sizeof(char *));
    if (!parts) { free(copy); return -1; }

    char *p = copy;
    while (*p) {
        while (*p == '/' || *p == '\\') p++;
        if (!*p) break;
        char *start = p;
        while (*p && *p != '/' && *p != '\\') p++;
        char saved = *p;
        *p = '\0';
        if (count == cap) {
            cap *= 2;
            char **np = (char **)realloc(parts, cap * sizeof(char *));
            if (!np) { free(copy); trie_free_paths(parts, count); return -1; }
            parts = np;
        }
        parts[count++] = trie_strdup(start);
        *p = saved;
    }

    free(copy);
    *out_parts = parts;
    *out_n = count;
    return 0;
}

DirectoryTrie *trie_create(void) {
    DirectoryTrie *t = (DirectoryTrie *)malloc(sizeof(DirectoryTrie));
    if (!t) return NULL;
    t->root = trie_node_create();
    if (!t->root) { free(t); return NULL; }
    return t;
}

void trie_destroy(DirectoryTrie *trie) {
    if (!trie) return;
    trie_node_destroy(trie->root);
    free(trie);
}

int trie_insert(DirectoryTrie *trie, const char *file_path) {
    if (!trie || !file_path) return -1;

    /* Extract directory portion */
    char *full = trie_strdup(file_path);
    if (!full) return -1;
    char *last_sep = NULL;
    for (char *q = full; *q; q++) {
        if (*q == '/' || *q == '\\') last_sep = q;
    }
    char dir_buf[4096];
    if (last_sep) {
        size_t dlen = (size_t)(last_sep - full);
        if (dlen >= sizeof(dir_buf)) dlen = sizeof(dir_buf) - 1;
        memcpy(dir_buf, full, dlen);
        dir_buf[dlen] = '\0';
    } else {
        dir_buf[0] = '\0';
    }

    char **parts = NULL;
    size_t n = 0;
    if (trie_split_components(dir_buf, &parts, &n) != 0) {
        free(full);
        return -1;
    }

    TrieNode *node = trie->root;
    node->count++;
    for (size_t i = 0; i < n; i++) {
        node = trie_get_or_add_child(node, parts[i]);
        if (!node) {
            trie_free_paths(parts, n);
            free(full);
            return -1;
        }
        node->count++;
    }
    trie_free_paths(parts, n);

    node->is_end = 1;
    if (node->file_count == node->file_cap) {
        size_t nc = node->file_cap ? node->file_cap * 2 : 4;
        char **nf = (char **)realloc(node->file_paths, nc * sizeof(char *));
        if (!nf) { free(full); return -1; }
        node->file_paths = nf;
        node->file_cap = nc;
    }
    node->file_paths[node->file_count++] = full;
    return 0;
}

static void trie_collect(const TrieNode *node, char ***arr, size_t *count, size_t *cap) {
    for (size_t i = 0; i < node->file_count; i++) {
        if (*count == *cap) {
            *cap = (*cap == 0) ? 16 : (*cap * 2);
            *arr = (char **)realloc(*arr, (*cap) * sizeof(char *));
        }
        (*arr)[(*count)++] = trie_strdup(node->file_paths[i]);
    }
    for (size_t i = 0; i < node->child_count; i++) {
        trie_collect(node->children[i].node, arr, count, cap);
    }
}

char **trie_search_prefix(const DirectoryTrie *trie, const char *prefix_path, size_t *out_count) {
    if (out_count) *out_count = 0;
    if (!trie || !prefix_path) return NULL;

    char **parts = NULL;
    size_t n = 0;
    if (trie_split_components(prefix_path, &parts, &n) != 0) return NULL;

    const TrieNode *node = trie->root;
    for (size_t i = 0; i < n; i++) {
        node = trie_find_child(node, parts[i]);
        if (!node) {
            trie_free_paths(parts, n);
            return NULL;
        }
    }
    trie_free_paths(parts, n);

    char **res = NULL;
    size_t count = 0, cap = 0;
    trie_collect(node, &res, &count, &cap);
    if (out_count) *out_count = count;
    return res;
}

void trie_free_paths(char **paths, size_t count) {
    if (!paths) return;
    for (size_t i = 0; i < count; i++) free(paths[i]);
    free(paths);
}

size_t trie_count_under(const DirectoryTrie *trie, const char *prefix_path) {
    if (!trie || !prefix_path) return 0;
    char **parts = NULL;
    size_t n = 0;
    if (trie_split_components(prefix_path, &parts, &n) != 0) return 0;

    const TrieNode *node = trie->root;
    for (size_t i = 0; i < n; i++) {
        node = trie_find_child(node, parts[i]);
        if (!node) {
            trie_free_paths(parts, n);
            return 0;
        }
    }
    trie_free_paths(parts, n);
    return node->count;
}

static size_t trie_max_depth_rec(const TrieNode *node, size_t cur) {
    if (!node || node->child_count == 0) return cur;
    size_t best = cur;
    for (size_t i = 0; i < node->child_count; i++) {
        size_t d = trie_max_depth_rec(node->children[i].node, cur + 1);
        if (d > best) best = d;
    }
    return best;
}

size_t trie_depth(const DirectoryTrie *trie) {
    if (!trie) return 0;
    return trie_max_depth_rec(trie->root, 0);
}

size_t trie_total_files(const DirectoryTrie *trie) {
    return (trie && trie->root) ? trie->root->count : 0;
}
