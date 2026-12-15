/* Format scanning from FreeBSD 2.2.8 usr.bin/printf/printf.c.
   Original and notice: /usr/src/freebsd-2.2.8/usr.bin/printf/printf.c. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifdef ASHPRTF
#include "output.h"
#endif

static int number_error;

static void print_byte(int byte)
{
#ifdef ASHPRTF
    out1c(byte);
#else
    putchar(byte);
#endif
}

static int invalid_number(void)
{
    number_error = 1;
#ifdef ASHPRTF
    out2str("printf: invalid number\n");
#else
    write(2, "printf: invalid number\r\n", 24);
#endif
    return 0;
}

static int number_argument(char *word, int decimal)
{
    int i = 0, negative = 0, high = 0, low = 0, base = 10, digit, c;
    if (!word[0]) return 0;
    if (word[0] == '\'' || word[0] == '"') return word[1] & 255;
    if (word[0] == '-' || word[0] == '+') {
        negative = word[0] == '-';
        i++;
    }
    if (word[i] == '0') {
        base = 8;
        if ((word[i + 1] | 32) == 'x') {
            base = 16;
            i += 2;
        }
    }
    if (!word[i]) return invalid_number();
    while ((c = word[i++]) != 0) {
        if (c >= '0' && c <= '9') digit = c - '0';
        else {
            digit = (c | 32) - 'a' + 10;
            if (digit < 10) return invalid_number();
        }
        if (digit >= base) return invalid_number();
        low = low * base + digit;
        high = high * base + (low >> 8);
        low &= 255;
        if (high > 255) return invalid_number();
    }
    if (decimal && high >= 128 && (!negative || high != 128 || low)) return invalid_number();
    if (negative) {
        high = -high;
        if (low) high--;
        low = (256 - low) & 255;
    }
    high &= 255;
    if (high > 127) high -= 256;
    return high * 256 + low;
}

static int field_size(char *format, int *index, char *argument)
{
    int size = 0, at = *index, c = format[at];

    if (c == '*') {
        *index = at + 1;
        return number_argument(argument, 1);
    }
    while (c >= '0' && c <= '9') {
        size = size * 10 + c - '0';
        if (size > 255) return size;
        c = format[++at];
    }
    *index = at;
    return size;
}

/* Divide two bytes separately to format the full unsigned 16-bit range. */
static int number(int value, int base, int letter, char *digits)
{
    int high, low, digit, count = 0;
    do {
        high = (value >> 8) & 255;
        low = (high % base) * 256 + (value & 255);
        value = (high / base) * 256 + low / base;
        digit = low % base;
        digits[count++] = digit < 10 ? '0' + digit : letter + digit - 10;
    } while (value);
    return count;
}

static void padding(int count, int byte)
{
    while (count > 0) {
        print_byte(byte);
        count--;
    }
}

static int escape(char *text, int *position, int argument)
{
    int index = *position;
    int c = text[index] & 255;
    int value = 0, count = 0;
    if (!c) return '\\';
    if (argument && c == 'c') return -1;
    if (argument && c == '0') c = text[++index];
    if (c >= '0' && c <= '7') {
        while (count < 3 && c >= '0' && c <= '7') {
            value = (value << 3) + c - '0';
            c = text[++index];
            count++;
        }
        *position = index;
        return value & 255;
    }
    if (index != *position) {
        *position = index;
        return 0;
    }
    if (c == 'a') c = 7;
    else if (c == 'b') c = 8;
    else if (c == 'f') c = 12;
    else if (c == 'n') c = 10;
    else if (c == 'r') c = 13;
    else if (c == 't') c = 9;
    else if (c == 'v') c = 11;
    *position = index + 1;
    return c;
}

static int print_escaped(char *value, int width, int left, int precision)
{
    int index = 0, size = 0, stop = 0, c;

    /* Measure decoded width and find any stop escape before writing. */
    while ((c = value[index++] & 255) != 0) {
        if (c == '\\') c = escape(value, &index, 1);
        if (c < 0) {
            stop = 1;
            break;
        }
        size++;
    }
    if (precision >= 0 && size > precision) size = precision;
    width -= size;
    if (!left) padding(width, ' ');
    index = 0;
    while (size--) {
        c = value[index++] & 255;
        if (c == '\\') c = escape(value, &index, 1);
        print_byte(c);
    }
    if (left) padding(width, ' ');
    return stop;
}

#ifdef ASHPRTF
int printfcmd(int argc, char **argv)
#else
int main(int argc, char **argv)
#endif
{
    char *format;
    char *value;
    char digits[6];
    int i = 0, arg = 2, first = 2, c, n, base, width, left, fill, sign, size, decimal;
    int precision, zeroes;
    number_error = 0;
    if (argc < 2) return 1;
    format = argv[1];
    for (;;) {
        c = format[i++];
        if (!c) {
            if (arg >= argc || arg == first) return number_error;
            first = arg;
            i = 0;
            continue;
        }
        if (c == '\\') {
            print_byte(escape(format, &i, 0));
            continue;
        }
        if (c != '%') {
            print_byte(c);
            continue;
        }
        c = format[i++];
        if (c == '%') {
            print_byte('%');
            continue;
        }
        left = c == '-';
        if (left) c = format[i++];
        fill = !left && c == '0' ? '0' : ' ';
        i--;
        value = "";
        if (format[i] == '*' && arg < argc) value = argv[arg++];
        width = field_size(format, &i, value);
        if (width < -255 || width > 255) return 1;
        if (width < 0) {
            left = 1;
            width = -width;
        }
        precision = -1;
        if (format[i] == '.') {
            i++;
            value = "";
            if (format[i] == '*' && arg < argc) value = argv[arg++];
            precision = field_size(format, &i, value);
            if (precision > 255) return 1;
        }
        c = format[i++];
        value = "";
        if (arg < argc) value = argv[arg++];
        if (c == 'b') {
            if (print_escaped(value, width, left, precision)) return number_error;
            continue;
        } else if (c == 's') {
            size = strlen(value);
            if (precision >= 0 && size > precision) size = precision;
            width -= size;
            if (!left) padding(width, ' ');
#ifdef ASHPRTF
            while (size--) print_byte(*value++);
#else
            fwrite(value, 1, size, stdout);
#endif
        } else if (c == 'c') {
            width--;
            if (!left) padding(width, ' ');
            if (value[0]) print_byte(value[0]);
        } else {
            decimal = c == 'd' || c == 'i';
            base = 10;
            if (c == 'o') base = 8;
            else if (c == 'x' || c == 'X') base = 16;
            else if (!decimal && c != 'u') return 1;
            n = number_argument(value, decimal);
            sign = decimal && n < 0;
            if (sign && n != -32768) n = -n;
            size = number(n, base, c == 'X' ? 'A' : 'a', digits);
            if (!n && !precision) size = 0;
            zeroes = precision > size ? precision - size : 0;
            width -= size + sign + zeroes;
            if (precision >= 0 || left) fill = ' ';
            if (!left && fill == ' ') padding(width, ' ');
            if (sign) print_byte('-');
            if (fill == '0') padding(width, fill);
            padding(zeroes, '0');
            while (size) print_byte(digits[--size]);
        }
        if (left) padding(width, ' ');
    }
}
