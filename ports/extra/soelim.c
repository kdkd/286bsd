/* FreeBSD 2.2.8 soelim request syntax, with a bounded include stack. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { LINE_BYTES = 128, INCLUDE_LIMIT = 5 };

static void warn_path(char *path, char *message)
{
    fprintf(stderr, "soelim: %s: %s\n", path, message);
}

static int horizontal(int byte)
{
    return byte == ' ' || byte == '\t';
}

static int line_end(int byte)
{
    return byte == '\n' || byte == '\r' || byte == 0;
}

static int expand(FILE *input, int depth)
{
    char line[LINE_BYTES];
    char *path, *end, *rest;
    int length, saved, newline, status = 0, at_start = 1;
    FILE *included;

    while (fgets(line, sizeof(line), input)) {
        length = strlen(line);
        newline = length && line[length - 1] == '\n';
        if (at_start && (newline || length < LINE_BYTES - 1) &&
            !strncmp(line, ".so", 3) && horizontal(line[3])) {
            path = line + 4;
            while (horizontal(*path)) path++;
            end = path;
            while (!horizontal(*end) && !line_end(*end)) end++;
            rest = end;
            while (horizontal(*rest)) rest++;
            if (path != end && line_end(*rest)) {
                saved = *end;
                *end = 0;
                included = 0;
                if (depth < INCLUDE_LIMIT) included = fopen(path, "r");
                if (included) {
                    status |= expand(included, depth + 1);
                    if (fclose(included) < 0) status = 1;
                    at_start = 1;
                    continue;
                }
                if (depth == INCLUDE_LIMIT) warn_path(path, "include depth limit");
                else warn_path(path, "cannot open include");
                *end = saved;
                status = 1;
            }
        }
        if (fputs(line, stdout) < 0) return 1;
        at_start = newline;
    }
    if (ferror(input)) return 1;
    return status;
}

int main(int argc, char **argv)
{
    int i, status = 0;
    FILE *input;

    if (argc == 1) return expand(stdin, 0);
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-")) {
            status |= expand(stdin, 0);
            continue;
        }
        input = fopen(argv[i], "r");
        if (!input) {
            warn_path(argv[i], "cannot open file");
            status = 1;
            continue;
        }
        status |= expand(input, 0);
        if (fclose(input) < 0) status = 1;
    }
    return status;
}
