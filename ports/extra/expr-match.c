#include <string.h>
#include <unistd.h>

#define GROUP_OPEN 0
#define GROUP_CLOSE 1
#define TEXT_OPEN 2
#define TEXT_CLOSE 3
#define MATCH_STEPS 4096

static int hit;
static int steps;

static char *atom(char *p, int byte)
{
    int low, high, inverted, found = 0;

    low = *p++;
    if (low == 92) {
        low = *p++;
        if (!low || (low >= '1' && low <= '9') || strchr("{+?|", low))
            return 0;
    } else if (low == '[') {
        inverted = *p == '^';
        p += inverted;
        do {
            if (!*p) return 0;
            if (*p == '[' && p[1] && strchr(":.=", p[1])) return 0;
            low = *p++;
            high = low;
            if (*p == '-' && p[1] && p[1] != ']') {
                high = p[1];
                p += 2;
                if (high < low) return 0;
            }
            if (byte >= low && byte <= high) found = 1;
        } while (*p != ']');
        hit = found != inverted;
        return p + 1;
    } else if (low == '.') {
        hit = 1;
        return p;
    }
    hit = byte == low;
    return p;
}

static int prepare(char *pattern, int *marks)
{
    char *p = pattern, *next;
    int depth = 0, repeats = 0;

    marks[GROUP_OPEN] = -1;
    marks[GROUP_CLOSE] = -1;
    while (*p) {
        if (*p == 92 && p[1] == '(') {
            if (marks[GROUP_OPEN] < 0) marks[GROUP_OPEN] = p - pattern;
            depth++;
            p += 2;
            continue;
        }
        if (*p == 92 && p[1] == ')') {
            if (!depth) return 0;
            depth--;
            if (!depth && marks[GROUP_CLOSE] < 0) marks[GROUP_CLOSE] = p - pattern;
            p += 2;
            if (*p == '*') return 0;
            continue;
        }
        next = atom(p, 0);
        if (!next) return 0;
        p = next;
        if (*p == '*') {
            if (++repeats > 10 || p[1] == '*') return 0;
            p++;
        }
    }
    return !depth;
}

/* Try a repeated byte atom from longest to shortest within a fixed budget. */
static char *match(char *pattern, char *text, int *marks, int offset, int start)
{
    char *p = pattern + offset, *s = text + start;
    char *next, *end, *result;

    while (*p) {
        if (--steps < 0) return 0;
        if (*p == 92 && (p[1] == '(' || p[1] == ')')) {
            if (p - pattern == marks[GROUP_OPEN]) marks[TEXT_OPEN] = s - text;
            if (p - pattern == marks[GROUP_CLOSE]) marks[TEXT_CLOSE] = s - text;
            p += 2;
            continue;
        }
        if (*p == '$' && !p[1]) {
            if (*s) return 0;
            return s;
        }
        next = atom(p, (unsigned char)*s);
        if (*next == '*') {
            end = s;
            while (*end && hit) {
                end++;
                atom(p, (unsigned char)*end);
            }
            for (;;) {
                result = match(pattern, text, marks, next - pattern + 1, end - text);
                if (result || steps < 0 || end == s) return result;
                end--;
            }
        }
        if (!*s || !hit) return 0;
        p = next;
        s++;
    }
    return s;
}

int main(int argc, char **argv)
{
    int marks[4], result[2];
    char *text, *pattern, *end;

    if (argc != 3) return 2;
    text = argv[1];
    pattern = argv[2];
    if (*pattern == '^') pattern++;
    if (!prepare(pattern, marks)) return 2;
    steps = MATCH_STEPS;
    end = match(pattern, text, marks, 0, 0);
    if (steps < 0) return 2;
    if (marks[GROUP_OPEN] < 0) {
        result[0] = -1;
        result[1] = end ? end - text : 0;
    } else {
        result[0] = end ? marks[TEXT_OPEN] : 0;
        result[1] = end ? marks[TEXT_CLOSE] - marks[TEXT_OPEN] : 0;
    }
    return write(STDOUT_FILENO, (char *)result, sizeof result) == sizeof result ? 0 : 2;
}
