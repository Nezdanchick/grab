#include "buffer.h"
#include "clipboard.h"
#include "walker.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_usage(void) {
    printf("Usage:\n");
    printf("  grab [options] <file_or_dir>              Copy files or directories\n");
    printf("  grab find <query> [options] [path]        Search string with context lines\n");
    printf("  grab fn <name> [options] [path]           Extract full function definition\n\n");
    printf("Options:\n");
    printf("  -c <lines>                                Context lines for find mode (default: 5)\n");
    printf("  -e, --except <dir>                        Exclude directory (can be used multiple times)\n");
    printf("  -h, --help                                Show this help message\n");
}

int main(int argc, char **argv) {
    if (argc < 2) {
        print_usage();
        return 1;
    }

    const char **except_dirs = malloc(sizeof(char *) * (size_t)argc);
    GrabOptions opts = {
        .mode = MODE_ALL,
        .query = NULL,
        .context_lines = 5,
        .files_matched = 0,
        .except_dirs = except_dirs,
        .except_count = 0
    };
    const char *target_path = ".";
    int arg_start = 1;

    if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
        print_usage();
        free(except_dirs);
        return 0;
    } else if (strcmp(argv[1], "find") == 0) {
        if (argc < 3) {
            fprintf(stderr, "Error: search query required\n");
            free(except_dirs);
            return 1;
        }
        opts.mode = MODE_FIND;
        opts.query = argv[2];
        arg_start = 3;
    } else if (strcmp(argv[1], "fn") == 0) {
        if (argc < 3) {
            fprintf(stderr, "Error: function name required\n");
            free(except_dirs);
            return 1;
        }
        opts.mode = MODE_FN;
        opts.query = argv[2];
        arg_start = 3;
    }

    for (int i = arg_start; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage();
            free(except_dirs);
            return 0;
        } else if (strcmp(argv[i], "-c") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: -c requires an argument\n");
                free(except_dirs);
                return 1;
            }
            opts.context_lines = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-e") == 0 || strcmp(argv[i], "--except") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: %s requires a directory argument\n", argv[i]);
                free(except_dirs);
                return 1;
            }
            opts.except_dirs[opts.except_count++] = argv[++i];
        } else {
            target_path = argv[i];
        }
    }

    StrBuf out;
    sb_init(&out);

    process_path(target_path, &out, &opts);

    if (out.len == 0) {
        printf("Nothing found.\n");
        sb_free(&out);
        free(except_dirs);
        return 0;
    }

    printf("Copied %zu bytes from %d file(s) to X11 clipboard.\n", out.len, opts.files_matched);
    copy_to_clipboard(out.data, out.len);

    sb_free(&out);
    free(except_dirs);
    return 0;
}
