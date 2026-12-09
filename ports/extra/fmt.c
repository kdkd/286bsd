/* Paragraph filling in the style of FreeBSD 2.2.8 fmt.
   Original and notice: /usr/src/freebsd-2.2.8/usr.bin/fmt/fmt.c. */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int goal = 65;
static int maximum = 75;
static int centered;
static int column, indent, gap;

static int emit(char *text, int length)
{
    int sent;
    while (length) {
        sent = write(1, text, length);
        if (sent <= 0) return -1;
        text = text + sent;
        length -= sent;
    }
    return 0;
}

static int blanks(int count)
{
    int n;
    while (count > 0) {
        n = count > 16 ? 16 : count;
        if (emit("                ", n)) return -1;
        count -= n;
    }
    return 0;
}

static int leader(int count)
{
    while (count >= 8) {
        if (emit("\t", 1)) return -1;
        count -= 8;
    }
    return blanks(count);
}

static int flush_line(void)
{
    if (column && emit("\n", 1)) return -1;
    column = 0;
    gap = 0;
    return 0;
}

static int format_line(char *line, int length)
{
    int start = 0, end, width, candidate, first;

    while (length && line[length-1] == ' ') length--;
    if (!length) {
        if (flush_line()) return -1;
        return emit("\n", 1);
    }
    while (line[start] == ' ') start++;
    first = start;
    if (centered || line[start] == '.') {
        if (flush_line()) return -1;
        width = length-start;
        if (centered) first = (goal-width)/2;
        if ((centered ? blanks(first) : leader(first)) || emit(line+start, width)) return -1;
        return emit("\n", 1);
    }

    if (first > indent || indent-first > 8) {
        if (flush_line()) return -1;
    }
    indent = first;
    while (start < length) {
        end = start;
        while (end < length && line[end] != ' ') {
            if (line[end] == '\\' && end+1 < length && line[end+1] == ' ') end++;
            end++;
        }
        width = end-start;
        candidate = column+gap+width;
        if (column && candidate > goal &&
            (candidate > maximum || candidate-goal > goal-column-gap)) {
            if (flush_line()) return -1;
        }
        if (!column) {
            gap = indent;
            if (leader(gap)) return -1;
        } else if (blanks(gap)) return -1;
        if (emit(line+start, width)) return -1;
        column += gap+width;
        start = end;
        while (start < length && line[start] == ' ') start++;
        gap = start-end;
        if (!gap) gap = strchr(".:!", line[end-1]) ? 2 : 1;
    }
    return 0;
}

static int process(int fd)
{
    char local[512];
    char *line = local, *heap = NULL, *larger;
    unsigned char chunk[128];
    int used = 0, capacity = sizeof(local), n, i, ch, count;

    while ((n = read(fd, chunk, sizeof(chunk))) > 0) {
        for (i = 0; i < n; i++) {
            ch = chunk[i];
            if (ch == '\n') {
                if (format_line(line, used)) return 1;
                used = 0;
            } else if (ch == '\b') {
                if (used) used--;
            } else if (ch == '\t' || (ch >= ' ' && ch != 127)) {
                count = ch == '\t' ? 8-(used & 7) : 1;
                if (ch == '\t') ch = ' ';
                if (used+count > capacity) {
                    if (capacity == 4096) return 1;
                    capacity *= 2;
                    larger = realloc(heap, capacity);
                    if (!larger) return 1;
                    if (!heap) memcpy(larger, local, used);
                    heap = larger;
                    line = larger;
                }
                while (count--) line[used++] = ch;
            }
        }
    }
    if (n < 0 || (used && format_line(line, used))) return 1;
    free(heap);
    return 0;
}

static int width_arg(char *text)
{
    int value = 0, digit;
    if (*text < '0' || *text > '9') return 0;
    while (*text) {
        digit = *text++ - '0';
        if (digit < 0 || digit > 9) return 0;
        if (value <= 409) value = value*10+digit;
        else value = 4097;
    }
    if (!value || value > 4096) return -1;
    return value;
}

static int usage(void)
{
    fputs("usage: fmt [-c] [goal [maximum]] [file ...]\n", stderr);
    return 2;
}

int main(int argc, char **argv)
{
    int arg = 1, value, fd, status = 0, failed_open = 0;

    if (arg < argc && !strcmp(argv[arg], "-c")) {
        centered = 1;
        arg++;
    }
    if (arg < argc) {
        value = width_arg(argv[arg]);
        if (value < 0) return usage();
        if (value) {
            goal = value;
            arg++;
            if (arg < argc) {
                value = width_arg(argv[arg]);
                if (value < 0) return usage();
                if (value) {
                    maximum = value;
                    arg++;
                }
            }
        }
    }
    if (goal >= maximum) return usage();
    if (arg < argc && !strcmp(argv[arg], "--")) arg++;
    if (arg == argc) status = process(0);
    while (!status && arg < argc) {
        fd = strcmp(argv[arg], "-") ? open(argv[arg], O_RDONLY) : 0;
        if (fd < 0) {
            fputs(argv[arg], stderr);
            fputs(": cannot open\n", stderr);
            failed_open = 1;
        } else {
            status = process(fd);
            if (fd) close(fd);
        }
        arg++;
    }
    if (!status && !flush_line()) return failed_open;
    fputs("fmt: input, output, or memory error\n", stderr);
    return 1;
}
