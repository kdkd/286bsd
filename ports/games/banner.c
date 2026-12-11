/*
 * Copyright (c) 1980, 1993, 1994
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

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Draw with the Berkeley banner font in /usr/share/games/banner.font. */

#define PAPER_WIDTH 132
#define GLYPH_LIMIT 256
#define MESSAGE_LIMIT 160
#define FONT_HEADER 516

static char message[MESSAGE_LIMIT + 1];

static int read_font(int fd, int offset, char *buffer, int count)
{
    int got;

    if (lseek(fd, offset, SEEK_SET) != offset) return 0;
    while (count > 0) {
        got = read(fd, buffer, count);
        if (got <= 0) return 0;
        buffer = buffer + got;
        count = count - got;
    }
    return 1;
}

static int glyph_record(int fd, int ch, int *offset)
{
    char data[4];
    int length;

    if (ch < 32 || ch >= 128) return 0;
    if (!read_font(fd, 4 + ch * 4, data, 4)) return -1;
    *offset = (data[0] & 255) + ((data[1] & 255) << 8);
    length = (data[2] & 255) + ((data[3] & 255) << 8);
    if (!*offset && !length) return 0;
    if (*offset < FONT_HEADER || length <= 0 || length > GLYPH_LIMIT) return -1;
    return length;
}

static int write_row(char *pixels, int last, char *visible)
{
    char row[PAPER_WIDTH + 2];
    int column, length = 0;

    for (column = 0; column <= last; column++) {
        if (visible[column]) row[length++] = pixels[column];
    }
    row[length++] = 13;
    row[length++] = 10;
    return write(1, row, length) == length;
}

static int draw_glyph(int fd, int offset, int size, char *visible)
{
    char glyph[GLYPH_LIMIT];
    char pixels[PAPER_WIDTH];
    int pc = 0, line = 0, last = 0, code, count;

    if (!read_font(fd, offset, glyph, size)) return 0;
    memset(pixels, ' ', PAPER_WIDTH);
    while (pc < size) {
        code = glyph[pc++] & 255;
        if (code >= 128) {
            count = code & 63;
            if (line + count > PAPER_WIDTH) return 0;
            while (count > 0) {
                if (visible[line] && !write_row(pixels, last, visible)) return 0;
                line++;
                count--;
            }
            if (code > 192) return pc == size;
            memset(pixels, ' ', PAPER_WIDTH);
        } else {
            if (pc == size) return 0;
            count = glyph[pc++] & 255;
            last = code + count;
            if (last >= PAPER_WIDTH) return 0;
            while (code < last) pixels[code++] = '#';
        }
    }
    return 0;
}

static int read_message(void)
{
    int length, next;

    if (isatty(0)) fputs("Message: ", stderr);
    if (!fgets(message, sizeof(message), stdin)) return !ferror(stdin);
    length = strlen(message);
    if (length == MESSAGE_LIMIT && message[length - 1] != 10) {
        next = fgetc(stdin);
        if (next == 13) next = fgetc(stdin);
        if (next != 10 && next != EOF) return 0;
        if (ferror(stdin)) return 0;
    }
    while (length > 0 && (message[length - 1] == 10 || message[length - 1] == 13))
        message[--length] = 0;
    return 1;
}

static int render_error(int fd, char *diagnostic)
{
    close(fd);
    fputs(diagnostic, stderr);
    return 1;
}

static int usage(void)
{
    fputs("usage: banner [-w width] [message ...]\n", stderr);
    return 2;
}

static int input_error(void)
{
    fputs("banner: input exceeds 160 bytes or could not be read\n", stderr);
    return 1;
}

int main(int argc, char **argv)
{
    int width = PAPER_WIDTH, opt, i, fd, offset, size, used = 0;
    char magic[4];
    char visible[PAPER_WIDTH];

    while ((opt = getopt(argc, argv, "w:")) != -1) {
        if (opt != 'w' || strlen(optarg) > 3) return usage();
        for (i = 0; optarg[i]; i++) {
            if (optarg[i] < '0' || optarg[i] > '9') return usage();
        }
        width = atoi(optarg);
        if (width < 1 || width > PAPER_WIDTH) return usage();
    }
    if (optind == argc) {
        if (!read_message()) return input_error();
    } else {
        for (i = optind; i < argc; i++) {
            size = strlen(argv[i]);
            if (i != optind) {
                if (used == MESSAGE_LIMIT) return input_error();
                message[used++] = ' ';
            }
            if (size > MESSAGE_LIMIT - used) return input_error();
            memcpy(message + used, argv[i], size);
            used = used + size;
        }
    }
    if (!message[0]) return 0;
    memset(visible, 0, PAPER_WIDTH);
    for (i = 0; i < width; i++) visible[i * PAPER_WIDTH / width] = 1;
    fd = open("/usr/share/games/banner.font", O_RDONLY);
    if (fd < 0) {
        fputs("banner: cannot open the font\n", stderr);
        return 1;
    }
    if (!read_font(fd, 0, magic, 4) || memcmp(magic, "BNR1", 4))
        return render_error(fd, "banner: invalid font\n");
    for (i = 0; message[i]; i++) {
        size = glyph_record(fd, message[i] & 255, &offset);
        if (size < 0) return render_error(fd, "banner: invalid font\n");
        if (!size) return render_error(fd, "banner: character is missing from the font\n");
    }
    for (i = 0; message[i]; i++) {
        size = glyph_record(fd, message[i] & 255, &offset);
        if (size <= 0 || !draw_glyph(fd, offset, size, visible))
            return render_error(fd, "banner: cannot render the font\n");
    }
    return close(fd) < 0;
}
