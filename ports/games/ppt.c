#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define ROW_BYTES 11

static const char edge[] = "___________";

static int write_row(char *row, int terminal)
{
    int length = ROW_BYTES;

    if (terminal) row[length++] = '\r';
    row[length++] = '\n';
    return (int)fwrite(row, 1, length, stdout) != length;
}

static int punch(int ch, int terminal)
{
    char row[ROW_BYTES + 2];
    int column, mask = 128;

    row[0] = '|';
    row[10] = '|';
    for (column = 1; column < 10; column++) {
        if (column == 6) row[column] = '.';
        else {
            row[column] = ch & mask ? 'o' : ' ';
            mask = mask >> 1;
        }
    }
    return write_row(row, terminal);
}

static int print_edge(int terminal)
{
    char row[ROW_BYTES + 2];

    memcpy(row, edge, ROW_BYTES);
    return write_row(row, terminal);
}

static int read_row(char *row)
{
    int ch, length = 0;

    while ((ch = getchar()) >= 0 && ch != '\n') {
        if (length < ROW_BYTES) row[length++] = ch;
    }
    if (ch < 0 && !length) return -1;
    return length;
}

static int unpunch(const char *row)
{
    int ch = 0, column;

    if (row[0] != '|' || row[10] != '|' || row[6] != '.') return -1;
    for (column = 1; column < 10; column++) {
        if (column == 6) continue;
        if (row[column] != 'o' && row[column] != ' ') return -1;
        ch = (ch << 1) | (row[column] == 'o');
    }
    return ch;
}

static int print_byte(int ch, int binary)
{
    unsigned char byte = ch;

    if (binary) return write(1, &byte, 1) != 1;
    if (ch == '\n' || ch == '\t' || (ch >= ' ' && ch <= '~'))
        return putchar(ch) < 0;
    return putchar('\\') < 0 || putchar('0' + (ch >> 6)) < 0 ||
        putchar('0' + ((ch >> 3) & 7)) < 0 || putchar('0' + (ch & 7)) < 0;
}

static int decode(int binary)
{
    char row[ROW_BYTES];
    int length, ch, started = 0, last = -1;

    while ((length = read_row(row)) >= 0) {
        if (length == ROW_BYTES && !memcmp(row, edge, ROW_BYTES)) continue;
        ch = -1;
        if (length == ROW_BYTES) ch = unpunch(row);
        if (ch < 0) {
            if (!started) continue;
            ch = 'x';
        }
        started = 1;
        if (print_byte(ch, binary)) return 1;
        last = ch;
    }
    if (ferror(stdin)) return 1;
    if (!binary && last != '\n') return print_byte('\n', 0);
    return 0;
}

int main(int argc, char **argv)
{
    char *text;
    int ch, i, reading = 0, binary = 0;
    int terminal = isatty(1) > 0;

    opterr = 0;
    while ((ch = getopt(argc, argv, "bd")) >= 0) {
        if (ch == 'd') reading = 1;
        else if (ch == 'b') binary = 1;
        else break;
    }
    if (ch >= 0 || (reading && optind != argc) || (!reading && binary)) {
        fputs("usage: ppt [string ...] or ppt -d [-b]\n", stderr);
        return 1;
    }
    if (reading) return decode(binary);
    if (print_edge(terminal)) return 1;
    if (optind == argc) {
        while ((ch = getchar()) >= 0)
            if (punch(ch, terminal)) return 1;
    }
    for (i = optind; i < argc; i++) {
        if (i > optind && punch(' ', terminal)) return 1;
        for (text = argv[i]; *text; text++)
            if (punch(*text & 255, terminal)) return 1;
    }
    return ferror(stdin) || print_edge(terminal);
}
