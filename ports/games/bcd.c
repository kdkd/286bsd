/*
 * Copyright (c) 1989, 1993
 *	The Regents of the University of California.  All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * Steve Hayman of the Indiana University Computer Science Dept.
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

/* Punch patterns from FreeBSD 2.2.8 games/bcd/bcd.c. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define COLUMNS 48

static int holes[95] = {
    0x0, 0x206, 0x20a, 0x042, 0x442, 0x222, 0x800, 0x406,
    0x812, 0x412, 0x422, 0xa00, 0x242, 0x400, 0x842, 0x300,
    0x200, 0x100, 0x080, 0x040, 0x020, 0x010, 0x008, 0x004,
    0x002, 0x001, 0x012, 0x40a, 0x80a, 0x212, 0x00a, 0x006,
    0x022, 0x900, 0x880, 0x840, 0x820, 0x810, 0x808, 0x804,
    0x802, 0x801, 0x500, 0x480, 0x440, 0x420, 0x410, 0x408,
    0x404, 0x402, 0x401, 0x280, 0x240, 0x220, 0x210, 0x208,
    0x204, 0x202, 0x201, 0x082, 0x822, 0x600, 0x282, 0x30f,
    0x900, 0x880, 0x840, 0x820, 0x810, 0x808, 0x804, 0x802,
    0x801, 0x500, 0x480, 0x440, 0x420, 0x410, 0x408, 0x404,
    0x402, 0x401, 0x280, 0x240, 0x220, 0x210, 0x208, 0x204,
    0x202, 0x201, 0x082, 0x806, 0x822, 0x600, 0x282,
};

static int card_row(char *line, int length, int terminal)
{
    if (terminal) line[length++] = '\r';
    line[length++] = '\n';
    return (int)fwrite(line, 1, length, stdout) != length;
}

static int print_card(char *text, int terminal)
{
    char line[COLUMNS + 4];
    char *row_symbols = "   123456789";
    int patterns[COLUMNS];
    int column, ch, row, mask;

    line[0] = ' ';
    memset(line + 1, '_', COLUMNS);
    if (card_row(line, COLUMNS + 1, terminal)) return 1;

    line[0] = '/';
    line[COLUMNS + 1] = '|';
    for (column = 0; column < COLUMNS; column++) {
        ch = *text & 255;
        if (ch && ch != '\n') text++;
        if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
        patterns[column] = 0;
        if (ch >= ' ' && ch <= '~') patterns[column] = holes[ch - ' '];
        line[column + 1] = patterns[column] ? ch : ' ';
    }
    if (card_row(line, COLUMNS + 2, terminal)) return 1;

    line[0] = '|';
    mask = 0x800;
    for (row = 0; row < 12; row++) {
        for (column = 0; column < COLUMNS; column++) {
            line[column + 1] = patterns[column] & mask ? ']' : row_symbols[row];
        }
        if (card_row(line, COLUMNS + 2, terminal)) return 1;
        mask = mask >> 1;
    }
    memset(line + 1, '_', COLUMNS);
    return card_row(line, COLUMNS + 2, terminal);
}

int main(int argc, char **argv)
{
    char input[COLUMNS + 2];
    int i, ch, terminal = isatty(1);

    if (argc > 1) {
        for (i = 1; i < argc; i++) if (print_card(argv[i], terminal)) return 1;
        return 0;
    }
    while (fgets(input, sizeof(input), stdin)) {
        if (print_card(input, terminal)) return 1;
        if (!strchr(input, '\n')) {
            do { ch = getchar(); } while (ch >= 0 && ch != '\n');
        }
    }
    return ferror(stdin) != 0;
}
