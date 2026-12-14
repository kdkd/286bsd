#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define COLUMNS 512
#define LOW_COLUMNS 132
#define UNDERLINE 1
#define BOLD 2

static int indicate, ansi;

static int output(char *text, int count)
{
    return count && (int)fwrite(text, 1, count, stdout) != count;
}

static int set_style(int mode)
{
    char *code = "\033[0m";

    if (mode == UNDERLINE) code = "\033[0;4m";
    else if (mode == BOLD) code = "\033[0;1m";
    else if (mode) code = "\033[0;1;4m";
    return fputs(code, stdout) < 0;
}

static int render(char *line, char *style, int width)
{
    char *markers = " _!X";
    int i, start, active = 0, marked = 0;

    for (i = 0; i < width; i++) if (!line[i]) line[i] = ' ';
    start = 0;
    if (ansi) {
        for (i = 0; i < width; i++) {
            if (style[i] == active) continue;
            if (output(line + start, i - start)) return 1;
            active = style[i];
            if (set_style(active)) return 1;
            start = i;
        }
    }
    if (output(line + start, width - start)) return 1;
    if (active && set_style(0)) return 1;
    if (putchar('\n') < 0) return 1;
    if (indicate) {
        for (i = 0; i < width; i++) {
            if (style[i]) marked = i + 1;
            line[i] = markers[(int)style[i]];
        }
        if (marked && (output(line, marked) || putchar('\n') < 0)) return 1;
    }
    memset(line, 0, width);
    memset(style, 0, width);
    return 0;
}

static int read_file(int fd, char *line, int columns)
{
    char input[128];
    char *style = line + columns;
    int count, i, ch, column = 0, width = 0;

    memset(line, 0, 2 * columns);
    while ((count = read(fd, input, sizeof(input))) > 0) {
        for (i = 0; i < count; i++) {
            ch = input[i] & 255;
            if (ch == 27) return 3;
            if (ch == '\n' || ch == '\f') {
                if (render(line, style, width) || (ch == '\f' && putchar(ch) < 0)) return 1;
                column = width = 0;
            } else if (ch == '\r') column = 0;
            else if (ch == '\b') {
                if (column) column--;
            } else if (ch == '\t') column = (column + 8) & ~7;
            else if (ch >= ' ' && ch != 127) {
                if (column == columns) return 2;
                if (ch != ' ') {
                    if (!line[column]) line[column] = ch;
                    else if (ch == '_') style[column] = style[column] | UNDERLINE;
                    else if (line[column] == '_') {
                        line[column] = ch;
                        style[column] = style[column] | UNDERLINE;
                    } else if (line[column] == ch) style[column] = style[column] | BOLD;
                }
                column++;
            }
            if (column > columns) return 2;
            if (column > width) width = column;
        }
    }
    if (count < 0) return 1;
    return width && render(line, style, width);
}

static int ansi_terminal(char *term)
{
    return term && (!strncmp(term, "xterm", 5) || !strcmp(term, "ansi") ||
        !strcmp(term, "cons25") || !strcmp(term, "vt100") ||
        !strcmp(term, "vt102") || !strcmp(term, "vt220") || !strcmp(term, "linux"));
}

static int process(char *name, char *line, int columns)
{
    int fd = 0, result;

    if (strcmp(name, "-")) fd = open(name, O_RDONLY);
    if (fd < 0) result = 1;
    else {
        result = read_file(fd, line, columns);
        if (fd) close(fd);
    }
    if (result == 2) fprintf(stderr, "ul: %s: line exceeds %d columns\n", name, columns);
    else if (result == 3) fprintf(stderr, "ul: %s: unsupported escape sequence\n", name);
    else if (result) fprintf(stderr, "ul: %s: I/O error\n", name);
    return result != 0;
}

int main(int argc, char **argv)
{
    int option, status = 0, columns = COLUMNS;
    char *term = 0;
    char *line;
    char fallback[2 * LOW_COLUMNS];

    while ((option = getopt(argc, argv, "it:")) != -1) {
        if (option == 'i') indicate = 1;
        else if (option == 't') term = optarg;
        else {
            fputs("usage: ul [-i] [-t terminal] [file ...]\n", stderr);
            return 2;
        }
    }
    if (!term && isatty(1)) term = getenv("TERM");
    ansi = !indicate && ansi_terminal(term);
    line = malloc(2 * COLUMNS);
    if (!line) {
        line = fallback;
        columns = LOW_COLUMNS;
    }
    if (optind == argc) status = process("-", line, columns);
    for (; !status && optind < argc; optind++) status = process(argv[optind], line, columns);
    if (columns == COLUMNS) free(line);
#ifndef __286BSD__
    if (fflush(stdout)) return 1;
#endif
    return status;
}
