/* Integer sequences adapted from FreeBSD 2.2.8 jot.
   Original and notice: /usr/src/freebsd-2.2.8/usr.bin/jot/jot.c. */
#include <stdio.h>
#include <string.h>

int digits(int n)
{
    if (n <= -10) digits(n / 10);
    putchar('0' - n % 10);
    return 0;
}

int number(char *text, int maximum, int *result)
{
    int negative = 0;
    int value = 0;
    int digit;

    if (*text == '-') negative = 1;
    if (*text == '-' || *text == '+') text++;
    if (!*text) return 1;
    while (*text) {
        digit = *text++ - '0';
        if (digit < 0 || digit > 9 || value > (maximum - digit) / 10) return 1;
        value = value * 10 + digit;
    }
    if (negative) value = -value;
    *result = value;
    return 0;
}

static int endpoint(char *text, int *result)
{
    if (!number(text, 16000, result)) return 0;
    if (!text[0] || text[1]) return 1;
    *result = text[0] & 255;
    return 0;
}

enum { FIELD_START, FIELD_END, FIELD_WIDTH, FIELD_TYPE, FIELD_ZERO };

static int parse_format(char *format, int *field)
{
    int i = 0, width, left;

    field[FIELD_START] = -1;
    while (format[i]) {
        if (format[i++] != '%') continue;
        if (format[i] == '%') {
            i++;
            continue;
        }
        if (field[FIELD_START] >= 0) return 1;
        field[FIELD_START] = i - 1;
        left = format[i] == '-';
        if (left) i++;
        field[FIELD_ZERO] = format[i] == '0';
        width = 0;
        while (format[i] >= '0' && format[i] <= '9') {
            width = width * 10 + format[i++] - '0';
            if (width > 255) return 1;
        }
        if (!format[i] || !strchr("diuoxXc", format[i])) return 1;
        field[FIELD_WIDTH] = left ? -width : width;
        field[FIELD_TYPE] = format[i++];
        field[FIELD_END] = i;
    }
    if (field[FIELD_START] < 0) {
        field[FIELD_START] = i;
        field[FIELD_WIDTH] = 0;
        field[FIELD_TYPE] = 'd';
        field[FIELD_ZERO] = 0;
    }
    return 0;
}

static void print_field(int value, int *field)
{
    int type = field[FIELD_TYPE];
    int width = field[FIELD_WIDTH];
    int zero = field[FIELD_ZERO] && width > 0;
    int bits = value & 0xffff;

    if (type == 'c') printf("%*c", width, value);
    else if (type == 'u') {
        if (zero) printf("%0*u", width, bits);
        else printf("%*u", width, bits);
    } else if (type == 'o') {
        if (zero) printf("%0*o", width, bits);
        else printf("%*o", width, bits);
    } else if (type == 'x') {
        if (zero) printf("%0*x", width, bits);
        else printf("%*x", width, bits);
    } else if (type == 'X') {
        if (zero) printf("%0*X", width, bits);
        else printf("%*X", width, bits);
    } else if (zero) printf("%0*d", width, value);
    else printf("%*d", width, value);
}

static void print_format(char *format, int value, int *field)
{
    int i = 0;

    while (format[i]) {
        if (i == field[FIELD_START]) {
            print_field(value, field);
            i = field[FIELD_END];
        } else {
            if (format[i] == '%') i++;
            putchar(format[i++]);
        }
    }
    if (i == field[FIELD_START]) print_field(value, field);
}

int usage(void)
{
    fputs("usage: jot [-cn] [-b word] [-s sep] [-w format]\n", stderr);
    fputs("           [count [start [end [step]]]]\n", stderr);
    return 1;
}

int main(int argc, char **argv)
{
    int count = 100;
    int value = 1;
    int end, step = 1;
    int index = 1, no_final = 0;
    int remaining, delta, limit, flag;
    char *option;
    char *separator = "\n";
    char *word = 0;
    char *format = 0;
    int field[5];

    while (index < argc && argv[index][0] == '-') {
        option = argv[index++];
        if (!strcmp(option, "--")) break;
        flag = option[1];
        if (flag == 'n' && !option[2]) no_final = 1;
        else if (flag == 'c' && !option[2]) {
            word = 0;
            format = "%c";
        } else {
            if (flag != 's' && flag != 'b' && flag != 'w') return usage();
            option = option + 2;
            if (!*option) {
                if (index == argc) return usage();
                option = argv[index++];
            }
            if (flag == 's') separator = option;
            else if (flag == 'b') {
                word = option;
                format = 0;
            } else {
                word = 0;
                format = option;
            }
        }
    }
    if (format && parse_format(format, field)) return usage();

    remaining = argc - index;
    if (remaining > 4) return usage();
    if (remaining > 0 && number(argv[index], 32767, &count)) return usage();
    if (count < 1) return usage();
    if (remaining > 1 && endpoint(argv[index + 1], &value)) return usage();
    if (remaining > 2) {
        if (endpoint(argv[index + 2], &end)) return usage();
        delta = end - value;
        if (remaining == 4) {
            if (number(argv[index + 3], 32000, &step)) return usage();
        } else if (count == 1) step = 0;
        else {
            if (delta % (count - 1)) return usage();
            step = delta / (count - 1);
        }
        if (step) {
            if ((step < 0 && delta > 0) || (step > 0 && delta < 0)) return usage();
            limit = delta / step + 1;
            if (count > limit) count = limit;
        }
    }
    if (step > 0 && count > (16000 - value) / step + 1) return usage();
    if (step < 0 && count > (value + 16000) / -step + 1) return usage();

    while (count > 0) {
        if (word) fputs(word, stdout);
        else if (format) print_format(format, value, field);
        else if (value < 0) {
            putchar('-');
            digits(value);
        } else digits(-value);
        count--;
        if (count) {
            fputs(separator, stdout);
            value = value + step;
        }
    }
    if (!no_final) putchar('\n');
    return 0;
}
