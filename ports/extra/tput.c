#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int named(char *name, char *cap, char *alias)
{
    return !strcmp(name, cap) || !strcmp(name, alias);
}

static int coordinate(char *text)
{
    int value = 0, i = 0, digit;

    if (!text[0]) return -1;
    while (text[i]) {
        digit = text[i++] - '0';
        if (digit < 0 || digit > 9 || value > 99) return -1;
        value = value * 10 + digit;
    }
    return value;
}

static int family(char *term, char *base)
{
    int length = strlen(base);
    return !strncmp(term, base, length) && (!term[length] || term[length] == '-');
}

static int color_count(char *term)
{
    int suffix;

    if (!term) return -1;
    if (named(term, "ansi", "cons25") || !strcmp(term, "linux")) return 8;
    if (!family(term, "xterm") && !family(term, "rxvt") &&
        !family(term, "screen") && !family(term, "tmux")) return -1;
    suffix = strlen(term) - 9;
    if (suffix >= 0 && !strcmp(&term[suffix], "-256color")) return 256;
    return 8;
}

static int usage(void)
{
    char *message = "usage: tput [-T TYPE] CAP [ROW COL | COLOR]\r\n";
    write(2, message, strlen(message));
    return 2;
}

int main(int argc, char **argv)
{
    int size[4];
    int i = 1, rows, cols, fd, result, vt100, dec, colors;
    char *term = getenv("TERM");
    char *cap, *sequence;

    if (argc > 2 && !strcmp(argv[1], "-T")) {
        term = argv[2];
        i = 3;
    }
    if (i >= argc) return usage();
    vt100 = term && named(term, "vt100", "vt102");
    dec = vt100 || (term && !strcmp(term, "vt220"));
    colors = dec ? 0 : color_count(term);
    cap = argv[i++];
    if (named(cap, "cm", "cup")) {
        if (argc - i != 2) return usage();
        rows = coordinate(argv[i]);
        cols = coordinate(argv[i + 1]);
        if (rows < 0 || cols < 0) return usage();
        if (colors < 0) return 1;
        printf("\033[%d;%dH", rows + 1, cols + 1);
        return 0;
    }
    rows = named(cap, "AF", "setaf");
    if (rows || named(cap, "AB", "setab")) {
        if (argc - i != 1) return usage();
        result = coordinate(argv[i]);
        if (result < 0 || result > 255) return usage();
        if (colors <= 0) return 1;
        if (result >= colors) return usage();
        cols = rows ? 30 : 40;
        if (result < 8) return printf("\033[%dm", cols + result) < 0;
        return printf("\033[%d;5;%dm", cols + 8, result) < 0;
    }
    if (i != argc) return usage();
    if (named(cap, "Co", "colors")) {
        result = printf("%d\n", colors > 0 ? colors : -1);
        return colors <= 0 || result < 0;
    }
    rows = named(cap, "li", "lines");
    cols = named(cap, "co", "cols");
    if (rows || cols) {
        if (ioctl(1, TIOCGWINSZ, size)) {
            fd = open("/dev/tty", O_RDONLY);
            if (fd < 0) return 1;
            result = ioctl(fd, TIOCGWINSZ, size);
            close(fd);
            if (result) return 1;
        }
        printf("%u\n", size[cols]);
        return 0;
    }
    if (colors < 0) return 1;
    if (named(cap, "cl", "clear")) sequence = "\033[H\033[2J";
    else if (named(cap, "ho", "home")) sequence = "\033[H";
    else if (named(cap, "up", "cuu1")) sequence = "\033[A";
    else if (named(cap, "do", "cud1")) sequence = "\033[B";
    else if (named(cap, "nd", "cuf1")) sequence = "\033[C";
    else if (named(cap, "le", "cub1")) sequence = "\033[D";
    else if (!strcmp(cap, "sc")) sequence = dec ? "\0337" : "\033[s";
    else if (!strcmp(cap, "rc")) sequence = dec ? "\0338" : "\033[u";
    else if (named(cap, "ce", "el")) sequence = "\033[K";
    else if (named(cap, "cd", "ed")) sequence = "\033[J";
    else if (named(cap, "md", "bold")) sequence = "\033[1m";
    else if (named(cap, "mr", "rev") || named(cap, "so", "smso")) sequence = "\033[7m";
    else if (named(cap, "se", "rmso")) sequence = vt100 ? "\033[0m" : "\033[27m";
    else if (named(cap, "me", "sgr0")) sequence = "\033[0m";
    else if (colors > 0 && named(cap, "op", "orig_pair")) sequence = "\033[39;49m";
    else if (named(cap, "bl", "bel")) sequence = "\007";
    else return 1;
    return write(1, sequence, strlen(sequence)) != strlen(sequence);
}
