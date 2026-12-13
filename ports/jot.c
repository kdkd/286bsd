/* Integer sequences and random data adapted from FreeBSD 2.2.8 jot.
   Original and notice: /usr/src/freebsd-2.2.8/usr.bin/jot/jot.c. */
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

static int random_state; /* Zero selects sequential output. */
static int random_floor, random_width, random_limit;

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
    int digits = field[FIELD_ZERO] && width > 0 ? width : 1;

    if (type == 'c') printf("%*c", width, value);
    else if (type == 'u') printf("%*.*u", width, digits, value);
    else if (type == 'o') printf("%*.*o", width, digits, value);
    else if (type == 'x') printf("%*.*x", width, digits, value);
    else if (type == 'X') printf("%*.*X", width, digits, value);
    else {
        if (digits > 1 && value < 0) digits--;
        printf("%*.*d", width, digits, value);
    }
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

static int seed_random(int first, int last, char *seed)
{
    int now[4];
    int state;

    if (seed) {
        if (number(seed, 32767, &state) || state < 0) return 1;
    } else {
        state = getpid() & 32767;
        if (gettimeofday(now, 0) == 0)
            state = (state ^ now[0] ^ now[2]) & 32767;
    }
    random_state = state ? state : 32767;
    random_floor = first < last ? first : last;
    random_width = (first < last ? last - first : first - last) + 1;
    /* Discard the incomplete final bucket before taking the remainder. */
    random_limit = 32767 - 32767 % random_width;
    return 0;
}

static int draw(void)
{
    int value;

    do {
        /* The 15-bit xorshift visits every nonzero state once per period. */
        random_state = random_state ^ ((random_state & 1023) << 5);
        random_state = random_state ^ (random_state >> 7);
        random_state = random_state ^ ((random_state & 2047) << 4);
        value = random_state - 1;
    } while (value >= random_limit);
    return random_floor + value % random_width;
}

int usage(void)
{
    fputs("usage: jot [-cnr] [-b word] [-s sep] [-w format]\n", stderr);
    fputs("           [count [start [end [step or seed]]]]\n", stderr);
    return 1;
}

int main(int argc, char **argv)
{
    int count = 100;
    int value = 1;
    int end = 100, step = 1;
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
        else if (flag == 'r' && !option[2]) random_state = 1;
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
    if (remaining > 2 && endpoint(argv[index + 2], &end)) return usage();
    if (random_state) {
        if (seed_random(value, end, remaining == 4 ? argv[index + 3] : 0)) return usage();
        step = 0;
    } else if (remaining > 2) {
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
        if (random_state) value = draw();
        if (word) fputs(word, stdout);
        else if (format) print_format(format, value, field);
        else printf("%d", value);
        count--;
        if (count) {
            fputs(separator, stdout);
            value = value + step;
        }
    }
    if (!no_final) putchar('\n');
    return 0;
}
