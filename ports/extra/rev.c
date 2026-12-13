/* Line reversal in the style of FreeBSD 2.2.8 rev.
   Original and notice: /usr/src/freebsd-2.2.8/usr.bin/rev/rev.c. */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int reverse_line(char *line, int length, int terminal)
{
    int left = 0, right = length - 1, byte;

    while (left < right) {
        byte = line[left];
        line[left++] = line[right];
        line[right--] = byte;
    }
    if (terminal) {
        if ((int)fwrite(line, 1, length, stdout) != length) return 1;
        return fwrite("\r\n", 1, 2, stdout) != 2;
    }
    line[length++] = '\n';
    return (int)fwrite(line, 1, length, stdout) != length;
}

static int reverse_stream(int fd, int terminal)
{
    unsigned char input[128];
    char local[513];
    char *line = local, *heap = NULL, *grown;
    int length = 0, capacity = sizeof(local) - 1, byte, result = 0;
    int next = 0, available = 0;

    for (;;) {
        if (next == available) {
            available = read(fd, input, sizeof(input));
            if (available <= 0) break;
            next = 0;
        }
        byte = input[next++];
        if (byte == '\n') {
            if (length && line[length - 1] == '\r') length--;
            if (reverse_line(line, length, terminal)) {
                result = 2;
                break;
            }
            length = 0;
        } else {
            /* Leave room for the CR in a CRLF at the buffer boundary. */
            if (length == capacity && byte == '\r') {
                line[length++] = byte;
                continue;
            }
            if (length >= capacity) {
                if (capacity == 16384) {
                    result = 3;
                    break;
                }
                capacity *= 2;
                grown = realloc(heap, capacity + 1);
                if (!grown) {
                    result = 3;
                    break;
                }
                if (!heap) memcpy(grown, local, length);
                heap = grown;
                line = grown;
            }
            line[length++] = byte;
        }
    }
    if (!result) {
        if (available < 0) result = 1;
        else if (length > capacity) result = 3;
        else if (length && reverse_line(line, length, terminal)) result = 2;
    }
    free(heap);
    return result;
}

static int report(char *path, char *error)
{
    fputs("rev: ", stderr);
    fputs(path, stderr);
    fputs(": ", stderr);
    fputs(error, stderr);
    return 1;
}

static int reverse_file(char *path, int terminal)
{
    int fd = 0, result, named = path && strcmp(path, "-");

    if (named) fd = open(path, O_RDONLY);
    if (!path) path = "stdin";
    if (fd < 0) return report(path, "cannot open\n");
    result = reverse_stream(fd, terminal);
    if (named && close(fd) && !result) result = 1;
    if (result == 1) return report(path, "read error\n");
    if (result == 2) return 2;
    if (result == 3) return report(path, "input line too long for available memory\n");
    return 0;
}

int main(int argc, char **argv)
{
    int arg, terminal, result, status = 0;

    if (getopt(argc, argv, "") != -1) {
        fputs("usage: rev [file ...]\n", stderr);
        return 1;
    }
    terminal = isatty(1);
    if (optind == argc) {
        result = reverse_file(NULL, terminal);
        if (result == 2) return report("stdout", "write error\n");
        return result;
    }
    for (arg = optind; arg < argc; arg++) {
        result = reverse_file(argv[arg], terminal);
        if (result == 2) return report("stdout", "write error\n");
        if (result) status = 1;
    }
    return status;
}
