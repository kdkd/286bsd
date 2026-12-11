#include <limits.h>
#include <locale.h>
#include <stdlib.h>
#include <string.h>

static char c_locale[] = "C";

static int is_c_locale(const char *name)
{
    return !strcmp(name, c_locale) || !strcmp(name, "POSIX");
}

static int environment_is_c(int category)
{
    static const char *const categories[] = {
        "LC_COLLATE", "LC_CTYPE", "LC_MONETARY", "LC_NUMERIC",
        "LC_TIME", "LC_MESSAGES"
    };
    const char *name = getenv("LC_ALL");
    const char *fallback;
    int first, last;

    if (name && *name)
        return is_c_locale(name);
    fallback = getenv("LANG");
    if (!fallback || !*fallback)
        fallback = c_locale;
    first = category == LC_ALL ? LC_COLLATE : category;
    last = category == LC_ALL ? LC_MESSAGES : category;
    for (; first <= last; ++first) {
        name = getenv(categories[first - LC_COLLATE]);
        if (!is_c_locale(name && *name ? name : fallback))
            return 0;
    }
    return 1;
}

char *setlocale(int category, const char *name)
{
    if (category < LC_ALL || category > LC_MESSAGES)
        return NULL;
    if (!name)
        return c_locale;
    if (*name ? is_c_locale(name) : environment_is_c(category))
        return c_locale;
    return NULL;
}

struct lconv *localeconv(void)
{
    static char decimal[] = ".";
    static char empty[] = "";
    static struct lconv settings = {
        decimal, empty, empty, empty, empty, empty, empty, empty, empty, empty,
        CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX,
        CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX
    };
    return &settings;
}

int strcoll(const char *left, const char *right)
{
    return strcmp(left, right);
}

size_t strxfrm(char *dest, const char *source, size_t capacity)
{
    size_t length = strlen(source);

    if (capacity)
        memcpy(dest, source, length < capacity ? length + 1 : capacity);
    return length;
}
