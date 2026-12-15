#ifndef DDD_STRBUF_H
#define DDD_STRBUF_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct DddStrBuf {
    char *data;
    size_t len;
    size_t cap;
    int failed;
} DddStrBuf;

void sb_init(DddStrBuf *sb, size_t initial_cap);
void sb_free(DddStrBuf *sb);
void sb_append_n(DddStrBuf *sb, const char *s, size_t n);
void sb_append(DddStrBuf *sb, const char *s);
void sb_appendf(DddStrBuf *sb, const char *fmt, ...);
void sb_append_json_str(DddStrBuf *sb, const char *s);
void sb_append_csv_field(DddStrBuf *sb, const char *s);
char *sb_detach(DddStrBuf *sb);

#ifdef __cplusplus
}
#endif

#endif /* DDD_STRBUF_H */
