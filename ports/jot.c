/* Default and ascending integer sequences from FreeBSD 2.2.8 jot.
   Original and notice: /usr/src/freebsd-2.2.8/usr.bin/jot/jot.c. */
#include <stdio.h>
#include <stdlib.h>

int digits(int n)
{
    if (n <= -10) digits(n / 10);
    putchar('0' - n % 10);
    return 0;
}

int main(int argc, char **argv)
{
    int count = 100;
    int value = 1;
    if (argc > 3) return 1;
    if (argc > 1) count = atoi(argv[1]);
    if (argc > 2) value = atoi(argv[2]);
    if (count <= 0) return 1;
    if (value > 16000) return 1;
    if (value < -16000) return 1;
    if (count > 16001 - value) return 1;
    while (count > 0) {
        if (value < 0) {
            putchar('-');
            digits(value);
        } else digits(-value);
        putchar('\n');
        count = count - 1;
        value = value + 1;
    }
    return 0;
}
