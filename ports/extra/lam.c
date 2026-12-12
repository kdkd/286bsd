/*-
 * Copyright (c) 1993
 *	The Regents of the University of California.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *	This product includes software developed by the University of
 *	California, Berkeley and its contributors.
 * 4. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/* Adapted from John Kunze's lam in FreeBSD 2.2.8. */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { FIELDS = 7, COLSIZE = 6, CAPACITY = 512 };
enum { FD, SEP, END, WIDTH, MAX, FLAGS };
enum { LEFT = 1, ZERO = 2, PAD = 4 };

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

/* Return the stored length, -1 for EOF before a fragment, or -2 on error. */
static int fragment(int *column, char *text)
{
    char c[1];
    int n, end = column[END], limit = column[MAX], len = 0;
    int seen = 0, clipped = 0;

    if (column[FD] < 0) return -1;
    if (limit < 0) limit = CAPACITY;
    for (;;) {
        n = read(column[FD], c, 1);
        if (n < 0) return -2;
        if (!n) {
            if (column[FD]) close(column[FD]);
            column[FD] = -1;
            if (!seen) return -1;
            break;
        }
        if ((c[0] & 255) == end) {
            if (!clipped && end == 10 && len && text[len-1] == 13) len--;
            break;
        }
        seen = 1;
        if (len < limit) text[len++] = c[0];
        else clipped = 1;
    }
    if (clipped && column[MAX] < 0) return -2;
    return len;
}

static int emit(int *column, char *text, int len)
{
    int space, ch, written, left = column[FLAGS] & LEFT;

    if (len < 0) {
        if (!(column[FLAGS] & PAD)) return 0;
        len = 0;
    }
    space = column[WIDTH] - len;
    ch = column[FLAGS] & ZERO ? '0' : ' ';
    if (!left) while (space-- > 0) if (putchar(ch) == EOF) return -1;
    if (len) {
        written = fwrite(text, 1, len, stdout);
        if (written != len) return -1;
    }
    if (left) while (space-- > 0) if (putchar(ch) == EOF) return -1;
    return 0;
}

int main(int argc, char **argv)
{
    int cols[FIELDS * COLSIZE], next[COLSIZE] = {0, 0, 10, 0, -1, 0};
    char text[CAPACITY], *arg;
    int i, c, slot, files = 0, sticky = 0, joined = 0, active, len, k, sep, suffix = 0;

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

    for (;;) {
        active = 0;
        for (i = 0; i < files; i++) {
            slot = i * COLSIZE;
            len = fragment(&cols[slot], text);
            if (len == -2) break;
            if (len < 0 && !active) continue;
            for (k = active; k <= i; k++) {
                sep = cols[k*COLSIZE+SEP];
                if (sep < 0 && fputs(argv[-sep]+2, stdout) < 0) break;
                if (sep > 0 && fputs(argv[sep], stdout) < 0) break;
                if (emit(&cols[k*COLSIZE], text, k == i ? len : -1)) break;
            }
            if (k <= i) break;
            active = i + 1;
        }
        if (i < files) break;
        if (!active) return 0;
        sep = suffix;
        if (sep < 0 && fputs(argv[-sep]+2, stdout) < 0) break;
        if (sep > 0 && fputs(argv[sep], stdout) < 0) break;
        if (!joined && putchar(10) == EOF) break;
    }
    fputs("lam: I/O error or fragment exceeds 512 bytes\n", stderr);
    return 1;
}
