/* Display-column handling follows the FreeBSD 2.2.8 fold utility.
 * Original source and license: /usr/src/freebsd-2.2.8/usr.bin/fold/fold.c.
 */
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

static int column_after(int ch, int column, int bytes)
{
    if (ch == '\n') return 0;
    if (!bytes) {
        if (ch == '\b' && column) return column - 1;
        if (ch == '\b' || ch == '\r') return 0;
        if (ch == '\t') {
            if (column >= 32760) return -1;
            return (column + 8) & 32760;
        }
    }
    if (column == 32767) return -1;
    return column + 1;
}

static int fold_input(int fd, int width, int bytes)
{
    char input[128];
    char output[384];
    char ch;
    int count, i, used, written, sent;
    int column = 0, next, previous = 0;
    int terminal = isatty(1);

    while ((count = read(fd, input, 128)) > 0) {
        used = 0;
        for (i = 0; i < count; i++) {
            ch = input[i];
            next = column_after(ch, column, bytes);
            if (next < 0 || next > width) {
                if (terminal) output[used++] = '\r';
                output[used] = '\n';
                used++;
                next = column_after(ch, 0, bytes);
            }
            if (terminal && ch == '\n' && previous != '\r') output[used++] = '\r';
            output[used] = ch;
            used++;
            column = next;
            previous = ch;
        }
        sent = 0;
        while (sent < used) {
            written = write(1, &output[sent], used - sent);
            if (written <= 0) return 1;
            sent += written;
        }
    }
    return count < 0;
}

static int read_width(char *text)
{
    int width = 0, digit;

    while (*text) {
        digit = *text - '0';
        text++;
        if (digit < 0 || digit > 9) return 0;
        if (width > 3276 || (width == 3276 && digit > 7)) return 0;
        width = width * 10 + digit;
    }
    return width;
}

static int usage(void)
{
    char *message = "usage: fold [-b] [-w WIDTH] [FILE ...]\r\n";

    write(2, message, strlen(message));
    return 2;
}

int main(int argc, char **argv)
{
    int width = 80, bytes = 0, option, fd, status = 0;

    if (argc > 1 && argv[1][0] == '-') {
        option = read_width(&argv[1][1]);
        if (option) {
            width = option;
            optind++;
        }
    }
    while ((option = getopt(argc, argv, "bw:")) != -1) {
        if (option == 'b') bytes = 1;
        else if (option == 'w') {
            width = read_width(optarg);
            if (!width) return usage();
        } else return usage();
    }
    if (optind == 1 && argc == 2) {
        option = read_width(argv[1]);
        if (option) {
            width = option;
            optind++;
        }
    }
    if (optind == argc) return fold_input(0, width, bytes);
    while (optind < argc) {
        fd = 0;
        if (strcmp(argv[optind], "-")) fd = open(argv[optind], O_RDONLY);
        if (fd < 0 || fold_input(fd, width, bytes)) {
            write(2, "fold: ", 6);
            write(2, argv[optind], strlen(argv[optind]));
            write(2, ": I/O error\r\n", 13);
            status = 1;
        }
        if (fd > 0) close(fd);
        optind++;
    }
    return status;
}
