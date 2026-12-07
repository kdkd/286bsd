/*
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <phk@login.dknet.dk> wrote this file.  As long as you retain this notice you
 * can do whatever you want with this stuff. If we meet some day, and you think
 * this stuff is worth it, you can buy me a beer in return.   Poul-Henning Kamp
 *
 * Adapted for 286BSD from FreeBSD 2.2.8 usr.bin/file2c/file2c.c.
 */

#include <stdio.h>

int main(int argc, char **argv)
{
    int byte = 0;
    int col = 0;
    int comma = 0;
    if (argc > 1) puts(argv[1]);
    for (;;) {
        byte = getchar();
        if (byte == EOF) break;
        if (comma) {
            putchar(',');
            col = col + 1;
        }
        if (col > 70) {
            putchar('\n');
            col = 0;
        }
        if (byte > 99) {
            putchar('0' + byte / 100);
            col = col + 1;
        }
        if (byte > 9) {
            putchar('0' + byte / 10 % 10);
            col = col + 1;
        }
        putchar('0' + byte % 10);
        col = col + 1;
        comma = 1;
    }
    putchar('\n');
    if (argc > 2) puts(argv[2]);
    return 0;
}
