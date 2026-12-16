#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { NL_FD, NL_NEXT, NL_AVAILABLE, NL_USED, NL_WIDTH, NL_START, NL_STEP, NL_BLANKS, NL_FORMAT, NL_KEEP, NL_LINE, NL_SECTION, NL_ADJACENT, NL_SETTINGS };
enum { BLOCK = 80, LIMIT = 32767 };
static char input[BLOCK];
static char output[BLOCK];
static char modes[] = "ntn";
static char marker[] = "\\:";
static int state[NL_SETTINGS];

static int take(void)
{
    int at = state[NL_NEXT], count, fd = state[NL_FD];

    if (at == state[NL_AVAILABLE]) {
        count = read(fd, input, BLOCK);
        if (count <= 0) return count ? -2 : -1;
        state[NL_AVAILABLE] = count;
        at = 0;
    }
    state[NL_NEXT] = at + 1;
    return input[at] & 255;
}

static int flush(void)
{
    int sent = 0, count;

    while (sent < state[NL_USED]) {
        count = write(1, output + sent, state[NL_USED] - sent);
        if (count <= 0) return -1;
        sent += count;
    }
    state[NL_USED] = 0;
    return 0;
}

static int emit(int byte)
{
    int at = state[NL_USED];

    output[at++] = byte;
    state[NL_USED] = at;
    if (at == BLOCK) return flush();
    return 0;
}

static int number(char *text)
{
    int value = 0, digit;

    if (!*text) return -1;
    while (*text) {
        digit = *text++ - '0';
        if (digit < 0 || digit > 9 || value > (LIMIT - digit) / 10) return -1;
        value = value * 10 + digit;
    }
    return value;
}

static int page_section(char *prefix, int length)
{
    int i;

    if (!length) return -1;
    for (i = 0; i < length; i += 2)
        if (prefix[i] != marker[0] || prefix[i+1] != marker[1]) return -1;
    return length / 2 - 1;
}

static int label(int numbered, char *sep)
{
    char digits[5];
    int value, count = 0, pad, fill = ' ';

    if (numbered) {
        if (state[NL_LINE] < 0) return -1;
        value = state[NL_LINE];
        do {
            digits[count++] = '0' + value % 10;
            value /= 10;
        } while (value && count < state[NL_WIDTH]);
        if (state[NL_LINE] > LIMIT - state[NL_STEP]) state[NL_LINE] = -1;
        else state[NL_LINE] += state[NL_STEP];
        if (state[NL_FORMAT] == 'z') fill = '0';
    }
    pad = state[NL_WIDTH] - count;
    if (state[NL_FORMAT] != 'l') while (pad-- > 0) if (emit(fill)) return -1;
    while (count) if (emit(digits[--count])) return -1;
    if (state[NL_FORMAT] == 'l') while (pad-- > 0) if (emit(' ')) return -1;
    while (*sep) if (emit(*sep++)) return -1;
    return 0;
}

static int filter(char *separator)
{
    char prefix[8];
    int byte, count, length, heading, numbered, i;

    state[NL_LINE] = state[NL_START];
    while ((byte = take()) >= 0) {
        count = 0;
        for (;;) {
            prefix[count++] = byte;
            if (byte == '\n' || count == 8) break;
            byte = take();
            if (byte < 0) break;
        }
        length = count;
        if (byte == '\n') {
            length--;
            if (length && prefix[length-1] == '\r') length--;
            if (length <= 6 && !(length & 1)) {
                heading = page_section(prefix, length);
                if (heading >= 0) {
                    if (!state[NL_KEEP] && heading >= state[NL_SECTION])
                        state[NL_LINE] = state[NL_START];
                    state[NL_SECTION] = heading;
                    state[NL_ADJACENT] = 0;
                    continue;
                }
            }
        }
        numbered = 0;
        if (modes[state[NL_SECTION]] == 'a') {
            if (!length) state[NL_ADJACENT] += 1;
            numbered = length || state[NL_ADJACENT] == state[NL_BLANKS];
            if (numbered) state[NL_ADJACENT] = 0;
        } else if (modes[state[NL_SECTION]] == 't') numbered = length != 0;
        if (label(numbered, separator)) return -1;
        for (i = 0; i < count; i++) if (emit(prefix[i])) return -1;
        while (byte >= 0 && byte != '\n') {
            byte = take();
            if (byte >= 0 && emit(byte)) return -1;
        }
        if (byte < 0) break;
    }
    if (byte == -2) return -1;
    return flush();
}

static int option(int name, char *arg)
{
    int value;

    if (name == 'n') {
        if (!strcmp(arg, "ln")) state[NL_FORMAT] = 'l';
        else if (!strcmp(arg, "rz")) state[NL_FORMAT] = 'z';
        else if (!strcmp(arg, "rn")) state[NL_FORMAT] = 'r';
        else return -1;
    } else if (name == 'b' || name == 'f' || name == 'h') {
        if (!*arg || arg[1] || !strchr("ant", *arg)) return -1;
        value = 1;
        if (name == 'f') value = 0;
        if (name == 'h') value = 2;
        modes[value] = *arg;
    } else if (name == 'd') {
        value = strlen(arg);
        if (!value || value > 2) return -1;
        marker[0] = arg[0];
        if (value == 2) marker[1] = arg[1];
    } else {
        value = number(arg);
        if (value < 0) return -1;
        if (name == 'v') state[NL_START] = value;
        else if (name == 'i') state[NL_STEP] = value;
        else if (name == 'l' && value) state[NL_BLANKS] = value;
        else if (name == 'w' && value && value <= 32) state[NL_WIDTH] = value;
        else return -1;
    }
    return 0;
}

static int usage(void)
{
    fputs("usage: nl [-p] [-b style] [-d delim] [-f style] [-h style]\n", stderr);
    fputs("          [-i incr] [-l count] [-n format] [-s sep] [-v start] [-w width] [file]\n", stderr);
    return 2;
}

int main(int argc, char **argv)
{
    int i = 1, name;
    char *arg, *separator = "\t";

    state[NL_WIDTH] = 6;
    state[NL_START] = 1;
    state[NL_STEP] = 1;
    state[NL_BLANKS] = 1;
    state[NL_SECTION] = 1;
    while (i < argc) {
        arg = argv[i];
        if (arg[0] != '-' || !arg[1]) break;
        i++;
        if (!strcmp(arg, "--")) break;
        if (!strcmp(arg, "-p")) {
            state[NL_KEEP] = 1;
            continue;
        }
        name = arg[1];
        arg += 2;
        if (!*arg) {
            if (i == argc) return usage();
            arg = argv[i++];
        }
        if (name == 's') separator = arg;
        else if (option(name, arg)) return usage();
    }
    if (i + 1 < argc) return usage();
    if (i < argc && strcmp(argv[i], "-")) {
        state[NL_FD] = open(argv[i], O_RDONLY);
        if (state[NL_FD] < 0) {
            fputs("nl: cannot open input\n", stderr);
            return 1;
        }
    }
    if (filter(separator)) {
        fputs("nl: I/O error or line number overflow\n", stderr);
        return 1;
    }
    return 0;
}
