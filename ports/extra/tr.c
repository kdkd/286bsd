#include <string.h>
#include <unistd.h>

#define MEMBER 1
#define DELETE 2
#define SQUEEZE 4

static int complement, deleting, squeezing;
static int chunk_size = 128;

static int report(char *message)
{
    write(2, message, strlen(message));
    write(2, "\r\n", 2);
    return 1;
}

static int symbol(char *text, char *cursor)
{
    int at = cursor[0] & 255;
    int ch = text[at++], n;
    char *escapes = "abtnvfr";

    if (ch == '\\' && text[at]) {
        ch = text[at++];
        if (ch >= '0' && ch <= '7') {
            ch -= '0';
            for (n = 1; n < 3 && text[at] >= '0' && text[at] <= '7'; n++)
                ch = ch * 8 + text[at++] - '0';
        } else {
            n = 0;
            while (escapes[n] && escapes[n] != ch) n++;
            if (escapes[n]) ch = 7 + n;
        }
    }
    cursor[0] = at;
    return ch & 255;
}

static int find_class(char *classes, char *text, char *cursor)
{
    int at = 0, pos = (cursor[0] & 255) + 2, len;

    while (classes[at]) {
        len = 0;
        while (classes[at + len] == text[pos + len] && classes[at + len] != ':') len++;
        if (classes[at + len] == ':' && text[pos + len] == ':' && text[pos + len + 1] == ']') {
            cursor[0] = pos + len + 2;
            return at + len + 1;
        }
        while (classes[at++] != ';') {}
    }
    return -1;
}

/* The iterator keeps a byte cursor for each string and the pending range. */
static int element(char *text, char *state)
{
    char *classes = "alnum:0-9A-Za-z;alpha:A-Za-z;blank:\\t ;cntrl:\\000-\\037\\177;digit:0-9;graph:!-~;lower:a-z;print: -~;punct:!-/:-@[-`{-~;space:\\t-\\r ;upper:A-Z;xdigit:0-9A-Fa-f;";
    char *cursor = state;
    int at, ch, stop;

    if (state[2] != state[3]) {
        ch = (state[2] & 255) + 1;
        state[2] = ch;
        return ch;
    }
    at = state[1] & 255;
    if (classes[at] == ';') state[1] = 0;
    if (!state[1]) {
        at = state[0] & 255;
        if (!text[at]) return -1;
        if (text[at] == '[' && text[at + 1] == ':') {
            ch = find_class(classes, text, state);
            if (ch < 0) return -2;
            state[1] = ch;
        }
    }
    if (state[1]) {
        text = classes;
        cursor = &state[1];
    }
    ch = symbol(text, cursor);
    at = cursor[0] & 255;
    if (text[at] == '-' && text[at + 1]) {
        cursor[0] = at + 1;
        stop = symbol(text, cursor);
        if (stop < ch) cursor[0] = at;
        else {
            state[2] = ch;
            state[3] = stop;
        }
    }
    return ch;
}

static int configure(char *from, char *to, char *map, char *flags)
{
    char source[4];
    char dest[4];
    int ch, i = 0, last = -1, target, translate = to && !deleting;

    memset(source, 0, 4);
    memset(dest, 0, 4);
    memset(flags, 0, 256);
    for (ch = 0; ch < 256; ch++) map[ch] = ch;
    if (complement) {
        while ((ch = element(from, source)) >= 0) flags[ch] = MEMBER;
        if (ch < -1) return -1;
    }
    while (1) {
        if (complement) {
            if (i == 256) break;
            ch = i++;
            if (flags[ch] & MEMBER) continue;
        } else {
            ch = element(from, source);
            if (ch < -1) return -1;
            if (ch < 0) break;
        }
        if (deleting) flags[ch] = DELETE;
        else if (translate) {
            target = element(to, dest);
            if (target < -1) return -1;
            if (target >= 0) last = target;
            if (last < 0) return -1;
            map[ch] = last;
        } else flags[ch] = SQUEEZE;
    }
    if (to) {
        memset(dest, 0, 4);
        while ((ch = element(to, dest)) >= 0)
            if (squeezing) flags[ch] = flags[ch] | SQUEEZE;
        if (ch < -1) return -1;
    }
    return 0;
}

static int filter(char *map, char *flags)
{
    char buffer[128];
    int n, i, out, sent, written, ch, last = -1;

    while ((n = read(0, buffer, chunk_size)) > 0) {
        out = 0;
        for (i = 0; i < n; i++) {
            ch = buffer[i] & 255;
            if (flags[ch] & DELETE) continue;
            ch = map[ch] & 255;
            if (ch == last && (flags[ch] & SQUEEZE)) continue;
            buffer[out++] = ch;
            last = ch;
        }
        for (sent = 0; sent < out; sent += written) {
            written = write(1, &buffer[sent], out - sent);
            if (written <= 0) return 1;
        }
    }
    return n < 0;
}

int main(int argc, char **argv)
{
    char map[256];
    char flags[256];
    char *to = 0;
    int opt, count;

    while ((opt = getopt(argc, argv, "cCdsu")) != -1) {
        if (opt == 'c' || opt == 'C') complement = 1;
        else if (opt == 'd') deleting = 1;
        else if (opt == 's') squeezing = 1;
        else if (opt == 'u') chunk_size = 1;
        else return 1;
    }
    count = argc - optind;
    if (count < 1 || count > 2 || (deleting ? count != squeezing + 1 : !squeezing && count != 2))
        return report("usage: tr [-cCdsu] string1 [string2]");
    if (count == 2) to = argv[optind + 1];
    if (!configure(argv[optind], to, map, flags)) return filter(map, flags);
    return report("tr: invalid character set");
}
