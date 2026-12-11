#include <stdio.h>
#include <unistd.h>

enum {
    BACKSLASH = 92, CSTYLE = 1, OCTAL = 2, SAFE = 4, NOSLASH = 8,
    NONE = 16, TAB = 32, WHITE = 64, MARK = 128
};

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

static int flags, width, column;

static int plain_byte(int ch)
{
    return (flags & NONE) || (ch > ' ' && ch < 127) ||
        (!(flags & WHITE) && (ch == ' ' || ch == '\n')) ||
        (!(flags & (TAB | WHITE)) && ch == '\t') ||
        ((flags & SAFE) && (ch == '\r' || ch == '\b' || ch == 7));
}

static int encode(int ch, int following, char *bytes)
{
    int i, used = 0;

    if (ch == '\n' && (flags & MARK) && !(flags & NONE)) {
        if (!(flags & NOSLASH)) bytes[used++] = BACKSLASH;
        bytes[used++] = '$';
        bytes[used++] = '\n';
        return used;
    }
    if (plain_byte(ch)) {
        bytes[used++] = ch;
        if (ch == BACKSLASH && (!(flags & NOSLASH) || (flags & NONE)))
            bytes[used++] = ch;
        return used;
    }
    if (flags & CSTYLE) {
        for (i = 0; escapes[i]; ++i) {
            if (ch != escaped[i]) continue;
            bytes[0] = BACKSLASH;
            bytes[1] = escapes[i];
            return 2;
        }
        if (!ch && !octal(following)) {
            bytes[0] = BACKSLASH;
            bytes[1] = '0';
            return 2;
        }
    }
    if ((ch & 127) == ' ' || (flags & OCTAL) || (!ch && (flags & CSTYLE))) {
        bytes[0] = BACKSLASH;
        bytes[1] = '0' + (ch >> 6);
        bytes[2] = '0' + ((ch >> 3) & 7);
        bytes[3] = '0' + (ch & 7);
        return 4;
    }
    if (!(flags & NOSLASH)) bytes[used++] = BACKSLASH;
    if (ch >= 128) bytes[used++] = 'M';
    ch = ch & 127;
    if (ch < ' ' || ch == 127) {
        bytes[used++] = '^';
        bytes[used++] = ch == 127 ? '?' : ch + '@';
    } else {
        bytes[used++] = '-';
        bytes[used++] = ch;
    }
    return used;
}

static int next_column(int start, char *bytes, int count)
{
    int i, ch;

    for (i = 0; i < count; ++i) {
        ch = bytes[i];
        if (ch == '\r' || ch == '\n') start = 0;
        else if (ch == '\t') start = (start + 8) & ~7;
        else if (ch == '\b') start = start ? start - 1 : 0;
        else ++start;
    }
    return start;
}

static int fold_line(void)
{
    column = 0;
    return emit(BACKSLASH) || emit('\n');
}

static int process(FILE *file)
{
    char bytes[4];
    int ch = fgetc(file), following, count = 0, i, end;

    while (ch >= 0) {
        following = fgetc(file);
        count = encode(ch, following, bytes);
        if (width) {
            end = next_column(column, bytes, count);
            if (column && end >= width) {
                if (fold_line()) return 1;
                end = next_column(0, bytes, count);
            }
            column = end;
        }
        for (i = 0; i < count; ++i)
            if (emit(bytes[i])) return 1;
        ch = following;
    }
    return ferror(file) || (width && count && bytes[count - 1] != '\n' && fold_line());
}

static int fold_width(char *text)
{
    int value = 0;

    while (*text >= '0' && *text <= '9') {
        if (value > 3275) return 0;
        value = value * 10 + *text++ - '0';
    }
    return !*text && value >= 5 ? value : 0;
}

int main(int argc, char **argv)
{
    FILE *file;
    char *name;
    int ch, i, status = 0;

    opterr = 0;
    while ((ch = getopt(argc, argv, "bcfF:lnostw")) >= 0) {
        if (ch == 'b') flags |= NOSLASH;
        else if (ch == 'c') flags |= CSTYLE;
        else if (ch == 'f') width = 80;
        else if (ch == 'F') {
            width = fold_width(optarg);
            if (!width) break;
        }
        else if (ch == 'l') flags |= MARK;
        else if (ch == 'n') flags |= NONE;
        else if (ch == 'o') flags |= OCTAL;
        else if (ch == 's') flags |= SAFE;
        else if (ch == 't') flags |= TAB;
        else if (ch == 'w') flags |= WHITE;
        else break;
    }
    if (ch >= 0) {
        fputs("usage: vis [-bcflnostw] [-F columns] [file ...]\n", stderr);
        return 1;
    }
    i = optind;
    do {
        name = i < argc ? argv[i] : 0;
        file = stdin;
        if (name && (name[0] != '-' || name[1])) file = fopen(name, "r");
        if (!file || process(file)) {
            fputs("vis: cannot process ", stderr);
            fputs(name ? name : "standard input", stderr);
            fputs("\n", stderr);
            status = 1;
        }
        if (file && file != stdin && fclose(file)) status = 1;
    } while (++i < argc);
    return flush_output() || status;
}
