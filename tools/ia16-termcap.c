#include <fcntl.h>
#include <limits.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termcap.h>
#include <unistd.h>

enum terminal_type { TERMINAL_UNKNOWN, TERMINAL_DUMB, TERMINAL_ANSI };

static const struct capability {
    char name[2];
    char *value;
} ansi_strings[] = {
    {{'b', 'l'}, "\007"},
    {{'c', 'd'}, "\033[J"},
    {{'c', 'e'}, "\033[K"},
    {{'c', 'l'}, "\033[H\033[2J"},
    {{'c', 'm'}, "\033[%i%d;%dH"},
    {{'d', 'o'}, "\033[B"},
    {{'h', 'o'}, "\033[H"},
    {{'k', 'd'}, "\033[B"},
    {{'k', 'l'}, "\033[D"},
    {{'k', 'r'}, "\033[C"},
    {{'k', 'u'}, "\033[A"},
    {{'l', 'e'}, "\b"},
    {{'m', 'd'}, "\033[1m"},
    {{'m', 'e'}, "\033[0m"},
    {{'m', 'r'}, "\033[7m"},
    {{'n', 'd'}, "\033[C"},
    {{'s', 'e'}, "\033[0m"},
    {{'s', 'o'}, "\033[7m"},
    {{'u', 'e'}, "\033[0m"},
    {{'u', 'p'}, "\033[A"},
    {{'u', 's'}, "\033[4m"},
};

char PC;
char *BC;
char *UP;
short ospeed;

static enum terminal_type terminal;
static char cursor[64];

static int capability_is(const char *id, const char *name)
{
    return id && id[0] == name[0] && id[1] == name[1];
}

static enum terminal_type terminal_type(const char *name)
{
    if (!name) return TERMINAL_UNKNOWN;
    if (!strcmp(name, "dumb")) return TERMINAL_DUMB;
    if (!strcmp(name, "ansi") || !strcmp(name, "cons25") ||
        !strcmp(name, "vt100") || !strcmp(name, "vt102") ||
        !strcmp(name, "vt220") || !strcmp(name, "linux") ||
        !strcmp(name, "xterm") || !strncmp(name, "xterm-", 6))
        return TERMINAL_ANSI;
    return TERMINAL_UNKNOWN;
}

static void termcap_entry(char *entry)
{
    const unsigned char *value;
    unsigned int i;

    if (terminal == TERMINAL_DUMB) {
        strcpy(entry, "dumb:co#80:li#25:");
        return;
    }
    strcpy(entry, "ansi:am:bs:ms:co#80:li#25:");
    entry += strlen(entry);
    for (i = 0; i < sizeof(ansi_strings) / sizeof(ansi_strings[0]); i++) {
        *entry++ = ansi_strings[i].name[0];
        *entry++ = ansi_strings[i].name[1];
        *entry++ = '=';
        value = (const unsigned char *)ansi_strings[i].value;
        while (*value) {
            if (*value < ' ') {
                *entry++ = '^';
                *entry++ = *value++ + '@';
            } else {
                *entry++ = *value++;
            }
        }
        *entry++ = ':';
    }
    *entry = 0;
}

int tgetent(char *entry, const char *name)
{
    terminal = terminal_type(name);
    PC = 0;
    ospeed = 0;
    BC = tgetstr("le", 0);
    UP = tgetstr("up", 0);
    if (entry) {
        *entry = 0;
        if (terminal != TERMINAL_UNKNOWN) termcap_entry(entry);
    }
    return terminal != TERMINAL_UNKNOWN;
}

int tgetflag(const char *id)
{
    return terminal == TERMINAL_ANSI && (capability_is(id, "am") ||
        capability_is(id, "bs") || capability_is(id, "ms"));
}

int tgetnum(const char *id)
{
    struct winsize size;
    int columns, fd, result;
    unsigned int dimension;

    if (terminal == TERMINAL_UNKNOWN) return -1;
    columns = capability_is(id, "co");
    if (!columns && !capability_is(id, "li")) return -1;
    result = ioctl(1, TIOCGWINSZ, &size);
    if (result) {
        fd = open("/dev/tty", O_RDONLY);
        if (fd >= 0) {
            result = ioctl(fd, TIOCGWINSZ, &size);
            close(fd);
        }
    }
    if (!result) {
        dimension = columns ? size.ws_col : size.ws_row;
        if (dimension > 0 && dimension <= INT_MAX) return dimension;
    }
    return columns ? 80 : 25;
}

char *tgetstr(const char *id, char **area)
{
    char *value;
    unsigned int i;

    if (terminal != TERMINAL_ANSI) return 0;
    for (i = 0; i < sizeof(ansi_strings) / sizeof(ansi_strings[0]); i++) {
        if (!capability_is(id, ansi_strings[i].name)) continue;
        value = ansi_strings[i].value;
        if (area && *area) {
            value = *area;
            strcpy(value, ansi_strings[i].value);
            *area += strlen(value) + 1;
        }
        return value;
    }
    return 0;
}

static char *append_number(char *out, char *end, unsigned int number, int width)
{
    char digits[3 * sizeof(number)];
    int count = 0;

    do {
        digits[count++] = '0' + number % 10;
        number /= 10;
    } while (number || count < width);
    if (end - out < count) return 0;
    while (count) *out++ = digits[--count];
    return out;
}

char *tgoto(const char *format, int column, int row)
{
    char *out = cursor;
    char *end = cursor + sizeof(cursor) - 1;
    int fields = 0, value, swap, op;

    if (!format || row < 0 || column < 0) return 0;
    while (*format) {
        op = (unsigned char)*format++;
        if (op != '%') {
            if (out == end) return 0;
            *out++ = op;
            continue;
        }
        op = (unsigned char)*format++;
        switch (op) {
        case '%':
            if (out == end) return 0;
            *out++ = '%';
            break;
        case 'i':
            if (row == INT_MAX || column == INT_MAX) return 0;
            row++;
            column++;
            break;
        case 'r':
            swap = row;
            row = column;
            column = swap;
            break;
        case 'd':
        case '2':
        case '3':
            if (fields == 2) return 0;
            value = fields++ ? column : row;
            out = append_number(out, end, value, op == 'd' ? 1 : op - '0');
            if (!out) return 0;
            break;
        default:
            return 0;
        }
    }
    *out = 0;
    return cursor;
}

int tputs(const char *text, int lines, int (*put)(int))
{
    (void)lines;
    if (!text || !put) return -1;
    while (*text) {
        if (put((unsigned char)*text++) < 0) return -1;
    }
    return 0;
}
