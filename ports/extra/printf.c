/* Format scanning from FreeBSD 2.2.8 usr.bin/printf/printf.c.
   Original and notice: /usr/src/freebsd-2.2.8/usr.bin/printf/printf.c. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int number_error;

static int invalid_number(void)
{
    number_error = 1;
    write(2, "printf: invalid number\r\n", 24);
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
        putchar(byte);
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

static int print_escaped(char *value, int width, int left)
{
    /* The native argument list holds at most 160 bytes. Decoding shrinks it. */
    unsigned char bytes[160];
    int index = 0, size = 0, stop = 0, c;

    while ((c = value[index++] & 255) != 0) {
        if (c == '\\') c = escape(value, &index, 1);
        if (c < 0) {
            stop = 1;
            break;
        }
        bytes[size++] = c;
    }
    width -= size;
    if (!left) padding(width, ' ');
    for (index = 0; index < size; index++) putchar(bytes[index]);
    if (left) padding(width, ' ');
    return stop;
}

int main(int argc, char **argv)
{
    char *format;
    char *value;
    char digits[6];
    int i = 0, arg = 2, first = 2, c, n, base, width, left, fill, sign, size, decimal;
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
            putchar(escape(format, &i, 0));
            continue;
        }
        if (c != '%') {
            putchar(c);
            continue;
        }
        c = format[i++];
        if (c == '%') {
            putchar('%');
            continue;
        }
        left = c == '-';
        if (left) c = format[i++];
        fill = !left && c == '0' ? '0' : ' ';
        width = 0;
        while (c >= '0' && c <= '9') {
            width = width * 10 + c - '0';
            if (width > 255) return 1;
            c = format[i++];
        }
        value = "";
        if (arg < argc) value = argv[arg++];
        if (c == 'b') {
            if (print_escaped(value, width, left)) return number_error;
            continue;
        } else if (c == 's') {
            size = strlen(value);
            width -= size;
            if (!left) padding(width, ' ');
            fputs(value, stdout);
        } else if (c == 'c') {
            width--;
            if (!left) padding(width, ' ');
            if (value[0]) putchar(value[0]);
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
            width -= size + sign;
            if (!left && fill == ' ') padding(width, fill);
            if (sign) putchar('-');
            if (fill == '0') padding(width, fill);
            while (size) putchar(digits[--size]);
        }
        if (left) padding(width, ' ');
    }
}
