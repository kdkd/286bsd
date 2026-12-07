/* The numbered text path from FreeBSD 2.2.8 cat.
   Original and notice: /usr/src/freebsd-2.2.8/bin/cat/cat.c. */
#include <stdio.h>
#include <string.h>

int digits(int n)
{
    if (n >= 10) digits(n / 10);
    putchar('0' + n % 10);
    return 0;
}

int prefix(int n)
{
    int width = 1;
    int rest = n;
    while (rest >= 10) {
        rest = rest / 10;
        width = width + 1;
    }
    while (width < 6) {
        putchar(' ');
        width = width + 1;
    }
    digits(n);
    putchar('\t');
    return 0;
}

int main(int argc, char **argv)
{
    int line = 1;
    int start = 1;
    int nonblk = 0;
    int ch = 0;
    if (argc > 2) return 1;
    if (argc == 2) {
        if (strcmp(argv[1], "-b") == 0) nonblk = 1;
        else if (strcmp(argv[1], "-n") != 0) return 1;
    }
    for (;;) {
        ch = getchar();
        if (ch == EOF) return 0;
        if (start && !nonblk || start && ch != '\n') {
            if (line < 0) return 1;
            prefix(line);
            line = line + 1;
        }
        start = 0;
        if (ch == '\n') start = 1;
        putchar(ch);
    }
}
