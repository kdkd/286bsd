#include <stdio.h>
#include <string.h>

enum { PATH_BYTES = 64, TABLE_BYTES = 256, BIAS = 14, WIDE = 30, QUOTE = 31 };

static int prefix_code(int shift)
{
    int high;
    if (shift >= 0 && shift <= 2 * BIAS) return putchar(shift);
    high = shift < 0 ? 255 : 0;
    if (putchar(WIDE) == EOF || putchar(shift & 255) == EOF ||
        putchar(high) == EOF || putchar(high) == EOF) return EOF;
    return putchar(high);
}

int main(void)
{
    char path[PATH_BYTES+1], prev[PATH_BYTES], empty[TABLE_BYTES];
    int length, prefix, old = 0, i, c;

    memset(empty, 0, sizeof(empty));
    if (fwrite(empty, 1, sizeof(empty), stdout) != sizeof(empty)) return 1;
    prev[0] = 0;
    while (fgets(path, sizeof(path), stdin)) {
        length = strlen(path);
        if (length && path[length-1] == '\n') path[--length] = 0;
        if (length && path[length-1] == '\r') path[--length] = 0;
        if (!length) continue;
        if (length >= PATH_BYTES || path[0] != '/') {
            fputs("locate.code: expected an absolute pathname of at most 63 bytes\n", stderr);
            return 2;
        }
        prefix = 0;
        while (path[prefix] && path[prefix] == prev[prefix]) prefix++;
        if (prefix == length && !prev[prefix]) continue;
        if (prefix_code(prefix - old + BIAS) == EOF) return 1;
        for (i = prefix; i < length; i++) {
            c = path[i] & 255;
            if ((c < 32 || c >= 128) && putchar(QUOTE) == EOF) return 1;
            if (putchar(c) == EOF) return 1;
        }
        strcpy(prev, path);
        old = prefix;
    }
    return ferror(stdin) != 0;
}
