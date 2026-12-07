/* FreeBSD 2.2.8 fold.c display-column logic, adapted for the small compiler.
   See /usr/src/freebsd-2.2.8/usr.bin/fold/fold.c for the original and notice. */
#include <stdio.h>
#include <stdlib.h>

int advance(int ch, int col)
{
    if (ch == '\b') {
        if (col > 0) return col - 1;
        return 0;
    }
    if (ch == '\n') return 0;
    if (ch == '\r') return 0;
    if (ch == '\t') return ((col / 8) + 1) * 8;
    return col + 1;
}

int main(int argc, char **argv)
{
    int width = 80;
    int col = 0;
    int ch = getchar();
    if (argc > 1) width = atoi(argv[1]);
    if (width <= 0) return 1;
    while (ch != EOF) {
        if (advance(ch, col) > width) {
            putchar('\n');
            col = 0;
        }
        putchar(ch);
        col = advance(ch, col);
        ch = getchar();
    }
    return 0;
}
