/* Reverse lines as in FreeBSD 2.2.8 rev, with an 80-byte local buffer.
   See /usr/src/freebsd-2.2.8/usr.bin/rev/rev.c for the original notice. */
#include <stdio.h>

int main(void)
{
    char line[80];
    int ch = getchar();
    int n = 0;
    while (ch != EOF) {
        if (ch == '\n') {
            while (n > 0) {
                n = n - 1;
                putchar(line[n]);
            }
            putchar(ch);
        } else {
            if (n == 80) return 1;
            line[n] = ch;
            n = n + 1;
        }
        ch = getchar();
    }
    if (n > 0) {
        while (n > 0) {
            n = n - 1;
            putchar(line[n]);
        }
        putchar('\n');
    }
    return 0;
}
