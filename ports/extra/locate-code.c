#include <stdio.h>
#include <string.h>

enum { PATH_BYTES = 64, TABLE_BYTES = 256, BLOCK_BYTES = 512, BIAS = 14, WIDE = 30, QUOTE = 31 };

static int prefix_code(char *out, int shift)
{
    int high;
    if (shift >= 0 && shift <= 2 * BIAS) {
        out[0] = shift;
        return 1;
    }
    high = shift < 0 ? 255 : 0;
    out[0] = WIDE;
    out[1] = shift & 255;
    out[2] = high;
    out[3] = high;
    out[4] = high;
    return 5;
}

int main(int argc, char **argv)
{
    char path[PATH_BYTES+1], prev[PATH_BYTES], block[BLOCK_BYTES];
    char *excluded = 0;
    int length, prefix, old = 0, i, c, used = TABLE_BYTES, excluded_bytes = 0;

    if (argc == 3 && !strcmp(argv[1], "-x") && argv[2][0] == '/') {
        excluded = argv[2];
        excluded_bytes = strlen(excluded);
    } else if (argc != 1) {
        fputs("usage: locate.code [-x /directory]\n", stderr);
        return 2;
    }

    memset(block, 0, TABLE_BYTES);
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
        if (excluded && length >= excluded_bytes && !strncmp(path, excluded, excluded_bytes)
            && (!path[excluded_bytes] || path[excluded_bytes] == '/')) continue;
        prefix = 0;
        while (path[prefix] && path[prefix] == prev[prefix]) prefix++;
        if (prefix == length && !prev[prefix]) continue;
        if (used + 5 + 2 * (length - prefix) > BLOCK_BYTES) {
            if ((int)fwrite(block, 1, used, stdout) != used) return 1;
            used = 0;
        }
        used += prefix_code(block + used, prefix - old + BIAS);
        for (i = prefix; i < length; i++) {
            c = path[i] & 255;
            if (c < 32 || c >= 128) block[used++] = QUOTE;
            block[used++] = c;
        }
        strcpy(prev, path);
        old = prefix;
    }
    if (ferror(stdin)) return 1;
    return (int)fwrite(block, 1, used, stdout) != used;
}
