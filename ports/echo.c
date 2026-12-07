/* Option handling and argument output from FreeBSD 2.2.8 echo.
   Original and notice: /usr/src/freebsd-2.2.8/bin/echo/echo.c. */
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    int i = 1;
    int j = 0;
    int n = 0;
    int ch = 0;
    if (argv[1][0] == '-' && argv[1][1] == 'n' && argv[1][2] == 0) i = 2;
    n = i;
    while (i < argc) {
        j = 0;
        for (;;) {
            ch = argv[i][j];
            if (ch == 0) break;
            if (ch == 92 && i == argc - 1 && argv[i][j + 1] == 'c' && argv[i][j + 2] == 0) {
                n = 0;
                break;
            }
            putchar(ch);
            j = j + 1;
        }
        i = i + 1;
        if (i < argc) putchar(' ');
    }
    if (n == 1) putchar('\n');
    return 0;
}
