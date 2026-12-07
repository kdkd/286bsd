/* FreeBSD 2.2.8 colrm column rules. The original and its notice are in
   /usr/src/freebsd-2.2.8/usr.bin/colrm/colrm.c. */
#include <stdio.h>
#include <stdlib.h>
#define TAB 8

int column(int ch, int col)
{
    switch (ch) {
    case '\b':
        if (col > 0) return col - 1;
        return 0;
    case '\n':
        return 0;
    case '\t':
        return ((col / TAB) + 1) * TAB;
    default:
        return col + 1;
    }
}

int main(int argc, char **argv)
{
    int start = 0;
    int end = 0;
    int ch = 0;
    int col = 0;
    if (argc > 3) return 1;
    if (argc > 1) {
        start = atoi(argv[1]);
        if (start <= 0) return 1;
    }
    if (argc == 3) {
        end = atoi(argv[2]);
        if (end < start) return 1;
    }
    ch = getchar();
    while (ch != EOF) {
        col = column(ch, col);
        if (!start || col < start || end && col > end) putchar(ch);
        ch = getchar();
    }
    return 0;
}
