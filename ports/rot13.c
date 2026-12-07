/* Fixed-rotation filter from FreeBSD 2.2.8 caesar.
   Original and notice: /usr/src/freebsd-2.2.8/games/caesar/caesar.c. */
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    int ch = 0;
    int rot = 13;
    if (argc > 2) return 1;
    if (argc == 2) rot = atoi(argv[1]);
    if (rot < 0) return 1;
    rot = rot % 26;
    while (1) {
        ch = getchar();
        if (ch == EOF) return 0;
        if (ch >= 'A') {
            if (ch <= 'Z') ch = 'A' + (ch - 'A' + rot) % 26;
            else if (ch >= 'a') {
                if (ch <= 'z') ch = 'a' + (ch - 'a' + rot) % 26;
            }
        }
        putchar(ch);
    }
    return 0;
}
