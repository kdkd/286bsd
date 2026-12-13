#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>

enum { TABLE_BYTES = 256, BLOCK_BYTES = 256, PATH_BYTES = 64, BIAS = 14, WIDE = 30, QUOTE = 31 };
enum { ICASE = 1, COUNT = 2 };

static int fail(char *text)
{
    fprintf(stderr, "locate: %s\n", text);
    return 2;
}

static int fold(int ch, int flags)
{
    ch &= 255;
    if (flags & ICASE) return tolower(ch);
    return ch;
}

static int bracket(char *p, int ch, int *used, int flags)
{
    int n = 1, found = 0, low, high, invert;

    invert = p[n] == '!' || p[n] == '^';
    if (invert) n++;
    if (!p[n] || p[n] == ']') return -1;
    while (p[n] && p[n] != ']') {
        low = fold(p[n++], flags);
        high = low;
        if (p[n] == '-' && p[n+1] && p[n+1] != ']') {
            n++;
            high = fold(p[n++], flags);
        }
        if (ch >= low && ch <= high) found = 1;
    }
    if (p[n] != ']') return -1;
    *used = n + 1;
    return found != invert;
}

static int glob(char *path, char *pat, int flags)
{
    char *retry = 0, *suffix = 0;
    int ch, token, consumed, match;

    while (*path) {
        if (*pat == '*') {
            while (*pat == '*') pat++;
            retry = path;
            suffix = pat;
        }
        ch = fold(*path, flags);
        token = *pat;
        consumed = 1;
        match = 0;
        if (token == '[') match = bracket(pat, ch, &consumed, flags);
        if (match < 0 || token != '[') {
            if (token == '\\' && pat[1]) {
                token = pat[1];
                consumed = 2;
            }
            match = token == ch || (consumed == 1 && token == '?');
            if (!match && token) match = fold(token, flags) == ch;
        }
        if (match) {
            path++;
            pat = pat + consumed;
        } else if (retry) {
            retry++;
            path = retry;
            pat = suffix;
        } else return 0;
    }
    while (*pat == '*') pat++;
    return !*pat;
}

static int contains(char *path, char *pat)
{
    int i;
    for (;;) {
        i = 0;
        while (pat[i] && fold(path[i], ICASE) == fold(pat[i], ICASE)) i++;
        if (!pat[i]) return 1;
        if (!*path) return 0;
        path++;
    }
}

static int cursor, block_count;

static int read_byte(FILE *in, unsigned char *buf)
{
    if (cursor == block_count) {
        cursor = 0;
        block_count = fread(buf, 1, BLOCK_BYTES, in);
        if (block_count <= 0) return EOF;
    }
    return buf[cursor++];
}

/* The BSD database stores long prefix changes as a four-byte signed word. */
static int wide(FILE *in, unsigned char *buf)
{
    int a = read_byte(in, buf), b = read_byte(in, buf), c = read_byte(in, buf), d = read_byte(in, buf);
    /* Both middle bytes must be the same sign extension, 0 or 255. */
    if (d == EOF || b != c || ((b + 1) & 254)) return 128;
    if (d == b) d = a;
    else if (a != b) return 128;
    if ((d ^ b) & 128) return 128;
    return d - ((b & 1) << 8);
}

static int search(FILE *in, char *pat, int flags, int limit)
{
    unsigned char pairs[TABLE_BYTES], buf[BLOCK_BYTES];
    char path[PATH_BYTES];
    int c, prefix = 0, prev = 0, len, step, hits = 0, matched, has_glob;

    if (fread(pairs, 1, TABLE_BYTES, in) != TABLE_BYTES) return fail("short database");
    has_glob = strchr(pat, '*') != 0 || strchr(pat, '?') != 0 ||
        strchr(pat, '[') != 0 || strchr(pat, '\\') != 0;
    c = read_byte(in, buf);
    while (c != EOF) {
        step = c;
        if (c == WIDE) step = wide(in, buf);
        else if (c > 2 * BIAS) return fail("bad database prefix");
        prefix += step - BIAS;
        if (prefix < 0 || prefix > prev) return fail("bad database prefix");
        len = prefix;
        c = read_byte(in, buf);
        while (c > WIDE) {
            if (len == PATH_BYTES - 1) return fail("database pathname too long");
            if (c >= 128) {
                step = 2 * (c - 128);
                if (len == PATH_BYTES - 2 || !pairs[step] || !pairs[step+1])
                    return fail("bad database bigram");
                path[len++] = pairs[step];
                c = pairs[step+1];
            } else if (c == QUOTE) {
                c = read_byte(in, buf);
                if (c <= 0) return fail("bad database byte");
            }
            path[len++] = c;
            c = read_byte(in, buf);
        }
        if (!len) return fail("empty database pathname");
        path[len] = 0;
        prev = len;
        if (has_glob) matched = glob(path, pat, flags);
        else if (flags & ICASE) matched = contains(path, pat);
        else matched = strstr(path, pat) != 0;
        if (matched) {
            if (++hits == 0) return fail("too many matches");
            if (!(flags & COUNT) && puts(path) < 0) return 2;
            if (limit && hits == limit) break;
        }
    }
    if (ferror(in)) return 2;
    if (flags & COUNT) printf("%u\n", hits);
    return !hits;
}

static int number(char *p)
{
    int n = 0, d;
    while (*p) {
        d = *p++ - '0';
        if (d < 0 || d > 9 || n > 3276 || (n == 3276 && d > 7)) return 0;
        n = n * 10 + d;
    }
    return n;
}

int main(int argc, char **argv)
{
    char *db = getenv("LOCATE_PATH");
    FILE *in;
    int opt, flags = 0, limit = 0, status;

    while ((opt = getopt(argc, argv, "cid:l:")) != -1) {
        if (opt == 'c') flags |= COUNT;
        else if (opt == 'i') flags |= ICASE;
        else if (opt == 'd') db = optarg;
        else if (opt == 'l') {
            limit = number(optarg);
            if (limit <= 0) return fail("invalid limit");
        } else return 2;
    }
    if (optind + 1 != argc) return fail("usage: locate [-ci] [-d database] [-l limit] pattern");
    in = stdin;
    if (!db || !*db) {
        in = fopen("/usr/locate.database", "rb");
        if (!in) in = fopen("/var/db/locate.database", "rb");
    } else if (strcmp(db, "-")) in = fopen(db, "rb");
    if (!in) return fail("cannot open database");
    status = search(in, argv[optind], flags, limit);
    if (in != stdin && fclose(in) < 0) return 2;
    return status;
}
