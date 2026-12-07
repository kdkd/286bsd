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

static int ansi_terminal(char *term)
{
    return named(term, "ansi", "cons25") || named(term, "vt100", "vt102") ||
        named(term, "vt220", "linux") || !strcmp(term, "xterm") ||
        !strncmp(term, "xterm-", 6);
}

static int usage(void)
{
    char *message = "usage: tput [-T TYPE] CAP [ROW COL]\r\n";
    write(2, message, strlen(message));
    return 2;
}

int main(int argc, char **argv)
{
    int size[4];
    int i = 1, rows, cols, fd, result;
    char *term = getenv("TERM");
    char *cap, *sequence;

    if (argc > 2 && !strcmp(argv[1], "-T")) {
        term = argv[2];
        i = 3;
    }
    if (i >= argc) return usage();
    cap = argv[i++];
    if (named(cap, "cm", "cup")) {
        if (argc - i != 2) return usage();
        rows = coordinate(argv[i]);
        cols = coordinate(argv[i + 1]);
        if (rows < 0 || cols < 0) return usage();
        if (!term || !ansi_terminal(term)) return 1;
        printf("\033[%d;%dH", rows + 1, cols + 1);
        return 0;
    }
    if (i != argc) return usage();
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
    if (!term || !ansi_terminal(term)) return 1;
    if (named(cap, "cl", "clear")) sequence = "\033[H\033[2J";
    else if (named(cap, "ce", "el")) sequence = "\033[K";
    else if (named(cap, "cd", "ed")) sequence = "\033[J";
    else if (named(cap, "md", "bold")) sequence = "\033[1m";
    else if (named(cap, "mr", "rev")) sequence = "\033[7m";
    else if (named(cap, "me", "sgr0")) sequence = "\033[0m";
    else if (named(cap, "bl", "bel")) sequence = "\007";
    else return 1;
    return write(1, sequence, strlen(sequence)) != strlen(sequence);
}
