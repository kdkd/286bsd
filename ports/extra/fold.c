/* Display-column handling follows the FreeBSD 2.2.8 fold utility.
 * Original source and license: /usr/src/freebsd-2.2.8/usr.bin/fold/fold.c.
 */
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define WORD_BYTES 512
static int word_capacity;

static int write_all(char *data, int size)
{
    int sent = 0, written;

    while (sent < size) {
        written = write(1, data + sent, size - sent);
        if (written <= 0) return 1;
        sent += written;
    }
    return 0;
}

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
    int count, i, used;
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
        if (write_all(output, used)) return 1;
    }
    return count < 0;
}

static char *grow_word_line(char *line)
{
    int size = word_capacity >= 16384 ? 32767 : word_capacity * 2;
    char *grown;

    if (size == word_capacity) return 0;
    if (word_capacity == WORD_BYTES) {
        grown = malloc(size);
        if (grown) memcpy(grown, line, word_capacity);
    } else grown = realloc(line, size);
    if (grown) word_capacity = size;
    return grown;
}

static int finish_words(char *line, int status)
{
    if (word_capacity > WORD_BYTES) free(line);
    return status;
}

static int line_break(char *text, int size, int terminal)
{
    if (write_all(text, size)) return 1;
    if (terminal) return write_all("\r\n", 2);
    return write_all("\n", 1);
}

static int fold_words(int fd, int width, int bytes, char *line)
{
    char input[128];
    char *grown;
    int used = 0, blank = 0, column = 0, terminal = isatty(1);
    int count, i, j, ch, next, cut;

    while ((count = read(fd, input, sizeof(input))) > 0) {
        for (i = 0; i < count; i++) {
            ch = input[i];
            if (ch == '\n') {
                if (line_break(line, used, terminal && (!used || line[used - 1] != '\r')))
                    return finish_words(line, 1);
                used = blank = column = 0;
                continue;
            }
            next = column_after(ch, column, bytes);
            while (next < 0 || next > width) {
                cut = blank ? blank : used;
                if (line_break(line, cut, terminal)) return finish_words(line, 1);
                if (!used) break;
                used -= cut;
                memmove(line, line + cut, used);
                blank = column = 0;
                for (j = 0; j < used; j++)
                    column = column_after(line[j], column, bytes);
                next = column_after(ch, column, bytes);
                if (!used) break;
            }
            if (used == word_capacity) {
                grown = grow_word_line(line);
                if (!grown) {
                    write(2, "fold: word buffer exhausted\r\n", 29);
                    return finish_words(line, 1);
                }
                line = grown;
            }
            line[used++] = ch;
            if (ch == ' ' || ch == '\t') blank = used;
            column = next;
        }
    }
    return finish_words(line, count < 0 || write_all(line, used));
}

static int fold_file(int fd, int width, int bytes, int words)
{
    char local[WORD_BYTES];

    if (!words) return fold_input(fd, width, bytes);
    word_capacity = sizeof(local);
    return fold_words(fd, width, bytes, local);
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
    char *message = "usage: fold [-bs] [-w WIDTH] [FILE ...]\r\n";

    write(2, message, strlen(message));
    return 2;
}

int main(int argc, char **argv)
{
    int width = 80, bytes = 0, words = 0, option, fd, status = 0;

    if (argc > 1 && argv[1][0] == '-') {
        option = read_width(&argv[1][1]);
        if (option) {
            width = option;
            optind++;
        }
    }
    while ((option = getopt(argc, argv, "bsw:")) != -1) {
        if (option == 'b') bytes = 1;
        else if (option == 's') words = 1;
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
    if (optind == argc) return fold_file(0, width, bytes, words);
    while (optind < argc) {
        fd = 0;
        if (strcmp(argv[optind], "-")) fd = open(argv[optind], O_RDONLY);
        if (fd < 0 || fold_file(fd, width, bytes, words)) {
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
