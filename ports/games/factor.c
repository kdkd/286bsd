#include <ctype.h>
#include <stdio.h>

/* Four base-256 digits keep the arithmetic within a signed 16-bit int. */
static int append_digit(int *number, int c)
{
    int i, carry;

    if (c < '0' || c > '9') return 1;
    carry = c - '0';
    for (i = 0; i < 4; i++) {
        carry = carry + number[i] * 10;
        number[i] = carry & 255;
        carry = carry >> 8;
    }
    return carry;
}

static int read_number(int *number)
{
    int c = getchar();

    while (c != EOF && isspace(c)) c = getchar();
    if (c == EOF) return 0;
    if (c == '+') c = getchar();
    if (c < '0' || c > '9') return -1;
    while (c != EOF && !isspace(c)) {
        if (append_digit(number, c)) return -1;
        c = getchar();
    }
    return 1;
}

/* Divide by a two-byte divisor. Larger remainders return a nonzero flag. */
static int divide(int *number, int high, int low, int *quotient)
{
    int i, bit, digit, result, top = 0, bottom = 0;

    for (i = 3; i >= 0; i--) {
        digit = number[i];
        result = 0;
        for (bit = 128; bit; bit = bit >> 1) {
            bottom = bottom << 1;
            if (digit & bit) bottom++;
            top = (top << 1) + (bottom >> 8);
            bottom = bottom & 255;
            if (top > high || (top == high && bottom >= low)) {
                bottom = bottom - low;
                top = top - high;
                if (bottom < 0) {
                    bottom = bottom + 256;
                    top--;
                }
                result = result | bit;
            }
        }
        quotient[i] = result;
    }
    if (top) return 256;
    return bottom;
}

static int is_byte(int *number)
{
    return !number[3] && !number[2] && !number[1];
}

static void print_number(int *number)
{
    int copy[4];
    char digits[10];
    int i, length = 0;

    for (i = 0; i < 4; i++) copy[i] = number[i];
    while (!is_byte(copy) || copy[0]) {
        digits[length] = '0' + divide(copy, 0, 10, copy);
        length++;
    }
    if (!length) putchar('0');
    while (length) putchar(digits[--length]);
}

static void factor(int *number)
{
    int divisor[4], quotient[4];
    int remainder, i, step = 1;

    divisor[0] = 2;
    divisor[1] = 0;
    divisor[2] = 0;
    divisor[3] = 0;
    print_number(number);
    putchar(':');
    if (is_byte(number) && number[0] == 1) {
        putchar(' ');
        putchar('1');
    } else {
        while ((!is_byte(number) || number[0] > 1) && divisor[1] < 256) {
            remainder = divide(number, divisor[1], divisor[0], quotient);
            /* A quotient smaller than the divisor puts it past the square root. */
            if (!quotient[3] && !quotient[2] && (quotient[1] < divisor[1] ||
                (quotient[1] == divisor[1] && quotient[0] < divisor[0]))) break;
            if (!remainder) {
                putchar(' ');
                print_number(divisor);
                for (i = 0; i < 4; i++) number[i] = quotient[i];
            } else {
                divisor[0] = divisor[0] + step;
                divisor[1] = divisor[1] + (divisor[0] >> 8);
                divisor[0] = divisor[0] & 255;
                step = 2;
            }
        }
        if (!is_byte(number) || number[0] > 1) {
            putchar(' ');
            print_number(number);
        }
    }
    putchar('\n');
}

static int invalid_number(void)
{
    fputs("factor: expected a decimal integer from 0 to 4294967295\n", stderr);
    return 1;
}

int main(int argc, char **argv)
{
    int number[4];
    int arg = 1, i, status;
    char *text;

    while (1) {
        for (i = 0; i < 4; i++) number[i] = 0;
        if (argc == 1) {
            status = read_number(number);
            if (status < 0) return invalid_number();
            if (!status) return 0;
        } else {
            if (arg == argc) return 0;
            text = argv[arg++];
            if (*text == '+') text++;
            if (!*text) return invalid_number();
            while (*text) {
                if (append_digit(number, *text++)) return invalid_number();
            }
        }
        if (is_byte(number) && !number[0]) return 0;
        factor(number);
    }
}
