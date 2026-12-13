#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { INPUT_BYTES = 128, TAG_BODY = 254, PREFIX = 5 };

static int is_tag(char *body, int length)
{
    int at = 0;

    while (at < length && isalpha(body[at])) at++;
    return at && at + 2 <= length && body[at] == ':' &&
        body[at + 1] == ' ' && body[length - 1] == ' ';
}

/* A rejected record's closing dollar can start another record. */
static int scan(int fd)
{
    unsigned char input[INPUT_BYTES];
    char record[PREFIX + TAG_BODY + 2];
    int count, cursor, byte, used = 0, started = 0, found = 0;

    memcpy(record, "    $", PREFIX);
    while ((count = read(fd, input, INPUT_BYTES)) > 0) {
        for (cursor = 0; cursor < count; cursor++) {
            byte = input[cursor];
            if (byte == '$') {
                if (started && is_tag(record + PREFIX, used)) {
                    used += PREFIX;
                    record[used++] = '$';
                    record[used++] = '\n';
                    if ((int)fwrite(record, 1, used, stdout) != used) return -2;
                    found = 1;
                    started = 0;
                } else started = 1;
                used = 0;
            } else if (started) {
                if (used == TAG_BODY || byte < ' ' || byte > '~') started = 0;
                else record[PREFIX + used++] = byte;
            }
        }
    }
    return count < 0 ? -1 : found;
}

static int scan_file(char *path, int quiet)
{
    int named = path && strcmp(path, "-");
    int fd = named ? open(path, O_RDONLY) : 0;
    int result;

    if (!named) path = "standard input";
    if (fd < 0) {
        fprintf(stderr, "ident: %s: cannot open\n", path);
        return 1;
    }
    result = -2;
    if (!named || printf("%s:\n", path) >= 0) result = scan(fd);
    if (named && close(fd) && result >= 0) result = -1;
    if (result == -2) {
        fputs("ident: standard output: write error\n", stderr);
        return 2;
    }
    if (result < 0) {
        fprintf(stderr, "ident: %s: read error\n", path);
        return 1;
    }
    if (!result && !quiet) fprintf(stderr, "ident: %s: no keyword strings\n", path);
    return 0;
}

int main(int argc, char **argv)
{
    int option, quiet = 0, arg, result, status = 0;

    while ((option = getopt(argc, argv, "q")) != -1) {
        if (option != 'q') {
            fputs("usage: ident [-q] [file ...]\n", stderr);
            return 2;
        }
        quiet = 1;
    }
    if (optind == argc) return scan_file(0, quiet) != 0;
    for (arg = optind; arg < argc; arg++) {
        result = scan_file(argv[arg], quiet);
        if (result == 2) return 1;
        status |= result;
    }
    return status;
}
