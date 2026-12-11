#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int match_file(int fd, int first, int quiet)
{
    char buffer[128];
    char *marker = "@(#)";
    int count, index, ch, matched = 0, found = 0;

    while ((count = read(fd, buffer, sizeof(buffer))) > 0) {
        for (index = 0; index < count; index++) {
            ch = buffer[index];
            if (matched == 4) {
                if (!ch || ch == '"' || ch == '>' || ch == '\\' ||
                    ch == '\r' || ch == '\n') {
                    putchar('\n');
                    if (first) return 1;
                    matched = 0;
                } else {
                    putchar(ch);
                }
            } else if (ch == marker[matched]) {
                matched++;
                if (matched == 4) {
                    found = 1;
                    if (!quiet) putchar('\t');
                }
            } else {
                matched = ch == '@';
            }
        }
    }
    if (matched == 4) putchar('\n');
    if (count < 0 && !found) return -1;
    return found;
}

static void cannot_read(char *name)
{
    write(2, "what: cannot read ", 18);
    write(2, name, strlen(name));
    write(2, "\r\n", 2);
}

int main(int argc, char **argv)
{
    int option, first = 0, quiet = 0, found = 0, fd, result;
    char *name;

    while ((option = getopt(argc, argv, "qs")) != -1) {
        if (option == 's') first = 1;
        else if (option == 'q') quiet = 1;
        else {
            fputs("usage: what [-qs] [file ...]\n", stderr);
            return 1;
        }
    }
    if (optind == argc) {
        result = match_file(0, first, quiet);
        if (result < 0 && !quiet) cannot_read("standard input");
        return result != 1;
    }
    while (optind < argc) {
        name = argv[optind];
        optind++;
        fd = open(name, O_RDONLY, 0);
        if (fd < 0) {
            if (!quiet) cannot_read(name);
            continue;
        }
        if (!quiet) printf("%s:\n", name);
        result = match_file(fd, first, quiet);
        close(fd);
        if (result == 1) found = 1;
        else if (result < 0 && !quiet) cannot_read(name);
    }
    return !found;
}
