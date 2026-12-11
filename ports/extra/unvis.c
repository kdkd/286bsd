#include <stdio.h>
#include <unistd.h>

enum { BACKSLASH = 92 };

static const char escapes[] = "abtnvfrsE";
static const char escaped[] = "\007\b\t\n\013\014\r \033";
static char output[128];
static int pending;

static int flush_output(void)
{
    int count = pending;

    pending = 0;
    return count && (int)fwrite(output, 1, count, stdout) != count;
}

static int emit(int ch)
{
    output[pending++] = ch;
    return pending == sizeof(output) && flush_output();
}

static int octal(int ch)
{
    return ch >= '0' && ch <= '7';
}

static int decode_escape(FILE *file)
{
    int ch, n, value, high = 0;

    ch = fgetc(file);
    if (ch == '\n' || ch == '$') return -2;
    if (ch == BACKSLASH) return ch;
    for (n = 0; escapes[n]; ++n)
        if (ch == escapes[n]) return escaped[n];
    if (octal(ch)) {
        value = ch - '0';
        for (n = 1; n < 3; ++n) {
            ch = fgetc(file);
            if (!octal(ch)) {
                if (ch >= 0) ungetc(ch, file);
                break;
            }
            value = (value << 3) + ch - '0';
        }
        return value & 255;
    }
    if (ch == 'M') {
        high = 128;
        ch = fgetc(file);
    }
    if (ch == '^') {
        ch = fgetc(file);
        if (ch >= 0) return high | (ch == '?' ? 127 : ch & 31);
    } else if (ch == '-' && high) {
        ch = fgetc(file);
        if (ch >= 0) return ch | high;
    }
    return -1;
}

static int process(FILE *file)
{
    int ch;

    while ((ch = fgetc(file)) >= 0) {
        if (ch == BACKSLASH) ch = decode_escape(file);
        if (ch == -2) continue;
        if (ch < 0 || emit(ch)) return 1;
    }
    return ferror(file);
}

int main(int argc, char **argv)
{
    FILE *file;
    char *name;
    int ch, i, status = 0;

    opterr = 0;
    ch = getopt(argc, argv, "");
    if (ch >= 0) {
        fputs("usage: unvis [file ...]\n", stderr);
        return 1;
    }
    i = optind;
    do {
        name = i < argc ? argv[i] : 0;
        file = stdin;
        if (name && (name[0] != '-' || name[1])) file = fopen(name, "r");
        if (!file || process(file)) {
            fputs("unvis: cannot process ", stderr);
            fputs(name ? name : "standard input", stderr);
            fputs("\n", stderr);
            status = 1;
        }
        if (file && file != stdin && fclose(file)) status = 1;
    } while (++i < argc);
    return flush_output() || status;
}
