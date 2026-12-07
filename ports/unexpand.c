/* FreeBSD 2.2.8 unexpand's default leading-blank tabification.
   Original and notice: /usr/src/freebsd-2.2.8/usr.bin/unexpand/unexpand.c. */
#include <stdio.h>

int main(void)
{
    int ch = 0;
    int leading = 1;
    int spaces = 0;
    while (1) {
        ch = getchar();
        if (leading == 1) {
            if (ch == ' ') {
                spaces = spaces + 1;
                if (spaces < 8) continue;
                ch = '\t';
            }
            if (ch == '\t') {
                putchar(ch);
                spaces = 0;
                continue;
            }
            while (spaces > 0) {
                putchar(' ');
                spaces = spaces - 1;
            }
            leading = 0;
        }
        if (ch == EOF) return 0;
        putchar(ch);
        if (ch == '\n') leading = 1;
    }
    return 0;
}
