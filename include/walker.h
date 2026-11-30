#ifndef WALKER_H
#define WALKER_H

#include "buffer.h"

typedef enum {
    MODE_ALL,
    MODE_FIND,
    MODE_FN
} GrabMode;

typedef struct {
    GrabMode mode;
    const char *query;
    int context_lines;
    int files_matched;
    const char **except_dirs;
    int except_count;
} GrabOptions;

void process_path(const char *path, StrBuf *out, GrabOptions *opts);

#endif
