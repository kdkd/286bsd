/* Format scanning from FreeBSD 2.2.8 usr.bin/printf/printf.c.
   Original and notice: /usr/src/freebsd-2.2.8/usr.bin/printf/printf.c. */
#include <stdio.h>
#include <stdlib.h>

int number(int n)
{
    int q = n / 10;
    int d = n % 10;
    if (q) number(q);
    if (d < 0) d = -d;
    putchar('0' + d);
    return 0;
}

int main(int argc, char **argv)
{
    int i = 0, arg = 2, c, n;
    if (argc < 2) return 1;
    for (;;) {
        c = argv[1][i];
        i = i + 1;
        if (!c) return 0;
        if (c == '%') {
            c = argv[1][i];
            i = i + 1;
            if (c != '%') {
                if (c == 's') fputs(argv[arg], stdout);
                else if (c == 'd') {
                    n = atoi(argv[arg]);
                    if (n < 0) putchar('-');
                    number(n);
                } else return 1;
                arg = arg + 1;
                continue;
            }
        } else if (c == '\\') {
            c = argv[1][i];
            i = i + 1;
            if (c == 'n') c = '\n';
            else if (c == 't') c = '\t';
        }
        if (c) putchar(c);
    }
}
