#include <ctype.h>
#include <fnmatch.h>
#include <string.h>

static int fold(int ch, int flags)
{
    return flags & FNM_CASEFOLD ? tolower(ch) : ch;
}

static int bracket_byte(const char **pattern, int flags)
{
    const unsigned char *p = (const unsigned char *)*pattern;
    if (*p == '\\' && !(flags & FNM_NOESCAPE)) ++p;
    if (!*p) return 0;
    *pattern = (const char *)(p + 1);
    return *p;
}

static int named_class(const char *name, size_t length, int ch, int flags)
{
    static const struct {
        const char *name;
        int (*test)(int);
    } classes[] = {
        {"alnum", isalnum}, {"alpha", isalpha}, {"blank", isblank},
        {"cntrl", iscntrl}, {"digit", isdigit}, {"graph", isgraph},
        {"lower", islower}, {"print", isprint}, {"punct", ispunct},
        {"space", isspace}, {"upper", isupper}, {"xdigit", isxdigit}
    };
    const char *candidate;
    unsigned int i;

    for (i = 0; i < sizeof(classes) / sizeof(classes[0]); ++i) {
        candidate = classes[i].name;
        if (strlen(candidate) == length && !memcmp(candidate, name, length)) {
            if (flags & FNM_CASEFOLD)
                return classes[i].test(tolower(ch)) || classes[i].test(toupper(ch));
            return classes[i].test(ch) != 0;
        }
    }
    return -1;
}

/* Return -1 for an incomplete expression so '[' can match literally. */
static int bracket(const char **pattern, int ch, int flags)
{
    const char *p = *pattern;
    const char *end;
    int invert, matched = 0, slash = 0;
    int first, last, member;
    int folded = fold(ch, flags);

    invert = *p == '!' || *p == '^';
    if (invert) ++p;
    do {
        if (p[0] == '[' && p[1] == ':') {
            end = p + 2;
            while (*end && *end != ':' && *end != ']') ++end;
            if (*end == ':' && end[1] == ']') {
                member = named_class(p + 2, end - (p + 2), ch, flags);
                if (member < 0) return -1;
                matched |= member;
                p = end + 2;
                continue;
            }
        }
        first = bracket_byte(&p, flags);
        if (!first) return -1;
        last = first;
        if (*p == '-' && p[1] && p[1] != ']') {
            ++p;
            last = bracket_byte(&p, flags);
            if (!last) return -1;
        }
        if (first == '/' || last == '/') slash = 1;
        if (fold(first, flags) <= folded && folded <= fold(last, flags))
            matched = 1;
    } while (*p != ']');
    *pattern = p + 1;
    return !(slash && (flags & FNM_PATHNAME)) && matched != invert;
}

int fnmatch(const char *pattern, const char *string, int flags)
{
    const char *start = string;
    const char *retry_pattern = 0;
    const char *retry_string = 0;
    int token, ch, leading_dot, pathname = flags & FNM_PATHNAME;
    int member;

    for (;;) {
        token = (unsigned char)*pattern++;
        ch = (unsigned char)*string;
        leading_dot = ch == '.' && (flags & FNM_PERIOD) &&
            (string == start || (pathname && string[-1] == '/'));

        switch (token) {
        case 0:
            if (!ch || (ch == '/' && (flags & FNM_LEADING_DIR))) return 0;
            break;
        case '*':
            if (leading_dot) break;
            while (*pattern == '*') ++pattern;
            /* A later star can absorb any remaining bytes of this component. */
            retry_pattern = pattern;
            retry_string = string;
            continue;
        case '?':
        case '[':
            if (!ch || leading_dot || (pathname && ch == '/')) break;
            if (token == '[') {
                member = bracket(&pattern, ch, flags);
                if (member == 0 || (member < 0 && ch != '[')) break;
            }
            ++string;
            continue;
        case '\\':
            if (!(flags & FNM_NOESCAPE) && *pattern)
                token = (unsigned char)*pattern++;
            goto literal;
        default:
literal:
            if (fold(token, flags) != fold(ch, flags)) break;
            if (pathname && ch == '/') retry_pattern = 0;
            ++string;
            continue;
        }
        if (!retry_pattern || !*retry_string ||
            (pathname && *retry_string == '/')) return FNM_NOMATCH;
        pattern = retry_pattern;
        string = ++retry_string;
    }
}
