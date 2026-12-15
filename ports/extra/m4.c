#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define DEFS 320
#define PENDING_BYTES 256
#define OUTPUT_BYTES 62
#define INPUT_BYTES 32
#define INPUT_FRAME (INPUT_BYTES + 2)
#define NAME_BYTES 32
#define ARGS 152
#define INCLUDE_DEPTH 4

static int pending, definitions, output, expansions, depth;
static int source_fd[INCLUDE_DEPTH + 1], source_base[INCLUDE_DEPTH + 1];
static int begin_quote = 96, end_quote = 39;
static unsigned char io[PENDING_BYTES + OUTPUT_BYTES];

/* After the definitions, each source has a cursor, length and input buffer. */
static int take(char *area)
{
    unsigned char *input;
    int n, pos;

    while (pending == source_base[depth]) {
        expansions = 0;
        input = (unsigned char *)area + DEFS + depth * INPUT_FRAME;
        pos = input[0];
        if (pos == input[1]) {
            n = read(source_fd[depth], input + 2, INPUT_BYTES);
            if (n <= 0) {
                if (n || !depth) return n - 1;
                close(source_fd[depth--]);
                continue;
            }
            input[1] = n;
            pos = 0;
        }
        input[0] = pos + 1;
        return input[pos + 2];
    }
    return io[--pending];
}

static int include_file(char *area, char *path, int optional)
{
    int next;

    if (depth == INCLUDE_DEPTH) return -1;
    next = open(path, O_RDONLY);
    if (next < 0) return optional ? 0 : -1;
    depth++;
    source_fd[depth] = next;
    source_base[depth] = pending;
    memset(area + DEFS + depth * INPUT_FRAME, 0, 2);
    return 0;
}

static int push(int c)
{
    if (c < 0) return -(c == -2);
    if (pending == PENDING_BYTES) return -1;
    io[pending++] = c;
    return 0;
}

static int flush(void)
{
    int count = output;

    output = 0;
    return -((int)fwrite(io + PENDING_BYTES, 1, count, stdout) != count);
}

static int emit(int c)
{
    io[PENDING_BYTES + output++] = c;
    if (output == OUTPUT_BYTES) return flush();
    return 0;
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
    if (!value) return 0;
    n = strlen(value) + 1;
    if (size + n > DEFS - definitions) return -1;
    strcpy(&area[definitions], name);
    strcpy(&area[definitions + size], value);
    definitions += size + n;
    return 0;
}

static int quote(char *area, char *args, int at)
{
    int depth = 1, c;

    while ((c = take(area)) > 0) {
        if (c == end_quote) {
            if (!--depth) return at;
        } else if (c == begin_quote) depth++;
        if (args) {
            if (at == ARGS - 1) return -1;
            args[at++] = c;
        } else if (emit(c)) return -1;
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
            if (c == begin_quote) {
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

static int replay(char *text)
{
    int n = strlen(text);

    while (n) if (push(text[--n] & 255)) return -1;
    return 0;
}

/* Push substitutions in reverse so the scanner reads them in order. */
static int expand(char *text, char *args, int *offset, int count)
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
                if (arg <= count && replay(&args[offset[arg]]))
                    return -1;
                continue;
            }
        }
        if (push(c)) return -1;
    }
    return 0;
}

static int line(char *area, int keep)
{
    int c;

    while ((c = take(area)) > 0) {
        if (keep && emit(c)) return -1;
        if (c == 10) return 0;
    }
    return c == -1 ? 0 : -1;
}

static int builtin(char *name, int count)
{
    char *entry = "dnl\0changequote\0define\0ifdef\0ifelse\0include\0sinclude\0undefine";
    int kind;

    for (kind = 1; kind <= count; kind++) {
        if (!strcmp(name, entry)) return kind;
        entry = entry + strlen(entry) + 1;
    }
    return 0;
}

static int word(char *area, int c)
{
    char args[ARGS];
    char *first = &args[NAME_BYTES], *second;
    int offset[5], at, i = 0, kind, n = 0;

    offset[0] = 0;

    do {
        if (i == NAME_BYTES - 1) return -1;
        args[i++] = c;
        c = take(area);
    } while (c == '_' || isalnum(c));
    args[i] = 0;
    at = lookup(area, args);
    if (at < 0) {
        kind = builtin(args, c == '(' ? 8 : 2);
        if (!kind) {
            for (n = 0; n < i; n++) if (emit(args[n])) return -1;
            return push(c);
        }
    }
    if (c == '(') {
        n = collect(area, args, offset);
        if (n < 0) return -1;
    } else if (push(c)) return -1;
    if (++expansions > 128) return -1;
    if (at >= 0) return expand(&area[at + i + 1], args, offset, n);
    if (kind == 1) return line(area, 0);
    if (kind < 4) {
        second = n > 1 ? &args[offset[2]] : "";
        if (kind == 3) return define(area, first, second);
        if (n > 2 || strlen(second) > 1) return -1;
        if (n && strlen(first) > 1) return -1;
        begin_quote = n ? first[0] & 255 : 96;
        end_quote = second[0] & 255;
        if (!end_quote) end_quote = 39;
        return 0;
    }
    if (kind >= 6) {
        if (n != 1) return -1;
        if (kind == 8) return define(area, first, 0);
        return include_file(area, first, kind == 7);
    }
    if (kind == 4) i = lookup(area, first) >= 0 ? 2 : 3;
    else i = n > 1 && !strcmp(first, &args[offset[2]]) ? 3 : 4;
    if (i <= n) return replay(&args[offset[i]]);
    return 0;
}

static int scan(char *area)
{
    int c;

    while ((c = take(area)) > 0) {
        if (c == '_' || isalpha(c)) {
            if (word(area, c)) return -1;
        } else if (c == begin_quote) {
            if (quote(area, 0, 0) < 0) return -1;
        } else {
            if (emit(c)) return -1;
            if (c == '#' && line(area, 1)) return -1;
        }
    }
    return c == -1 ? 0 : -1;
}

int main(int argc, char **argv)
{
    char workspace[DEFS + (INCLUDE_DEPTH + 1) * INPUT_FRAME];
    int bad;

    memset(workspace + DEFS, 0, 2);
    if (argc > 2) return 2;
    if (argc == 2 && strcmp(argv[1], "-")) source_fd[0] = open(argv[1], O_RDONLY);
    bad = source_fd[0];
    if (bad >= 0) bad = scan(workspace);
#ifdef __286BSD__
    if (!(flush() | bad)) return 0;
#else
    if (!(flush() | bad) && !fflush(stdout)) return 0;
#endif
    fputs("m4: input, expansion or output error\r\n", stderr);
    return 1;
}
