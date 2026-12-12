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

int usage(void)
{
    fputs("usage: jot [-n] [-b word] [-s sep] [count [start [end [step]]]]\n", stderr);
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

    while (index < argc && argv[index][0] == '-') {
        option = argv[index++];
        if (!strcmp(option, "--")) break;
        flag = option[1];
        if (flag == 'n' && !option[2]) no_final = 1;
        else {
            if (flag != 's' && flag != 'b') return usage();
            option = option + 2;
            if (!*option) {
                if (index == argc) return usage();
                option = argv[index++];
            }
            if (flag == 's') separator = option;
            else word = option;
        }
    }

    remaining = argc - index;
    if (remaining > 4) return usage();
    if (remaining > 0 && number(argv[index], 32767, &count)) return usage();
    if (count < 1) return usage();
    if (remaining > 1 && number(argv[index + 1], 16000, &value)) return usage();
    if (remaining > 2) {
        if (number(argv[index + 2], 16000, &end)) return usage();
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
