#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { WORD = 256, MACRO, NAME_BYTES = 64, LOCAL_BYTES = 512, INDEX_BYTES = 16384 };
enum { TAG_NONE, TAG_NAME, TAG_PARAMS, TAG_ATTR };

static int count, capacity;
static char word[NAME_BYTES];
static unsigned char input[256];
static int line, word_line;
static int fd, cursor, length, ch, failed, defines;

static void step(void)
{
    if (ch == '\n') {
        if (line == 65535) failed = 1;
        else ++line;
    }
    if (cursor == length && length >= 0) {
        length = read(fd, input, sizeof(input));
        cursor = 0;
        if (length < 0) failed = 1;
    }
    ch = cursor < length ? input[cursor++] : -1;
}

static int name_start(int c)
{
    return c == '_' || (c >= 0 && isalpha(c));
}

static void identifier(void)
{
    int used = 0;

    word_line = line;
    while (name_start(ch) || (ch >= '0' && ch <= '9')) {
        if (used < NAME_BYTES-1) word[used] = ch;
        if (used < NAME_BYTES) used++;
        step();
    }
    word[used < NAME_BYTES ? used : 0] = 0;
}

static void remember(char *tags, char *file, char *name, int at)
{
    char entry[256];
    int size, pos;

    if (!*name) return;
    size = snprintf(entry, sizeof(entry), "%s\t%s\t%u\n", name, file, at);
    if (size < 0 || size >= (int)sizeof(entry) || size >= capacity-count) {
        failed = 1;
        return;
    }
    for (pos = 0; pos < count; pos += strlen(tags+pos)+1)
        if (strcmp(tags+pos, entry) > 0) break;
    ++size;
    memmove(tags+pos+size, tags+pos, count-pos);
    memcpy(tags+pos, entry, size);
    count += size;
}

static int directive(void)
{
    int last = 0, result = 0;

    while (ch == ' ' || ch == '\t') step();
    if (name_start(ch)) {
        identifier();
        if (!strcmp(word, "define")) {
            while (ch == ' ' || ch == '\t') step();
            if (name_start(ch)) {
                identifier();
                result = defines || ch == '(';
            }
        }
    }
    while (ch >= 0) {
        if (ch == '\n' && last != '\\') break;
        if (ch != '\r') last = ch;
        step();
    }
    return result;
}

static int token(void)
{
    int c, previous;

    while (ch >= 0 && !failed) {
        if (name_start(ch)) {
            identifier();
            return WORD;
        }
        c = ch;
        step();
        if (isspace(c)) continue;
        if (c == '#') {
            if (directive()) return MACRO;
        } else if (c == '/' && ch == '/') {
            while (ch >= 0 && ch != '\n') step();
        } else if (c == '/' && ch == '*') {
            step();
            previous = 0;
            while (ch >= 0 && !(previous == '*' && ch == '/')) {
                previous = ch;
                step();
            }
            if (ch == '/') step();
        } else {
            if (c == '"' || c == '\'') {
                while (ch >= 0 && ch != c) {
                    if (ch == '\\') step();
                    if (ch >= 0) step();
                }
                if (ch == c) step();
            }
            return c;
        }
    }
    return -1;
}

static void scan(char *tags, char *file)
{
    char name[NAME_BYTES];
    int at = 0;
    int c, brace = 0, paren = 0, candidate = TAG_NONE, initializer = 0;

    while ((c = token()) >= 0) {
        if (c == MACRO) remember(tags, file, word, word_line);
        else if (brace) {
            if (c == '{') brace++;
            if (c == '}') brace--;
        } else if (paren) {
            if (c == '(') paren++;
            if (c == ')' && --paren == 0 && candidate) candidate = TAG_PARAMS;
        } else if (c == '{') {
            if (candidate == TAG_PARAMS && !initializer) remember(tags, file, name, at);
            brace = 1;
            candidate = TAG_NONE;
        } else if (c == '(') {
            if (candidate != TAG_NAME && candidate != TAG_ATTR) candidate = TAG_NONE;
            paren = 1;
        } else if (c == WORD) {
            if (!strcmp(word, "__attribute__")) {
                candidate = candidate == TAG_PARAMS ? TAG_ATTR : TAG_NONE;
            } else {
                strcpy(name, word);
                at = word_line;
                candidate = *name ? TAG_NAME : TAG_NONE;
            }
        } else {
            if (c == ';' || c == ',') initializer = 0;
            if (c == '=') initializer = 1;
            candidate = TAG_NONE;
        }
    }
}

/* Stage the new index beside the destination. */
static int save(char *output, char *tags)
{
    char temporary[64];
    char *base = strrchr(output, '/');
    int prefix = base ? base-output+1 : 0;
    int named = strcmp(output, "-");
    int fd = 1, at, next, n;

    if (named) {
        if (prefix > 60) return 1;
        memcpy(temporary, output, prefix);
        strcpy(temporary+prefix, ".t0");
        temporary[prefix+2] = 'a' + (getpid() & 15);
        if (!strcmp(temporary, output)) return 1;
        fd = open(temporary, O_WRONLY | O_CREAT | O_EXCL, 0644);
        if (fd < 0) return 1;
    }
    for (at = 0; at < count; ++at) {
        next = at+strlen(tags+at);
        while (at < next) {
            n = write(fd, tags+at, next-at);
            if (n <= 0) break;
            at += n;
        }
        if (at < next) break;
    }
    if (!named) return at < count;
    if (!close(fd) && at == count && !rename(temporary, output)) return 0;
    unlink(temporary);
    return 1;
}

int main(int argc, char **argv)
{
    char *output = "tags";
    char local[LOCAL_BYTES];
    char *file, *tags;
    int arg, option;

    while ((option = getopt(argc, argv, "df:")) != -1) {
        if (option == 'd') defines = 1;
        else if (option == 'f') output = optarg;
        else break;
    }
    if (option != -1 || optind == argc) {
        fputs("usage: ctags [-d] [-f tagsfile] file ...\n", stderr);
        return 2;
    }
    for (capacity = INDEX_BYTES; capacity > LOCAL_BYTES; capacity /= 2) {
        tags = malloc(capacity);
        if (tags) break;
    }
    if (capacity == LOCAL_BYTES) tags = local;
    for (arg = optind; arg < argc && !failed; ++arg) {
        file = argv[arg];
        fd = open(file, O_RDONLY);
        if (fd < 0) failed = 1;
        else {
            cursor = length = ch = 0;
            line = 1;
            step();
            scan(tags, file);
            if (close(fd)) failed = 1;
        }
    }
    if (!failed) return save(output, tags);
    fprintf(stderr, "ctags: %s: cannot index file\n", file);
    return 1;
}
