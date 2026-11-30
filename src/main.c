#include "buffer.h"
#include "clipboard.h"
#include "walker.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_usage(void) {
    printf("Usage:\n");
    printf("  grab <file_or_dir>              Copy files or directories\n");
    printf("  grab find <query> [-c N] [path]  Search string with N context lines (default: 5)\n");
    printf("  grab fn <name> [path]            Extract full function definition\n");
}

int main(int argc, char **argv) {
    if (argc < 2) {
        print_usage();
        return 1;
    }

    GrabOptions opts = {
        .mode = MODE_ALL,
        .query = NULL,
        .context_lines = 5,
        .files_matched = 0
    };
    const char *target_path = ".";

    if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
        print_usage();
        return 0;
    } else if (strcmp(argv[1], "find") == 0) {
        if (argc < 3) {
            fprintf(stderr, "Error: search query required\n");
            return 1;
        }
        opts.mode = MODE_FIND;
        opts.query = argv[2];

        for (int i = 3; i < argc; i++) {
            if (strcmp(argv[i], "-c") == 0 && i + 1 < argc) {
                opts.context_lines = atoi(argv[++i]);
            } else {
                target_path = argv[i];
            }
        }
    } else if (strcmp(argv[1], "fn") == 0) {
        if (argc < 3) {
            fprintf(stderr, "Error: function name required\n");
            return 1;
        }
        opts.mode = MODE_FN;
        opts.query = argv[2];
        if (argc >= 4) {
            target_path = argv[3];
        }
    } else {
        opts.mode = MODE_ALL;
        target_path = argv[1];
    }

    StrBuf out;
    sb_init(&out);

    process_path(target_path, &out, &opts);

    if (out.len == 0) {
        printf("Nothing found.\n");
        sb_free(&out);
        return 0;
    }

    printf("Copied %zu bytes from %d file(s) to X11 clipboard.\n", out.len, opts.files_matched);
    copy_to_clipboard(out.data, out.len);

    sb_free(&out);
    return 0;
}
