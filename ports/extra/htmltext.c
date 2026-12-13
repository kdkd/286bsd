#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { SOURCE, READ_AT, READ_END, PUSHBACK, OUT, LINE, SPACE, FAILED };
static int state[8];
static unsigned char input[128], output[128];

static int next_byte(void)
{
    int used;
    if (state[PUSHBACK] >= 0) {
        used = state[PUSHBACK];
        state[PUSHBACK] = -1;
        return used;
    }
    if (state[READ_AT] == state[READ_END]) {
        used = read(state[SOURCE], input, sizeof(input));
        if (used <= 0) {
            if (used < 0) state[FAILED] = 1;
            return -1;
        }
        state[READ_AT] = 0;
        state[READ_END] = used;
    }
    return input[state[READ_AT]++];
}

static void flush(void)
{
    int done = 0, used;
    while (done < state[OUT]) {
        used = write(1, output + done, state[OUT] - done);
        if (used <= 0) {
            state[FAILED] = 1;
            break;
        }
        done += used;
    }
    state[OUT] = 0;
}

static void put(int c)
{
    output[state[OUT]++] = c;
    if (state[OUT] == sizeof(output)) flush();
}

static void newline(void)
{
    if (state[LINE]) put('\n');
    state[LINE] = 0;
    state[SPACE] = 0;
}

static void text(int c)
{
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f') {
        state[SPACE] = state[LINE];
    } else if (c >= 32 && c <= 126) {
        if (state[SPACE]) put(' ');
        put(c);
        state[LINE] = 1;
        state[SPACE] = 0;
    }
}

static int lower(int c)
{
    if (c >= 'A' && c <= 'Z') return c + ('a' - 'A');
    return c;
}

static int name_byte(int c)
{
    c = lower(c);
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ':' || c == '-';
}

/* Skip a quoted attribute or declaration until its unquoted closing bracket. */
static void attributes(int c)
{
    int quote = 0;
    while (c >= 0) {
        if (quote) {
            if (c == quote) quote = 0;
        } else if (c == '>') return;
        else if (c == '\'' || c == '"') quote = c;
        c = next_byte();
    }
}

static void comment(void)
{
    int c, dashes = 0;
    while ((c = next_byte()) >= 0) {
        if (c == '>' && dashes == 2) return;
        if (c != '-') dashes = 0;
        else if (dashes < 2) dashes++;
    }
}

static void raw_text(char *end)
{
    int c, match = 0;
    while ((c = next_byte()) >= 0) {
        if (!end[match] && (c == ' ' || c == '\t' || c == '\n' ||
            c == '\r' || c == '\f' || c == '>' || c == '/')) {
            attributes(c);
            return;
        }
        if (end[match] && lower(c) == end[match]) match++;
        else match = c == '<';
    }
}

static void tag(void)
{
    char name[9];
    int c = next_byte(), length = 0, closing = 0;
    if (c == '!') {
        c = next_byte();
        if (c == '-') {
            c = next_byte();
            if (c == '-') {
                comment();
                return;
            }
        }
        attributes(c);
        return;
    }
    if (c == '/') {
        closing = 1;
        c = next_byte();
    }
    if (lower(c) < 'a' || lower(c) > 'z') {
        text('<');
        if (closing) text('/');
        state[PUSHBACK] = c;
        return;
    }
    while (name_byte(c)) {
        if (length < 8) name[length++] = lower(c);
        c = next_byte();
    }
    name[length] = 0;
    attributes(c);
    if (!closing && !strcmp(name, "script")) raw_text("</script");
    else if (!closing && !strcmp(name, "style")) raw_text("</style");
    else if (!closing && !strcmp(name, "title")) raw_text("</title");
    else if (!strcmp(name, "td") || !strcmp(name, "th")) text(' ');
    else if (!strcmp(name, "p") || !strcmp(name, "br") ||
        !strcmp(name, "li") || !strcmp(name, "div") || !strcmp(name, "tr") ||
        (name[0] == 'h' && name[1] >= '1' && name[1] <= '6' && !name[2])) newline();
}

static int entity_value(char *name)
{
    int c, i = 1, value = 0, base = 10;
    if (!strcmp(name, "amp")) return '&';
    if (!strcmp(name, "lt")) return '<';
    if (!strcmp(name, "gt")) return '>';
    if (!strcmp(name, "quot")) return '"';
    if (!strcmp(name, "apos")) return '\'';
    if (!strcmp(name, "nbsp")) return ' ';
    if (name[0] != '#') return -1;
    if (lower(name[i]) == 'x') {
        i++;
        base = 16;
    }
    if (!name[i]) return -1;
    while (name[i]) {
        c = lower(name[i++]);
        if (c >= '0' && c <= '9') c -= '0';
        else if (c >= 'a' && c <= 'f') c = c - 'a' + 10;
        else return -1;
        if (c >= base) return -1;
        value = value * base + c;
        if (value > 126) return -1;
    }
    if (value < 32) return -1;
    return value;
}

static void entity(void)
{
    char name[9];
    int n = 0, c, value;
    while ((c = next_byte()) >= 0 && n < 8) {
        if (!(name_byte(c) || (n == 0 && c == '#'))) break;
        name[n++] = c;
    }
    name[n] = 0;
    if (c == ';') {
        value = entity_value(name);
        if (value >= 0) {
            text(value);
            return;
        }
    }
    text('&');
    for (value = 0; value < n; value++) text(name[value]);
    state[PUSHBACK] = c;
}

int main(int argc, char **argv)
{
    int c;
    if (argc > 2) {
        fputs("usage: htmltext [FILE]\n", stderr);
        return 1;
    }
    if (argc == 2 && strcmp(argv[1], "-")) {
        state[SOURCE] = open(argv[1], O_RDONLY);
        if (state[SOURCE] < 0) {
            fputs("htmltext: cannot open input\n", stderr);
            return 1;
        }
    }
    state[PUSHBACK] = -1;
    while (!state[FAILED] && (c = next_byte()) >= 0) {
        if (c == '<') tag();
        else if (c == '&') entity();
        else text(c);
    }
    newline();
    flush();
    if (state[SOURCE]) close(state[SOURCE]);
    return state[FAILED];
}
