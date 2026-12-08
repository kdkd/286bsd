/*
 * Copyright (c) 1989, 1993
 *	The Regents of the University of California.  All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * Rick Adams.
 *
 * Authors:
 *	Stan King, John Eldridge, based on algorithm suggested by
 *	Bob Morris
 * 29-Sep-82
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

/* Fixed-point adaptation of Berkeley caesar.
   Original and notice: /usr/src/freebsd-2.2.8/games/caesar/caesar.c. */
#include <string.h>
#include <unistd.h>

static int letter(int ch)
{
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return ch - 'a';
    return -1;
}

static int guess(char *sample, int length)
{
    int counts[26];
    int i, index, rotation, score, best = -1, winner = 0;
    /* Log frequency relative to J, in eighths, encoded from ASCII '0'. */
    char *weights = "ZLTV^OTYY0CTRYZO7XY[QHO>P3";

    memset(counts, 0, sizeof(counts));
    for (i = 0; i < length; i++) {
        index = letter(sample[i]);
        if (index >= 0) counts[index]++;
    }
    for (rotation = 0; rotation < 26; rotation++) {
        score = 0;
        for (i = 0; i < 26; i++) {
            score += counts[i] * (weights[(i + rotation) % 26] - '0');
        }
        if (score > best) {
            winner = rotation;
            best = score;
        }
    }
    return winner;
}

static int parse_rotation(char *text)
{
    int value = 0, digit;

    if (!*text) return -1;
    while (*text) {
        digit = *text++ - '0';
        if (digit < 0 || digit > 9) return -1;
        value = (value * 10 + digit) % 26;
    }
    return value;
}

static int rotate(char *block, int length, int rotation)
{
    int i, index, count, base;

    for (i = 0; i < length; i++) {
        index = letter(block[i]);
        if (index >= 0) {
            base = block[i] - index;
            block[i] = base + (index + rotation) % 26;
        }
    }
    i = 0;
    while (i < length) {
        count = write(1, &block[i], length - i);
        if (count <= 0) return 1;
        i += count;
    }
    return 0;
}

int main(int argc, char **argv)
{
    char block[512];
    int rotation = 0, used = 0, count, capacity = sizeof(block);
    char *usage = "usage: caesar [rotation]\r\n";

    if (argc > 2 || (argc == 2 && (rotation = parse_rotation(argv[1])) < 0)) {
        write(2, usage, strlen(usage));
        return 2;
    }
    if (argc == 1) {
        while (used < capacity) {
            count = read(0, &block[used], capacity - used);
            if (count < 0) return 1;
            if (!count) break;
            used += count;
        }
        rotation = guess(block, used);
        if (rotate(block, used, rotation)) return 1;
    }
    while ((count = read(0, block, capacity)) > 0) {
        if (rotate(block, count, rotation)) return 1;
    }
    return count < 0;
}
