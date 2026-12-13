/* Copyright (c) 1985, 1993 The Regents of the University of California.
 * See unifdef-notice.h for the redistribution terms. */
/* Adapted from Dave Yost's unifdef in FreeBSD 2.2.8. */
#include <ctype.h>
#include <stdio.h>
#include <string.h>

enum { DEFINE = 1, UNDEFINE, IF, ELSE, ENDIF, ELIF };
enum { COMPLEMENT = 1, BLANK = 2, TEXT = 4 };
enum { SCAN = 0, IGNORE, DROP, LINE_BYTES = 512, NAME_BYTES = 256 };
enum { COMMENT = 1, SYMBOL = 7, OTHER_BRANCH = 32, AFTER_ELSE = 64 };

static int namechar(int c)
{
    return isalnum(c) || c == '_';
}

static char *space(char *p)
{
    while (*p == ' ' || *p == '\t') p++;
    return p;
}

static char *gap(char *p, int text)
{
    char *end;
    p = space(p);
    while (!text && *p == '/' && p[1] == '*') {
        end = strstr(p + 2, "*/");
        if (!end) break;
        p = space(end + 2);
    }
    return p;
}

static int word(char *p, char *s)
{
    int n = strlen(s);
    return !strncmp(p, s, n) && !namechar(p[n]);
}

/* Track quotes and block comments across physical input lines. */
static int scan(char *p, int state)
{
    while (*p) {
        if (state == COMMENT) {
            p = strstr(p, "*/");
            if (!p) return COMMENT;
            p = p + 2;
            state = SCAN;
        } else if (state) {
            if (*p == '\\' && p[1]) p++;
            else if (*p == state) state = SCAN;
            p++;
        } else if (*p == '/' && p[1] == '*') {
            state = COMMENT;
            p = p + 2;
        } else if (*p == '/' && p[1] == '/') {
            return SCAN;
        } else {
            if (*p == '\'' || *p == '"') state = *p;
            p++;
        }
    }
    return state;
}

static int directive(char *p)
{
    if (word(p, "ifdef")) return DEFINE;
    if (word(p, "ifndef")) return UNDEFINE;
    if (word(p, "if")) return IF;
    if (word(p, "else")) return ELSE;
    if (word(p, "endif")) return ENDIF;
    if (word(p, "elif")) return ELIF;
    return 0;
}

static int lookup(char *names, char *p)
{
    int i = 1;
    while (*names) {
        if (word(p, names)) return i;
        names = names + strlen(names) + 1;
        i++;
    }
    return 0;
}

static int branch(int saved, int val, int rejected)
{
    if (saved == DROP) return DROP;
    if (!rejected) return saved;
    if (val & 2) return IGNORE;
    return DROP;
}

static int fail(char *why)
{
    fprintf(stderr, "unifdef: %s\n", why);
    return 2;
}

static int filter(FILE *input, char *names, int *defs, int flags)
{
    char line[LINE_BYTES], *p;
    int frames[48];
    int depth = 0, active = 0, state = SCAN, mode = SCAN, changed = 0;
    int kind, sym, frame, keep, val, rejected;

    while (fgets(line, sizeof(line), input)) {
        if (strlen(line) == LINE_BYTES - 1 && line[LINE_BYTES - 2] != '\n' &&
            fgetc(input) != EOF) return fail("input line too long");
        p = space(line);
        kind = 0;
        keep = 1;
        if (!state && *p == '#') {
            p = gap(p + 1, (flags & TEXT) || mode == IGNORE);
            kind = directive(p);
        }
        if (!(flags & TEXT) && mode != IGNORE) state = scan(line, state);
        if (kind >= DEFINE && kind <= IF) {
            if (depth == 48) return fail("conditional nesting limit");
            sym = 0;
            if (kind != IF) {
                p = p + (kind == DEFINE ? 5 : 6);
                sym = lookup(names, gap(p, (flags & TEXT) || mode == IGNORE));
                if (active & (1 << sym)) sym = 0;
            }
            frame = sym | (mode << 3);
            if (sym) {
                val = defs[sym];
                rejected = (kind == DEFINE) != (val & 1);
                if (!rejected) frame |= OTHER_BRANCH;
                mode = branch(mode, val, rejected);
                active |= 1 << sym;
                keep = val & 2;
            }
            frames[depth++] = frame;
        }
        if (kind >= ELSE) {
            if (!depth) return fail("directive without matching if");
            frame = frames[depth-1];
            sym = frame & SYMBOL;
            if (kind != ENDIF && (frame & AFTER_ELSE))
                return fail("directive after else");
            if (kind == ELIF && sym)
                return fail("elif in resolved conditional");
            if (kind == ELSE) frames[depth-1] |= AFTER_ELSE;
            if (kind == ENDIF || kind == ELSE) {
                if (sym) {
                    keep = defs[sym] & 2;
                    mode = (frame >> 3) & 3;
                    if (kind == ELSE)
                        mode = branch(mode, defs[sym], frame & OTHER_BRANCH);
                    else active &= ~(1 << sym);
                }
                if (kind == ENDIF) depth--;
            }
        }
        keep = (keep && mode != DROP) != !!(flags & COMPLEMENT);
        if (!keep) changed = 1;
        if (keep && fputs(line, stdout) < 0) return 2;
        if (!keep && (flags & BLANK) && putchar('\n') == EOF) return 2;
    }
    if (depth || state) return fail("premature end of input");
    if (ferror(input)) return 2;
    return changed;
}

int main(int argc, char **argv)
{
    char names[NAME_BYTES], *arg, *name, *p = names;
    int defs[8], i, sym, count = 0, flags = 0, val, size, status, bytes = 0;
    FILE *input = stdin;

    *p = 0;
    for (i = 1; i < argc; i++) {
        arg = argv[i];
        if (*arg != '-' || !arg[1]) break;
        arg++;
        if (!strcmp(arg, "c")) flags |= COMPLEMENT;
        else if (!strcmp(arg, "l")) flags |= BLANK;
        else if (!strcmp(arg, "t")) flags |= TEXT;
        else {
            val = 0;
            if (*arg == 'i') {
                val = 2;
                arg++;
            }
            if ((*arg != 'D' && *arg != 'U') || !arg[1])
                return fail("usage: unifdef [-clt] [-Dsym | -Usym | -iDsym | -iUsym] ... [file]");
            val |= *arg == 'D';
            name = arg + 1;
            size = 0;
            while (namechar(name[size])) size++;
            if (name[size]) return fail("invalid symbol");
            sym = lookup(names, name);
            if (!sym) {
                if (count == 7 || bytes + size + 2 > NAME_BYTES)
                    return fail("too many symbols");
                memcpy(p, name, size + 1);
                bytes += size + 1;
                p = names + bytes;
                *p = 0;
                sym = ++count;
            }
            defs[sym] = val;
        }
    }
    if (!count || i + 1 < argc) return fail("specify symbols and at most one file");
    if (i < argc && strcmp(argv[i], "-")) input = fopen(argv[i], "r");
    if (!input) return fail("cannot open input file");
    status = filter(input, names, defs, flags);
    if (input != stdin && fclose(input) < 0) return 2;
    return status;
}
