#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include "ia16-int.h"

static int digit_value(unsigned char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    ch |= 0x20;
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 10;
    return 36;
}

static unsigned long long parse_integer(const char *text, char **end,
    int base, int signed_result)
{
    union ia16_integer number = {0};
    const char *first = text;
    const char *digits;
    int digit, negative, overflow = 0;

    if (end) *end = (char *)text;
    if (base != 0 && (base < 2 || base > 36)) {
        errno = EINVAL;
        return 0;
    }
    while (*text == ' ' || (*text >= '\t' && *text <= '\r')) ++text;
    negative = *text == '-';
    if (negative || *text == '+') ++text;
    if ((base == 0 || base == 16) && text[0] == '0' &&
        (text[1] | 0x20) == 'x' && digit_value(text[2]) < 16) {
        base = 16;
        text += 2;
    }
    if (base == 0) base = *text == '0' ? 8 : 10;

    digits = text;
    while ((digit = digit_value(*text)) < base) {
        ++text;
        if (!overflow) overflow = integer_digit(&number, 4, base, digit) != 0;
    }
    if (end) *end = (char *)(text == digits ? first : text);
    if (signed_result && number.words[3] >= 0x8000) {
        if (!negative || number.words[3] != 0x8000 ||
            (number.words[0] | number.words[1] | number.words[2]))
            overflow = 1;
    }
    if (overflow) {
        errno = ERANGE;
        if (!signed_result) return ULLONG_MAX;
        return negative ? (unsigned long long)LLONG_MIN : LLONG_MAX;
    }
    if (negative) integer_negate(&number, 4);
    return number.wide;
}

long long strtoll(const char *text, char **end, int base)
{
    return (long long)parse_integer(text, end, base, 1);
}

unsigned long long strtoull(const char *text, char **end, int base)
{
    return parse_integer(text, end, base, 0);
}

long long atoll(const char *text)
{
    return strtoll(text, NULL, 10);
}

long long llabs(long long value)
{
    union ia16_integer number;

    number.wide = (unsigned long long)value;
    if (number.words[3] & 0x8000) integer_negate(&number, 4);
    return (long long)number.wide;
}
