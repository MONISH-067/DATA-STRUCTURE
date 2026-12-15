#include "strbuf.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int sb_ensure(DddStrBuf *sb, size_t extra) {
    if (sb->failed) return -1;
    if (extra > SIZE_MAX - sb->len - 1) {
        sb->failed = 1;
        return -1;
    }
    size_t needed = sb->len + extra + 1;
    if (needed <= sb->cap) return 0;

    size_t new_cap = sb->cap ? sb->cap : 256;
    while (new_cap < needed) {
        if (new_cap > SIZE_MAX / 2) {
            new_cap = needed;
            break;
        }
        new_cap *= 2;
    }
    char *p = (char *)realloc(sb->data, new_cap);
    if (!p) {
        sb->failed = 1;
        return -1;
    }
    sb->data = p;
    sb->cap = new_cap;
    return 0;
}

void sb_init(DddStrBuf *sb, size_t initial_cap) {
    memset(sb, 0, sizeof(*sb));
    if (initial_cap == 0) initial_cap = 256;
    sb->data = (char *)malloc(initial_cap);
    if (!sb->data) {
        sb->failed = 1;
        return;
    }
    sb->data[0] = '\0';
    sb->cap = initial_cap;
}

void sb_free(DddStrBuf *sb) {
    if (!sb) return;
    free(sb->data);
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
}

void sb_append_n(DddStrBuf *sb, const char *s, size_t n) {
    if (!s || n == 0 || sb->failed) return;
    if (sb_ensure(sb, n) != 0) return;
    memcpy(sb->data + sb->len, s, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
}

void sb_append(DddStrBuf *sb, const char *s) {
    if (!s) return;
    sb_append_n(sb, s, strlen(s));
}

void sb_appendf(DddStrBuf *sb, const char *fmt, ...) {
    if (!fmt || sb->failed) return;
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0) {
        va_end(ap2);
        sb->failed = 1;
        return;
    }
    if (sb_ensure(sb, (size_t)n) != 0) {
        va_end(ap2);
        return;
    }
    vsnprintf(sb->data + sb->len, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    sb->len += (size_t)n;
}

void sb_append_json_str(DddStrBuf *sb, const char *s) {
    sb_append_n(sb, "\"", 1);
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            unsigned char c = *p;
            switch (c) {
                case '\"': sb_append(sb, "\\\""); break;
                case '\\': sb_append(sb, "\\\\"); break;
                case '\b': sb_append(sb, "\\b"); break;
                case '\f': sb_append(sb, "\\f"); break;
                case '\n': sb_append(sb, "\\n"); break;
                case '\r': sb_append(sb, "\\r"); break;
                case '\t': sb_append(sb, "\\t"); break;
                default:
                    if (c < 0x20) {
                        sb_appendf(sb, "\\u%04x", (unsigned int)c);
                    } else {
                        sb_append_n(sb, (const char *)&c, 1);
                    }
                    break;
            }
        }
    }
    sb_append_n(sb, "\"", 1);
}

void sb_append_csv_field(DddStrBuf *sb, const char *s) {
    if (!s) return;
    int needs_quote = 0;
    for (const char *p = s; *p; p++) {
        if (*p == ',' || *p == '\"' || *p == '\n' || *p == '\r') {
            needs_quote = 1;
            break;
        }
    }
    if (!needs_quote) {
        sb_append(sb, s);
        return;
    }
    sb_append_n(sb, "\"", 1);
    for (const char *p = s; *p; p++) {
        if (*p == '\"') sb_append_n(sb, "\"\"", 2);
        else sb_append_n(sb, p, 1);
    }
    sb_append_n(sb, "\"", 1);
}

char *sb_detach(DddStrBuf *sb) {
    if (!sb || sb->failed) {
        sb_free(sb);
        return NULL;
    }
    char *out = sb->data;
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
    return out;
}
