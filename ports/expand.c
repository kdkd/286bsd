/* FreeBSD 2.2.8 expand's default and single-tabstop column rules.
   The original and notice are in /usr/src/freebsd-2.2.8/usr.bin/expand/expand.c. */
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    int width = 8;
    int ch = 0;
    int col = 0;
    int gap = 0;
    if (argc > 2) return 1;
    if (argc == 2) width = atoi(argv[1]);
    if (width <= 0) return 1;
    ch = getchar();
    while (ch != EOF) {
        if (ch == '\t') {
            gap = width - (col % width);
            while (gap > 0) {
                putchar(' ');
                col = col + 1;
                gap = gap - 1;
            }
        } else {
            putchar(ch);
            if (ch == '\n') col = 0;
            else if (ch == '\b') {
                if (col > 0) col = col - 1;
            } else col = col + 1;
        }
        ch = getchar();
    }
    return 0;
}
