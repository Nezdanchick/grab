#ifndef BUFFER_H
#define BUFFER_H

#include <stddef.h>

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} StrBuf;

void sb_init(StrBuf *sb);
void sb_append(StrBuf *sb, const char *str, size_t len);
void sb_append_str(StrBuf *sb, const char *str);
void sb_append_fmt(StrBuf *sb, const char *fmt, ...);
void sb_free(StrBuf *sb);

#endif
