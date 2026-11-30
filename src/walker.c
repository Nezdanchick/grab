#define _POSIX_C_SOURCE 200809L
#include "walker.h"
#include <ctype.h>
#include <dirent.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static bool is_ignored_name(const char *name) {
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return true;
    if (strcmp(name, ".git") == 0 || strcmp(name, "build") == 0 ||
        strcmp(name, "node_modules") == 0 || strcmp(name, "__pycache__") == 0) {
        return true;
    }
    return false;
}

static bool is_excepted(const char *name, const char *fullpath, const GrabOptions *opts) {
    for (int i = 0; i < opts->except_count; i++) {
        const char *ex = opts->except_dirs[i];
        size_t ex_len = strlen(ex);
        while (ex_len > 1 && ex[ex_len - 1] == '/') {
            ex_len--;
        }
        if (strncmp(name, ex, ex_len) == 0 && name[ex_len] == '\0') {
            return true;
        }
        const char *clean_path = fullpath;
        if (strncmp(clean_path, "./", 2) == 0) {
            clean_path += 2;
        }
        if (strncmp(clean_path, ex, ex_len) == 0 && clean_path[ex_len] == '\0') {
            return true;
        }
    }
    return false;
}

static bool is_git_submodule(const char *dirpath) {
    char gitpath[4096];
    size_t plen = strlen(dirpath);
    if (plen > 0 && dirpath[plen - 1] == '/') {
        snprintf(gitpath, sizeof(gitpath), "%s.git", dirpath);
    } else {
        snprintf(gitpath, sizeof(gitpath), "%s/.git", dirpath);
    }
    struct stat st;
    return stat(gitpath, &st) == 0;
}

static bool has_extension(const char *filepath, const char *ext) {
    size_t flen = strlen(filepath);
    size_t elen = strlen(ext);
    if (flen < elen) return false;
    return strcmp(filepath + flen - elen, ext) == 0;
}

static char *read_text_file(const char *filepath, size_t *out_size) {
    FILE *f = fopen(filepath, "rb");
    if (!f) return NULL;

    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);

    char *buf = malloc((size_t)sz + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }

    size_t read_bytes = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[read_bytes] = '\0';

    size_t check_len = read_bytes < 8192 ? read_bytes : 8192;
    if (memchr(buf, '\0', check_len) != NULL) {
        free(buf);
        return NULL;
    }

    if (out_size) *out_size = read_bytes;
    return buf;
}

static char **split_lines(char *content, int *line_count) {
    int cap = 128;
    int count = 0;
    char **lines = malloc(sizeof(char *) * (size_t)cap);

    char *p = content;
    lines[count++] = p;
    while (*p) {
        if (*p == '\n') {
            *p = '\0';
            if (*(p + 1) != '\0') {
                if (count >= cap) {
                    cap *= 2;
                    lines = realloc(lines, sizeof(char *) * (size_t)cap);
                }
                lines[count++] = p + 1;
            }
        }
        p++;
    }
    *line_count = count;
    return lines;
}

static void handle_find(const char *filepath, char *content, StrBuf *out, GrabOptions *opts) {
    int line_count = 0;
    char **lines = split_lines(content, &line_count);
    bool *include = calloc((size_t)line_count, sizeof(bool));
    bool found_any = false;

    for (int i = 0; i < line_count; i++) {
        if (strstr(lines[i], opts->query) != NULL) {
            found_any = true;
            int start = i - opts->context_lines;
            int end = i + opts->context_lines;
            if (start < 0) start = 0;
            if (end >= line_count) end = line_count - 1;
            for (int j = start; j <= end; j++) {
                include[j] = true;
            }
        }
    }

    if (found_any) {
        opts->files_matched++;
        sb_append_fmt(out, "=== %s ===\n", filepath);
        bool in_block = false;
        for (int i = 0; i < line_count; i++) {
            if (include[i]) {
                if (!in_block && i > 0) {
                    sb_append_str(out, "...\n");
                }
                sb_append_fmt(out, "%4d | %s\n", i + 1, lines[i]);
                in_block = true;
            } else {
                in_block = false;
            }
        }
        sb_append_str(out, "\n");
    }

    free(include);
    free(lines);
}

static void handle_fn_python(const char *filepath, const char *content, StrBuf *out, GrabOptions *opts) {
    size_t qlen = strlen(opts->query);
    const char *p = content;
    bool found_in_file = false;

    while ((p = strstr(p, opts->query)) != NULL) {
        bool left_ok = (p == content) || (!isalnum((unsigned char)*(p - 1)) && *(p - 1) != '_');
        bool right_ok = (!isalnum((unsigned char)*(p + qlen)) && *(p + qlen) != '_');

        if (left_ok && right_ok) {
            const char *line_start = p;
            while (line_start > content && *(line_start - 1) != '\n') {
                line_start--;
            }

            const char *cursor = line_start;
            int base_indent = 0;
            while (*cursor == ' ' || *cursor == '\t') {
                base_indent += (*cursor == '\t') ? 4 : 1;
                cursor++;
            }

            if (strncmp(cursor, "async", 5) == 0 && isspace((unsigned char)cursor[5])) {
                cursor += 5;
                while (*cursor == ' ' || *cursor == '\t') cursor++;
            }

            if (strncmp(cursor, "def", 3) == 0 && isspace((unsigned char)cursor[3])) {
                cursor += 3;
                while (*cursor == ' ' || *cursor == '\t') cursor++;

                if (cursor == p) {
                    const char *after_name = p + qlen;
                    while (*after_name == ' ' || *after_name == '\t') after_name++;

                    if (*after_name == '(') {
                        int paren_depth = 0;
                        const char *scan = after_name;
                        while (*scan) {
                            if (*scan == '(') paren_depth++;
                            else if (*scan == ')') {
                                paren_depth--;
                                if (paren_depth == 0) {
                                    scan++;
                                    break;
                                }
                            }
                            scan++;
                        }

                        while (*scan && *scan != ':' && *scan != '\n') scan++;

                        if (*scan == ':') {
                            const char *next_line = strchr(scan, '\n');
                            const char *fn_end = next_line ? next_line + 1 : scan + strlen(scan);
                            const char *last_valid_end = fn_end;

                            while (*fn_end) {
                                const char *l_start = fn_end;
                                const char *l_end = strchr(l_start, '\n');
                                if (!l_end) l_end = l_start + strlen(l_start);

                                int indent = 0;
                                const char *c = l_start;
                                while (c < l_end && (*c == ' ' || *c == '\t')) {
                                    indent += (*c == '\t') ? 4 : 1;
                                    c++;
                                }

                                if (c < l_end && *c != '#') {
                                    if (indent <= base_indent) {
                                        break;
                                    }
                                    last_valid_end = (*l_end == '\n') ? l_end + 1 : l_end;
                                }

                                fn_end = (*l_end == '\n') ? l_end + 1 : l_end;
                            }

                            if (!found_in_file) {
                                opts->files_matched++;
                                found_in_file = true;
                            }
                            sb_append_fmt(out, "=== %s (fn %s) ===\n", filepath, opts->query);
                            sb_append(out, line_start, (size_t)(last_valid_end - line_start));
                            if (last_valid_end > line_start && *(last_valid_end - 1) != '\n') {
                                sb_append_str(out, "\n");
                            }
                            sb_append_str(out, "\n");
                            p = last_valid_end;
                            continue;
                        }
                    }
                }
            }
        }
        p += qlen;
    }
}

static void handle_fn_braces(const char *filepath, const char *content, StrBuf *out, GrabOptions *opts) {
    size_t qlen = strlen(opts->query);
    const char *p = content;
    bool found_in_file = false;

    while ((p = strstr(p, opts->query)) != NULL) {
        bool left_ok = (p == content) || (!isalnum((unsigned char)*(p - 1)) && *(p - 1) != '_');
        bool right_ok = (!isalnum((unsigned char)*(p + qlen)) && *(p + qlen) != '_');

        if (left_ok && right_ok) {
            const char *after_name = p + qlen;
            while (*after_name && isspace((unsigned char)*after_name)) after_name++;

            if (*after_name == '(') {
                int paren_depth = 0;
                const char *scan = after_name;
                while (*scan) {
                    if (*scan == '(') paren_depth++;
                    else if (*scan == ')') {
                        paren_depth--;
                        if (paren_depth == 0) {
                            scan++;
                            break;
                        }
                    }
                    scan++;
                }

                while (*scan && *scan != '{' && *scan != ';') {
                    scan++;
                }

                if (*scan == '{') {
                    const char *fn_start = p;
                    while (fn_start > content && *(fn_start - 1) != '\n') {
                        fn_start--;
                    }

                    int brace_depth = 0;
                    const char *fn_end = scan;
                    bool in_str = false;
                    bool in_line_comment = false;
                    bool in_block_comment = false;
                    char str_char = 0;

                    while (*fn_end) {
                        char c = *fn_end;
                        char next = *(fn_end + 1);

                        if (in_line_comment) {
                            if (c == '\n') in_line_comment = false;
                        } else if (in_block_comment) {
                            if (c == '*' && next == '/') {
                                in_block_comment = false;
                                fn_end++;
                            }
                        } else if (in_str) {
                            if (c == '\\' && next) {
                                fn_end++;
                            } else if (c == str_char) {
                                in_str = false;
                            }
                        } else {
                            if (c == '/' && next == '/') {
                                in_line_comment = true;
                                fn_end++;
                            } else if (c == '/' && next == '*') {
                                in_block_comment = true;
                                fn_end++;
                            } else if (c == '"' || c == '\'' || c == '`') {
                                in_str = true;
                                str_char = c;
                            } else if (c == '{') {
                                brace_depth++;
                            } else if (c == '}') {
                                brace_depth--;
                                if (brace_depth == 0) {
                                    fn_end++;
                                    break;
                                }
                            }
                        }
                        fn_end++;
                    }

                    if (brace_depth == 0) {
                        if (!found_in_file) {
                            opts->files_matched++;
                            found_in_file = true;
                        }
                        sb_append_fmt(out, "=== %s (fn %s) ===\n", filepath, opts->query);
                        sb_append(out, fn_start, (size_t)(fn_end - fn_start));
                        sb_append_str(out, "\n\n");
                        p = fn_end;
                        continue;
                    }
                }
            }
        }
        p += qlen;
    }
}

static void handle_fn(const char *filepath, const char *content, StrBuf *out, GrabOptions *opts) {
    if (has_extension(filepath, ".py")) {
        handle_fn_python(filepath, content, out, opts);
    } else {
        handle_fn_braces(filepath, content, out, opts);
    }
}

static void process_file(const char *filepath, StrBuf *out, GrabOptions *opts) {
    size_t size = 0;
    char *content = read_text_file(filepath, &size);
    if (!content) return;

    if (opts->mode == MODE_ALL) {
        opts->files_matched++;
        sb_append_fmt(out, "=== %s ===\n", filepath);
        sb_append(out, content, size);
        if (size > 0 && content[size - 1] != '\n') {
            sb_append_str(out, "\n");
        }
        sb_append_str(out, "\n");
    } else if (opts->mode == MODE_FIND) {
        handle_find(filepath, content, out, opts);
    } else if (opts->mode == MODE_FN) {
        handle_fn(filepath, content, out, opts);
    }

    free(content);
}

static void walk_dir(const char *path, StrBuf *out, GrabOptions *opts, bool is_root) {
    struct stat st;
    if (stat(path, &st) != 0) {
        perror(path);
        return;
    }

    if (S_ISREG(st.st_mode)) {
        process_file(path, out, opts);
    } else if (S_ISDIR(st.st_mode)) {
        if (!is_root && is_git_submodule(path)) {
            if (opts->mode == MODE_ALL) {
                sb_append_fmt(out, "=== %s (git submodule) ===\n\n", path);
            }
            return;
        }

        DIR *dir = opendir(path);
        if (!dir) {
            perror(path);
            return;
        }
        struct dirent *entry;
        while ((entry = readdir(dir)) != NULL) {
            if (is_ignored_name(entry->d_name)) continue;

            char fullpath[4096];
            size_t plen = strlen(path);
            if (plen > 0 && path[plen - 1] == '/') {
                snprintf(fullpath, sizeof(fullpath), "%s%s", path, entry->d_name);
            } else {
                snprintf(fullpath, sizeof(fullpath), "%s/%s", path, entry->d_name);
            }

            if (is_excepted(entry->d_name, fullpath, opts)) continue;

            walk_dir(fullpath, out, opts, false);
        }
        closedir(dir);
    }
}

void process_path(const char *path, StrBuf *out, GrabOptions *opts) {
    walk_dir(path, out, opts, true);
}
