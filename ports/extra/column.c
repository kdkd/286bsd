#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define LOCAL_BYTES 512
#define LOCAL_ROWS 64
#define MAX_BYTES 16384
#define MAX_FIELDS 128

static int capacity = LOCAL_BYTES;
static int row_capacity = LOCAL_ROWS;
static int used;
static int count;
static int widest;

static int emit(char *s, int size)
{
    int n;
    while (size) {
        n = write(1, s, size);
        if (n < 1) return 1;
        size -= n;
        s += n;
    }
    return 0;
}

static int pad(int size)
{
    int n;
    while (size) {
        n = size > 16 ? 16 : size;
        if (emit("                ", n)) return 1;
        size -= n;
    }
    return 0;
}

static int finish_line(char *text, int *rows, int start)
{
    int length, at;

    if (used > start && text[used-1] == '\r') used--;
    for (at = start; at < used; at++)
        if (!isspace((unsigned char)text[at])) break;
    if (at == used) {
        used = start;
        return 0;
    }
    length = used-start;
    if (count == row_capacity || used == capacity) return 1;
    text[used++] = 0;
    rows[count++] = start;
    if (length > widest) widest = length;
    return 0;
}

static int collect(int fd, char *text, int *rows)
{
    unsigned char block[128];
    int n, i, start = used, byte;

    while ((n = read(fd, block, sizeof(block))) > 0) {
        for (i = 0; i < n; i++) {
            byte = block[i];
            if (byte == '\n') {
                if (finish_line(text, rows, start)) return 1;
                start = used;
            } else {
                if (!byte || used == capacity) return 1;
                text[used++] = byte;
            }
        }
    }
    if (n < 0) {
        used = start;
        return 2;
    }
    return finish_line(text, rows, start);
}

static int table(char *text, int *rows, char *sep)
{
    int widths[MAX_FIELDS];
    int pass, row, field, len;
    char *p, *end;

    memset(widths, 0, sizeof(widths));
    for (pass = 0; pass < 2; pass++) {
        for (row = 0; row < count; row++) {
            p = text+rows[row];
            while (*p && strchr(sep, *p)) p++;
            for (field = 0; *p; field++) {
                if (field == MAX_FIELDS) return 1;
                end = p;
                while (*end && !strchr(sep, *end)) end++;
                len = end-p;
                while (*end && strchr(sep, *end)) end++;
                if (!pass) {
                    if (len > widths[field]) widths[field] = len;
                } else {
                    if (emit(p, len)) return 1;
                    if (*end && pad(widths[field]-len+2)) return 1;
                }
                p = end;
            }
            if (pass && field && emit("\n", 1)) return 1;
        }
    }
    return 0;
}

static int grid(char *text, int *rows, int width, int across)
{
    char *entry;
    int stride, columns, height, row, col, index, length, tab;

    stride = (widest+8) & ~7;
    columns = width/stride;
    if (!columns) columns = 1;
    height = (count+columns-1)/columns;
    for (row = 0; row < height; row++) {
        for (col = 0; col < columns; col++) {
            index = across ? row*columns+col : row+height*col;
            if (index >= count) break;
            entry = text+rows[index];
            length = strlen(entry);
            if (emit(entry, length)) return 1;
            index += across ? 1 : height;
            if (col+1 < columns && index < count) {
                for (tab = (length+8) & ~7; tab <= stride; tab += 8)
                    if (emit("\t", 1)) return 1;
            }
        }
        if (emit("\n", 1)) return 1;
    }
    return 0;
}

static int width_value(char *value)
{
    int number = 0, digit;
    while (*value) {
        digit = *value++-'0';
        if (digit < 0 || digit > 9 || number > 204) return 0;
        number = number*10+digit;
    }
    return number <= 2048 ? number : 0;
}

int main(int argc, char **argv)
{
    char local[LOCAL_BYTES];
    int local_rows[LOCAL_ROWS];
    int win[4];
    char *sep = " \t";
    int width = 80, across = 0, tabular = 0, status = 0;
    int opt, fd, error;
    char *value, *text = local;
    int *rows = local_rows, budget;

    if (!ioctl(1, TIOCGWINSZ, win) && win[1] > 0) width = win[1];
    else {
        value = getenv("COLUMNS");
        if (value && width_value(value)) width = width_value(value);
    }
    while ((opt = getopt(argc, argv, "c:s:tx")) != -1) {
        if (opt == 'c') {
            width = width_value(optarg);
            if (!width) break;
        } else if (opt == 's') sep = optarg;
        else if (opt == 't') tabular = 1;
        else if (opt == 'x') across = 1;
        else break;
    }
    if (opt != -1) {
        fputs("usage: column [-tx] [-c columns] [-s sep] [file ...]\n", stderr);
        return 2;
    }
    /* Start with conventional memory and use a larger arena when available. */
    for (budget = MAX_BYTES; budget > LOCAL_BYTES; budget /= 2) {
        value = malloc(budget + budget/8*sizeof(int));
        if (value) {
            capacity = budget;
            row_capacity = budget/8;
            text = value;
            rows = (int *)(text+budget);
            break;
        }
    }
    do {
        fd = 0;
        if (optind < argc && strcmp(argv[optind], "-"))
            fd = open(argv[optind], O_RDONLY);
        if (fd < 0) error = 2;
        else error = collect(fd, text, rows);
        if (fd > 0 && close(fd) && !error) error = 2;
        if (error == 1) {
            fputs("column: input exceeds available storage or contains NUL\n", stderr);
            return 1;
        }
        if (error == 2) {
            fputs("column: cannot read input\n", stderr);
            status = 1;
        }
        optind++;
    } while (optind < argc);
    if (count && (tabular ? table(text, rows, sep) : grid(text, rows, width, across))) {
        fputs("column: too many fields or output error\n", stderr);
        return 1;
    }
    return status;
}
