#include <ctype.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#define DEFS 320
#define OUTPUT 576
#define NAME_BYTES 32
#define ARGS 152  /* The name followed by up to 120 argument bytes. */

static int fd, pending, definitions, output, expansions;

/* The input stack rescans expansions before reading any more of the file. */
static int take(char *area)
{
    unsigned char byte[1];
    int n;

    if (pending) return area[DEFS + --pending] & 255;
    expansions = 0;
    n = read(fd, byte, 1);
    if (n > 0) return byte[0];
    return n - 1;
}

static int push(char *area, int c)
{
    if (c < 0) return c == -2 ? -1 : 0;
    if (pending == OUTPUT - DEFS) return -1;
    area[DEFS + pending++] = c;
    return 0;
}

static int flush(char *area)
{
    int i = 0, n;

    while (i < output) {
        n = write(1, &area[OUTPUT + i], output - i);
        if (n < 1) return -1;
        i += n;
    }
    output = 0;
    return 0;
}

static int emit(char *area, int c)
{
    area[OUTPUT + output++] = c;
    if (output == 128) return flush(area);
    return 0;
}

static int letter(int c)
{
    return c == '_' || isalpha(c);
}

/* Each record contains a NUL-terminated name and replacement. */
static int lookup(char *area, char *name)
{
    int at = 0;

    while (at < definitions) {
        if (!strcmp(name, &area[at])) return at;
        at += strlen(&area[at]) + 1;
        at += strlen(&area[at]) + 1;
    }
    return -1;
}

static int define(char *area, char *name, char *value)
{
    int at = lookup(area, name);
    int size = strlen(name) + 1, n;

    if (at >= 0) {
        n = size + strlen(&area[at + size]) + 1;
        definitions -= n;
        memmove(&area[at], &area[at + n], definitions - at);
    }
    n = strlen(value) + 1;
    if (size + n > DEFS - definitions) return -1;
    memcpy(&area[definitions], name, size);
    memcpy(&area[definitions + size], value, n);
    definitions += size + n;
    return 0;
}

static int quote(char *area, char *args, int at)
{
    int depth = 1, c;

    while ((c = take(area)) > 0) {
        if (c == 96) depth++;
        if (c == 39 && !--depth) return at;
        if (args) {
            if (at == ARGS - 1) return -1;
            args[at++] = c;
        } else if (emit(area, c)) return -1;
    }
    return -1;
}

static int collect(char *area, char *args, int *offset)
{
    int count = 1, depth = 0, at = NAME_BYTES, c;

    for (;;) {
        offset[count] = at;
        do { c = take(area); } while (isspace(c));
        while (c > 0) {
            if (c == 96) {
                at = quote(area, args, at);
                if (at < 0) return -1;
            } else if (!depth && (c == ',' || c == ')')) {
                args[at++] = 0;
                if (c == ')') return count;
                if (++count == 5 || at == ARGS) return -1;
                break;
            } else {
                if (c == '(') depth++;
                if (c == ')') depth--;
                if (at == ARGS - 1) return -1;
                args[at++] = c;
            }
            c = take(area);
        }
        if (c <= 0) return -1;
    }
}

static int replay(char *area, char *text)
{
    int n = strlen(text);

    while (n) if (push(area, text[--n] & 255)) return -1;
    return 0;
}

/* Substitute the arguments while pushing replacement text in reverse. */
static int expand(char *area, char *text, char *args, int *offset, int count)
{
    int at = strlen(text), c, arg;

    while (at) {
        c = text[--at];
        if (at && text[at - 1] == '$') {
            if (c == '#') {
                at--;
                c = '0' + count;
            } else if (c >= '0' && c <= '9') {
                at--;
                arg = c - '0';
                if (arg <= count && replay(area, &args[offset[arg]]))
                    return -1;
                continue;
            }
        }
        if (push(area, c)) return -1;
    }
    return 0;
}

static int line(char *area, int keep)
{
    int c;

    while ((c = take(area)) > 0) {
        if (keep && emit(area, c)) return -1;
        if (c == 10) return 0;
    }
    return c == -1 ? 0 : -1;
}

static int word(char *area, int c)
{
    char args[ARGS];
    int offset[5], at, i = 0, kind = 0, n = 0;

    offset[0] = 0;

    do {
        if (i == NAME_BYTES - 1) return -1;
        args[i++] = c;
        c = take(area);
    } while (c == '_' || isalnum(c));
    args[i] = 0;
    at = lookup(area, args);
    if (at < 0) {
        if (!strcmp(args, "dnl")) kind = 1;
        else if (c == '(') {
            if (!strcmp(args, "define")) kind = 2;
            else if (!strcmp(args, "ifdef")) kind = 3;
            else if (!strcmp(args, "ifelse")) kind = 4;
        }
        if (!kind) {
            for (n = 0; n < i; n++) if (emit(area, args[n])) return -1;
            return push(area, c);
        }
    }
    if (c == '(') {
        n = collect(area, args, offset);
        if (n < 0) return -1;
    } else if (push(area, c)) return -1;
    if (++expansions > 128) return -1;
    if (at >= 0) return expand(area, &area[at + i + 1], args, offset, n);
    if (kind == 1) return line(area, 0);
    if (kind == 2) return define(area, &args[NAME_BYTES], n > 1 ? &args[offset[2]] : "");
    if (kind == 3) i = lookup(area, &args[NAME_BYTES]) >= 0 ? 2 : 3;
    else i = n > 1 && !strcmp(&args[NAME_BYTES], &args[offset[2]]) ? 3 : 4;
    if (i <= n) return replay(area, &args[offset[i]]);
    return 0;
}

static int scan(char *area)
{
    int c;

    while ((c = take(area)) > 0) {
        if (letter(c)) {
            if (word(area, c)) return -1;
        } else if (c == 96) {
            if (quote(area, 0, 0) < 0) return -1;
        } else {
            if (emit(area, c)) return -1;
            if (c == '#' && line(area, 1)) return -1;
        }
    }
    return c == -1 ? 0 : -1;
}

int main(int argc, char **argv)
{
    char area[OUTPUT + 128];
    int bad;

    if (argc > 2) return 2;
    if (argc == 2 && strcmp(argv[1], "-")) fd = open(argv[1], O_RDONLY);
    bad = fd < 0 || scan(area);
    if (fd > 0) close(fd);
    if (flush(area) || bad) {
        write(2, "m4: input, expansion or output error\r\n", 38);
        return 1;
    }
    return 0;
}
