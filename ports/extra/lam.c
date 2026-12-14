/* Copyright (c) 1993 The Regents of the University of California.
 * See lam-notice.h for the redistribution terms. */

/* Adapted from John Kunze's lam in FreeBSD 2.2.8. */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { FIELDS = 7, COLSIZE = 6, CAPACITY = 512, CHUNK = 32, OUTPUT = 96 };
enum { FD, SEP, END, WIDTH, MAX, FLAGS };
enum { LEFT = 1, ZERO = 2, PAD = 4 };

static unsigned char input[(FIELDS + 1) * CHUNK];
static unsigned char offset[FIELDS + 1];
static unsigned char available[FIELDS + 1];
static char output[OUTPUT];
static int output_used;

static int decimal(char *p, int end)
{
    int value = 0, digit;

    while (*p) {
        digit = *p - '0';
        if (digit < 0 || digit > 9) break;
        value = value * 10 + digit;
        if (value > CAPACITY) return -1;
        p++;
    }
    if (*p && *p != end) return -1;
    return value;
}

static int format(int *column, char *arg, int option)
{
    int flags = 0, width, max = -1;
    char *dot;

    if (*arg == '-') {
        flags = LEFT;
        arg++;
    }
    if (*arg == '0' && !flags) flags = ZERO;
    if (!*arg) return -1;
    width = decimal(arg, '.');
    dot = strchr(arg, '.');
    if (dot) {
        arg = dot + 1;
        if (*arg < '0' || *arg > '9') return -1;
        max = decimal(arg, 0);
        if (max < 0) return -1;
    }
    if (width < 0) return -1;
    if ((option | 32) == 'p') flags |= PAD;
    column[WIDTH] = width;
    column[MAX] = max;
    column[FLAGS] = flags;
    return 0;
}

static int usage(void)
{
    fputs("usage: lam [-f width.max | -p width.max] [-s SEP] [-t CHAR] FILE ...\n", stderr);
    return 1;
}

static int input_byte(int fd, int slot)
{
    unsigned char *block = input + slot * CHUNK;
    int count;

    if (offset[slot] == available[slot]) {
        count = read(fd, block, CHUNK);
        if (count <= 0) return count ? -2 : -1;
        offset[slot] = 0;
        available[slot] = count;
    }
    return block[offset[slot]++];
}

/* Return the stored length, -1 for EOF before a fragment, or -2 on error. */
static int fragment(int *column, char *text, int slot)
{
    int fd = column[FD], end = column[END], limit = column[MAX], len = 0;
    int ch;
    int seen = 0, clipped = 0;

    if (fd < 0) return -1;
    if (limit < 0) limit = CAPACITY;
    /* Every '-' operand takes its next fragment from the same input. */
    if (!fd) slot = 0;
    for (;;) {
        ch = input_byte(fd, slot);
        if (ch == -2) return -2;
        if (ch == -1) {
            if (fd) close(fd);
            column[FD] = -1;
            if (!seen) return -1;
            break;
        }
        if (ch == end) {
            if (!clipped && end == 10 && len && text[len-1] == 13) len--;
            break;
        }
        seen = 1;
        if (len < limit) text[len++] = ch;
        else clipped = 1;
    }
    if (clipped && column[MAX] < 0) return -2;
    return len;
}

static int flush_output(void)
{
    int count = output_used;
    output_used = 0;
    return count && (int)fwrite(output, 1, count, stdout) != count;
}

static int output_span(char *text, int length, int fill)
{
    int count;

    while (length) {
        count = OUTPUT - output_used;
        if (count > length) count = length;
        if (text) {
            memcpy(output + output_used, text, count);
            text += count;
        } else memset(output + output_used, fill, count);
        output_used += count;
        length -= count;
        if (output_used == OUTPUT && flush_output()) return -1;
    }
    return 0;
}

static int output_string(char *text)
{
    return output_span(text, strlen(text), 0);
}

static int emit(int *column, char *text, int len)
{
    int space, ch, left = column[FLAGS] & LEFT;

    if (len < 0) {
        if (!(column[FLAGS] & PAD)) return 0;
        len = 0;
    }
    space = column[WIDTH] - len;
    ch = column[FLAGS] & ZERO ? '0' : ' ';
    if (!left && space > 0 && output_span(0, space, ch)) return -1;
    if (output_span(text, len, 0)) return -1;
    return left && space > 0 ? output_span(0, space, ch) : 0;
}

int main(int argc, char **argv)
{
    int cols[FIELDS * COLSIZE], next[COLSIZE] = {0, 0, 10, 0, -1, 0};
    char text[CAPACITY], *arg;
    int i, c, slot, files = 0, sticky = 0, joined = 0, active, len, k, sep, terminal, suffix = 0;

    for (i = 1; i < argc; i++) {
        arg = argv[i];
        if (arg[0] == '-' && arg[1]) {
            c = arg[1];
            slot = i;
            arg = arg + 2;
            if (!*arg) {
                i++;
                if (i == argc) return usage();
                arg = argv[i];
            }
            if ((c | 32) == 's') {
                /* Encode attached arguments with a negative index. */
                next[SEP] = i == slot ? -i : i;
                suffix = next[SEP];
                sticky = (sticky & ~1) | (c == 'S');
            } else if ((c | 32) == 't') {
                if (!arg[0] || arg[1]) return usage();
                next[END] = arg[0] & 255;
                joined = 1;
                sticky = (sticky & ~2) | ((c == 'T') << 1);
            } else if ((c | 32) == 'p' || (c | 32) == 'f') {
                if (format(next, arg, c)) return usage();
                sticky = (sticky & ~4) | ((c == 'P' || c == 'F') << 2);
            } else return usage();
            continue;
        }
        if (files == FIELDS) return usage();
        next[FD] = strcmp(arg, "-") ? open(arg, O_RDONLY) : 0;
        if (next[FD] < 0) {
            fprintf(stderr, "lam: cannot open %s\n", arg);
            return 1;
        }
        slot = files++ * COLSIZE;
        suffix = 0;
        for (k = 0; k < COLSIZE; k++) cols[slot+k] = next[k];
        if (!(sticky & 1)) next[SEP] = 0;
        if (!(sticky & 2)) next[END] = 10;
        if (!(sticky & 4)) {
            next[WIDTH] = 0;
            next[MAX] = -1;
            next[FLAGS] = 0;
        }
    }
    if (!files) return usage();
    terminal = isatty(1);

    for (;;) {
        active = 0;
        for (i = 0; i < files; i++) {
            slot = i * COLSIZE;
            len = fragment(&cols[slot], text, i + 1);
            if (len == -2) break;
            if (len < 0 && !active) continue;
            for (k = active; k <= i; k++) {
                sep = cols[k*COLSIZE+SEP];
                if (sep < 0 && output_string(argv[-sep] + 2)) break;
                if (sep > 0 && output_string(argv[sep])) break;
                if (emit(&cols[k*COLSIZE], text, k == i ? len : -1)) break;
            }
            if (k <= i) break;
            active = i + 1;
        }
        if (i < files) break;
        if (!active) {
            if (!flush_output()) return 0;
            break;
        }
        if (suffix < 0 && output_string(argv[-suffix] + 2)) break;
        if (suffix > 0 && output_string(argv[suffix])) break;
        if (!joined && output_span("\n", 1, 0)) break;
        if (terminal && flush_output()) break;
    }
    flush_output();
    fputs("lam: I/O error or fragment exceeds 512 bytes\n", stderr);
    return 1;
}
