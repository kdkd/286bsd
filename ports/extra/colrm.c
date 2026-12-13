/* FreeBSD 2.2.8 colrm column rules. The original and its notice are in
   /usr/src/freebsd-2.2.8/usr.bin/colrm/colrm.c. */
#include <string.h>
#include <unistd.h>

#define TAB 8
enum { PARTS = 4, BASE = 1000 };

/* Base 1000 leaves room for decimal conversion in a 16-bit int. */
static int parse_column(char *text, int *column)
{
    int part, carry, value;

    if (*text == '+') text++;
    while (*text) {
        carry = *text++ - '0';
        if (carry < 0 || carry > 9) return 1;
        for (part = 0; part < PARTS; part++) {
            value = column[part] * 10 + carry;
            column[part] = value % BASE;
            carry = value / BASE;
        }
        if (carry) return 1;
    }
    for (part = 0; part < PARTS; part++)
        if (column[part]) return 0;
    return 1;
}

static int compare(int *left, int *right)
{
    int part, delta;

    for (part = PARTS - 1; part >= 0; part--) {
        delta = left[part] - right[part];
        if (delta) return delta;
    }
    return 0;
}

static void move_column(int ch, int *column)
{
    int part, advance, value;

    if (ch == '\n') {
        memset(column, 0, PARTS * sizeof(int));
    } else if (ch == '\b') {
        part = 0;
        while (part < PARTS && !column[part]) part++;
        if (part == PARTS) return;
        column[part]--;
        while (part) column[--part] = BASE - 1;
    } else {
        advance = ch == '\t' ? TAB - (column[0] & (TAB - 1)) : 1;
        for (part = 0; part < PARTS; part++) {
            value = column[part] + advance;
            if (value < BASE) {
                column[part] = value;
                return;
            }
            column[part] = value - BASE;
            advance = 1;
        }
    }
}

static int emit(char *data, int length)
{
    int n;
    while (length) {
        n = write(1, data, length);
        if (n < 1) return 1;
        data += n;
        length -= n;
    }
    return 0;
}

static int usage(void)
{
    char *message = "usage: colrm [start [stop]]\r\n";
    write(2, message, strlen(message));
    return 1;
}

int main(int argc, char **argv)
{
    int start[PARTS];
    int stop[PARTS];
    int column[PARTS];
    char data[256];
    int arg = 1, operands, n, i, kept;

    if (arg < argc && !strcmp(argv[arg], "--")) arg++;
    operands = argc - arg;
    if (operands > 2) return usage();
    memset(start, 0, sizeof(start));
    memset(stop, 0, sizeof(stop));
    memset(column, 0, sizeof(column));
    if (operands && parse_column(argv[arg], start)) return usage();
    if (operands == 2 && (parse_column(argv[arg + 1], stop) || compare(stop, start) < 0))
        return usage();

    while ((n = read(0, data, sizeof(data))) > 0) {
        if (operands) {
            kept = 0;
            for (i = 0; i < n; i++) {
                move_column(data[i], column);
                if (compare(column, start) < 0 || (operands == 2 && compare(column, stop) > 0))
                    data[kept++] = data[i];
            }
            n = kept;
        }
        if (emit(data, n)) return 1;
    }
    return n < 0;
}
