/*-
 * Copyright (c) 1980, 1993 The Regents of the University of California.
 * All rights reserved.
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
 *    This product includes software developed by the University of
 *    California, Berkeley and its contributors.
 * 4. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define COLUMNS 132
#define STRIDE (COLUMNS + 1)
#define MIN_ROWS 5
#define MAX_ROWS 64
#define OUTPUT_BYTES 128
#define SHOW_HALF_LINES 1
#define HIDE_UNDERLINES 2
#define TERMINAL_OUTPUT 4

static int rows, half_line, column, extent, skip_blank, flags;
static char output[OUTPUT_BYTES];
static int output_used;

static int flush_output(void)
{
    int offset = 0, count;

    while (offset < output_used) {
        count = write(1, output + offset, output_used - offset);
        if (count <= 0) break;
        offset += count;
    }
    count = offset < output_used;
    output_used = 0;
    return count;
}

static int put_span(char *text, int bytes)
{
    int count;

    while (bytes) {
        count = OUTPUT_BYTES - output_used;
        if (count > bytes) count = bytes;
        memcpy(output + output_used, text, count);
        text += count;
        bytes -= count;
        output_used += count;
        if (output_used == OUTPUT_BYTES && flush_output()) return 1;
    }
    return 0;
}

static void join_bars(char *from, char *to)
{
    int i, bars = 0;

    for (i = 0; from[i]; i++) {
        if (from[i] == ' ') continue;
        if (from[i] != '|' || (to[i] && to[i] != ' ' && to[i] != '|')) return;
        bars = 1;
    }
    if (!bars) return;
    for (i = 0; from[i]; i++) {
        if (from[i] == '|' || !to[i]) to[i] = from[i];
    }
    memset(from, 0, STRIDE);
}

static int emit_rows(char *page, int count)
{
    char *row;
    int i, tail;

    for (i = 1; i < count; i++) {
        row = page + i * STRIDE;
        join_bars(row, row - STRIDE);
        if (i + 1 < count) join_bars(row, row + STRIDE);
    }
    for (i = 0; i < count; i++) {
        row = page + i * STRIDE;
        if (!*row && !(flags & SHOW_HALF_LINES) && !skip_blank) {
            skip_blank = 1;
            continue;
        }
        skip_blank = 0;
        if (put_span(row, strlen(row))) return 1;
        if ((flags & TERMINAL_OUTPUT) && put_span("\r", 1)) return 1;
        if (put_span("\n", 1)) return 1;
    }
    tail = (rows - count) * STRIDE;
    memmove(page, page + count * STRIDE, tail);
    memset(page + tail, 0, count * STRIDE);
    half_line -= count;
    extent -= count;
    return 0;
}

static int advance(char *page, int lines)
{
    if (half_line + lines >= rows - 1) {
        if (emit_rows(page, (rows / 2) & ~1)) return 1;
    }
    half_line += lines;
    if (half_line < 0) half_line = 0;
    if (half_line > extent) extent = half_line;
    return 0;
}

static void draw(char *page, int ch)
{
    char *row;
    int at, i, line;

    at = column;
    if (at < 32767) column++;
    if (at >= COLUMNS) return;
    line = half_line;
    if (ch == '_') {
        if (flags & HIDE_UNDERLINES) return;
        line++;
        ch = '-';
    }
    if (line >= extent) extent = line + 1;
    row = page + line * STRIDE;
    if (row[at] == 0) {
        for (i = at - 1; i >= 0 && !row[i]; i--) row[i] = ' ';
    }
    if ((ch == '|' && row[at] == '-') || (ch == '-' && row[at] == '|'))
        row[at] = '+';
    else if (!row[at] || row[at] == ' ')
        row[at] = ch;
}

static int preview_file(char *page, int fd)
{
    unsigned char input[96];
    int count, i, ch, step, escaped = 0;

    memset(page, 0, rows * STRIDE);
    half_line = 1;
    column = extent = skip_blank = 0;
    while ((count = read(fd, input, sizeof(input))) > 0) {
        for (i = 0; i < count; i++) {
            ch = input[i];
            if (escaped) {
                escaped = 0;
                step = 0;
                if (ch == '7') step = -2;
                else if (ch == '8') step = -1;
                else if (ch == '9') step = 1;
                if (step && advance(page, step)) return 1;
            } else if (ch == 27) escaped = 1;
            else if (ch == '\n') {
                if (advance(page, 2)) return 1;
                column = 0;
            } else if (ch == '\r') column = 0;
            else if (ch == '\t') {
                if (column < 32760) column = (column | 7) + 1;
            } else if (ch == '\b') {
                if (column) column--;
            } else if (ch >= ' ' && ch != 127) draw(page, ch);
        }
    }
    if (count < 0) return 1;
    return emit_rows(page, extent);
}

int main(int argc, char **argv)
{
    char fallback[MIN_ROWS * STRIDE];
    char *buffer, *page, *name, *message;
    int arg = 1, fd, status = 0;

    while (arg < argc && argv[arg][0] == '-') {
        name = argv[arg++];
        if (!strcmp(name, "--")) break;
        if (!strcmp(name, "-")) flags |= HIDE_UNDERLINES;
        else if (!strcmp(name, "-2")) flags |= SHOW_HALF_LINES;
        else {
            message = "usage: colcrt [-] [-2] [file ...]\r\n";
            write(2, message, strlen(message));
            return 1;
        }
    }
    buffer = malloc(MAX_ROWS * STRIDE);
    page = buffer ? buffer : fallback;
    rows = buffer ? MAX_ROWS : MIN_ROWS;
    if (isatty(1)) flags |= TERMINAL_OUTPUT;
    if (arg == argc) status = preview_file(page, 0);
    while (arg < argc) {
        fd = open(argv[arg++], O_RDONLY, 0);
        if (fd < 0) status = 1;
        else {
            if (preview_file(page, fd)) status = 1;
            if (close(fd)) status = 1;
        }
        if (status) break;
    }
    if (buffer) free(buffer);
    if (flush_output()) status = 1;
    if (status) {
        message = "colcrt: input or output error\r\n";
        write(2, message, strlen(message));
    }
    return status;
}
