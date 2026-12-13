#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ia16-int.h"

enum scan_length {
    SCAN_INT, SCAN_CHAR, SCAN_SHORT, SCAN_LONG, SCAN_QUAD, SCAN_SIZE
};

static int scan_space(int c)
{
    return c == ' ' || (c >= '\t' && c <= '\r');
}

static unsigned scan_digit(int c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    c |= 0x20;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return 16;
}

static size_t scan_number(const char *input, size_t width, unsigned base,
    unsigned words, union ia16_integer *number)
{
    size_t count = 0, digits;
    unsigned digit;
    int negative = input[0] == '-';

    if (negative || input[0] == '+')
        count++;
    if (count == width)
        return 0;
    if (input[count] == '0' && (base == 0 || base == 16) &&
        width - count >= 2 && (input[count + 1] | 0x20) == 'x') {
        base = 16;
        count += 2;
    }
    if (base == 0)
        base = input[count] == '0' ? 8 : 10;

    digits = count;
    while (count < width && (digit = scan_digit(input[count])) < base) {
        integer_digit(number, words, base, digit);
        count++;
    }
    if (negative)
        integer_negate(number, words);
    return count == digits ? 0 : count;
}

static const char *scan_set(const char *fmt, unsigned char *set)
{
    unsigned first, last;

    memset(set, 0, 32);
    do {
        if (!*fmt)
            return NULL;
        first = last = (unsigned char)*fmt++;
        if (fmt[0] == '-' && fmt[1] && fmt[1] != ']' &&
            (unsigned char)fmt[1] >= first) {
            last = (unsigned char)fmt[1];
            fmt += 2;
        }
        while (first <= last) {
            set[first / 8] |= 1U << (first % 8);
            first++;
        }
    } while (*fmt != ']');
    return fmt + 1;
}

int vsscanf(const char *input, const char *format, va_list args)
{
    const size_t max_width = (size_t)-1;
    size_t position = 0;
    int assigned = 0, converted = 0;

    while (*format) {
        enum scan_length length = SCAN_INT;
        size_t width = 0, count = 0;
        int spec = *format++;
        int suppress;

        if (scan_space(spec)) {
            while (scan_space(input[position]))
                position++;
            continue;
        }
        if (spec != '%' || *format == '%') {
            if (spec == '%') {
                format++;
                while (scan_space(input[position]))
                    position++;
            }
            if (!input[position])
                goto input_failure;
            if (input[position] != spec)
                break;
            position++;
            continue;
        }
        suppress = *format == '*';
        if (suppress)
            format++;
        while (*format >= '0' && *format <= '9') {
            unsigned digit = *format++ - '0';

            if (width > max_width / 10 ||
                (width == max_width / 10 && digit > max_width % 10))
                width = max_width;
            else
                width = width * 10 + digit;
        }
        if (*format == 'h') {
            format++;
            length = SCAN_SHORT;
            if (*format == 'h') {
                format++;
                length = SCAN_CHAR;
            }
        } else if (*format == 'l') {
            format++;
            length = SCAN_LONG;
            if (*format == 'l') {
                format++;
                length = SCAN_QUAD;
            }
        } else if (*format == 'z') {
            format++;
            length = SCAN_SIZE;
        }
        spec = *format++;
        if (!width)
            width = spec == 'c' ? 1 : max_width;

        if (spec == 'c' || spec == 's' || spec == '[') {
            unsigned char set[32];
            int invert = 0;

            if (length != SCAN_INT)
                break;
            if (spec == 's') {
                while (scan_space(input[position]))
                    position++;
            }
            if (spec == '[') {
                invert = *format == '^';
                if (invert)
                    format++;
                format = scan_set(format, set);
                if (!format)
                    break;
            }
            if (!input[position])
                goto input_failure;
            while (count < width && input[position + count]) {
                unsigned c = (unsigned char)input[position + count];

                if (spec == 's' && scan_space(c))
                    break;
                if (spec == '[' &&
                    !!(set[c / 8] & (1U << (c % 8))) == invert)
                    break;
                count++;
            }
            if (!count)
                break;
            if (!suppress) {
                char *dest = va_arg(args, char *);

                memcpy(dest, input + position, count);
                if (spec != 'c')
                    dest[count] = '\0';
            }
        } else {
            union ia16_integer number = {0};
            unsigned base;

            if (spec == 'n') {
                number.narrow = position;
            } else {
                switch (spec) {
                case 'i': base = 0; break;
                case 'd': case 'u': base = 10; break;
                case 'o': base = 8; break;
                case 'x': case 'X': case 'p': base = 16; break;
                default: return assigned;
                }
                if (spec == 'p' && length != SCAN_INT)
                    break;
                while (scan_space(input[position]))
                    position++;
                if (!input[position])
                    goto input_failure;
                count = scan_number(input + position, width, base,
                    length == SCAN_QUAD ? 4 : 2, &number);
                if (!count)
                    break;
            }
            if (!suppress) {
                uint32_t value = number.narrow;

                if (spec == 'p') {
                    *va_arg(args, void **) = (void *)(uintptr_t)value;
                } else if (spec == 'd' || spec == 'i' || spec == 'n') {
                    switch (length) {
                    case SCAN_CHAR: *va_arg(args, signed char *) = value; break;
                    case SCAN_SHORT: *va_arg(args, short *) = value; break;
                    case SCAN_LONG: *va_arg(args, long *) = value; break;
                    case SCAN_QUAD: *va_arg(args, long long *) = number.wide; break;
                    case SCAN_SIZE: *va_arg(args, ssize_t *) = value; break;
                    case SCAN_INT: *va_arg(args, int *) = value; break;
                    }
                } else {
                    switch (length) {
                    case SCAN_CHAR: *va_arg(args, unsigned char *) = value; break;
                    case SCAN_SHORT: *va_arg(args, unsigned short *) = value; break;
                    case SCAN_LONG: *va_arg(args, unsigned long *) = value; break;
                    case SCAN_QUAD: *va_arg(args, unsigned long long *) = number.wide; break;
                    case SCAN_SIZE: *va_arg(args, size_t *) = value; break;
                    case SCAN_INT: *va_arg(args, unsigned int *) = value; break;
                    }
                }
            }
        }
        if (spec != 'n') {
            position += count;
            converted = 1;
            assigned += !suppress;
        }
    }
    return assigned;

input_failure:
    return converted ? assigned : EOF;
}

int sscanf(const char *input, const char *format, ...)
{
    va_list args;
    int result;

    va_start(args, format);
    result = vsscanf(input, format, args);
    va_end(args);
    return result;
}
