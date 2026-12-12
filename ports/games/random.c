/*
 * Copyright (c) 1994
 *	The Regents of the University of California.  All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * Guy Harris at Network Appliance Corp.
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

/* Adapted from FreeBSD 2.2.8 games/random/random.c. */
#include <stdio.h>
#include <sys/time.h>
#include <unistd.h>

static int state;

static int denominator(char *arg)
{
    int value = 0, digit;

    if (*arg == '+') arg++;
    while (*arg) {
        digit = *arg++ - '0';
        if (digit < 0 || digit > 9 || value > 3276 ||
            (value == 3276 && digit > 7)) return 0;
        value = value * 10 + digit;
    }
    return value;
}

/* Discard the incomplete final bucket so every residue has equal odds. */
static int draw(int bound, int limit)
{
    int value;

    do {
        /* This 15-bit xorshift visits all 32767 nonzero states. */
        state = state ^ ((state & 1023) << 5);
        state = state ^ (state >> 7);
        state = state ^ ((state & 2047) << 4);
        value = state - 1;
    } while (value >= limit);
    return value % bound;
}

static int usage(void)
{
    fputs("usage: random [-er] [denominator]\n", stderr);
    return 1;
}

int main(int argc, char **argv)
{
    int bound = 2, ch, limit, selected, random_exit = 0;
    int now[4]; /* Two little-endian 32-bit time fields. */

    while ((ch = getopt(argc, argv, "er")) != -1) {
        if (ch == 'e') random_exit = 1;
        else if (ch != 'r') return usage();
    }
    if (argc - optind > 1) return usage();
    if (optind < argc) bound = denominator(argv[optind]);
    if (!bound || (random_exit && bound > 255)) return usage();
    limit = 32767 - 32767 % bound;
    state = getpid() & 32767;
    if (gettimeofday(now, 0) == 0)
        state = (state ^ now[0] ^ now[2]) & 32767;
    if (!state) state = 1;

    if (random_exit) return draw(bound, limit);
    /* Worker stdio writes immediately, including when -r is used. */
    selected = draw(bound, limit) == 0;
    while ((ch = fgetc(stdin)) != EOF) {
        if (selected && fputc(ch, stdout) == EOF) return 2;
        if (ch == '\n') selected = draw(bound, limit) == 0;
    }
    return ferror(stdin) ? 2 : 0;
}
