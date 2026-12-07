#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define MAX_DIGITS 33
#define LINE_BYTES 72
#define BAD_NUMBER "number: invalid number or over 33 digits\n"

static int single_line;
static int skip_lf;

static char *word_at(char *words, int index)
{
    while (index > 0) {
        words = &words[strlen(words) + 1];
        index--;
    }
    return words;
}

static char *small_word(int n)
{
    if (n < 10) return word_at("zero\000one\000two\000three\000four\000five\000six\000seven\000eight\000nine", n);
    return word_at("ten\000eleven\000twelve\000thirteen\000fourteen\000fifteen\000sixteen\000seventeen\000eighteen\000nineteen", n - 10);
}

static char *scale_word(int n)
{
    return word_at("\000thousand\000million\000billion\000trillion\000quadrillion\000quintillion\000sextillion\000septillion\000octillion\000nonillion\000decillion", n);
}

static void emit_group(int value)
{
    int tail = value % 100;

    if (value >= 100) {
        fputs(small_word(value / 100), stdout);
        fputs(" hundred", stdout);
        if (tail) putchar(' ');
    }
    if (tail >= 20) {
        fputs(word_at("twenty\000thirty\000forty\000fifty\000sixty\000seventy\000eighty\000ninety", tail / 10 - 2), stdout);
        tail %= 10;
        if (tail) putchar('-');
    }
    if (tail) fputs(small_word(tail), stdout);
}

static int emit_units(char *digits, int length)
{
    int width = length % 3, i, value, wrote = 0;

    if (!width) width = 3;
    while (length > 0) {
        value = 0;
        for (i = 0; i < width; i++) value = value * 10 + *digits++ - '0';
        length -= width;
        width = 3;
        if (value) {
            if (single_line && wrote) putchar(' ');
            emit_group(value);
            if (length) {
                putchar(' ');
                fputs(scale_word(length / 3), stdout);
            }
            if (!single_line) puts(".");
            wrote = 1;
        }
    }
    return wrote;
}

static void emit_fraction(int length)
{
    if (single_line) putchar(' ');
    if (length == 1) puts("tenths.");
    else if (length == 2) puts("hundredths.");
    else {
        if (length % 3 == 1) fputs("ten-", stdout);
        if (length % 3 == 2) fputs("hundred-", stdout);
        fputs(scale_word(length / 3), stdout);
        puts("ths.");
    }
}

static int convert(char *text, int separated)
{
    char *fraction;
    int whole = 0, decimals = 0, negative, wrote, i;

    while (*text == ' ' || *text == '\t') text++;
    negative = *text == '-';
    if (negative || *text == '+') text++;
    while (text[whole] >= '0' && text[whole] <= '9') whole++;
    fraction = &text[whole];
    if (*fraction == '.') {
        fraction++;
        while (fraction[decimals] >= '0' && fraction[decimals] <= '9') decimals++;
    }
    if (fraction[decimals] || (!whole && !decimals) || whole > MAX_DIGITS || decimals > MAX_DIGITS)
        return 1;

    if (separated) puts("...");
    if (negative) {
        if (single_line) fputs("minus ", stdout);
        else puts("minus");
    }
    wrote = emit_units(text, whole);
    for (i = 0; i < decimals; i++) {
        if (fraction[i] != '0') {
            if (wrote) {
                if (single_line) fputs(" and ", stdout);
                else puts("and");
            }
            emit_units(fraction, decimals);
            emit_fraction(decimals);
            return 0;
        }
    }
    if (!wrote) {
        if (single_line) puts("zero");
        else puts("zero.");
    }
    else if (single_line) putchar('\n');
    return 0;
}

static int read_line(char *line)
{
    int used = 0, ch;

    for (;;) {
        ch = getchar();
        if (skip_lf) {
            skip_lf = 0;
            if (ch == '\n') continue;
        }
        if (ch < 0 && !used) return 0;
        if (ch < 0 || ch == '\n') break;
        if (ch == '\r') {
            skip_lf = 1;
            break;
        }
        if (!ch || used == LINE_BYTES - 1) return -1;
        line[used] = ch;
        used++;
    }
    line[used] = 0;
    return 1;
}

static int invalid(char *message)
{
    write(2, message, strlen(message));
    return 1;
}

int main(int argc, char **argv)
{
    char line[LINE_BYTES];
    int option, i, result, separated = 0;

    while ((option = getopt(argc, argv, "l")) != -1) {
        if (option != 'l') return invalid("usage: number [-l] [NUMBER ...]\n");
        single_line = 1;
    }
    if (optind < argc) {
        for (i = optind; i < argc; i++) {
            if (convert(argv[i], separated))
                return invalid(BAD_NUMBER);
            separated = 1;
        }
        return 0;
    }
    while ((result = read_line(line)) > 0) {
        if (convert(line, separated))
            return invalid(BAD_NUMBER);
        separated = 1;
    }
    if (result < 0) return invalid("number: invalid input line\n");
    return 0;
}
