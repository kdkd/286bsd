#include <float.h>
#include <stdio.h>
#include <string.h>

#include "number.h"

/* The historic database uses decimal coefficients and e notation. */
double unit_number(const char *text)
{
    const char *p = text;
    double value = 0;
    int negative = *p == '-', fraction = 0, scale = 0;

    if (*p == '+' || *p == '-') p++;
    for (; *p; p++) {
        if (*p == '.' && !fraction) {
            fraction = 1;
        } else if (*p >= '0' && *p <= '9') {
            if (value < 1e15) {
                value = value * 10.0 + (*p - '0');
                scale -= fraction;
            } else if (!fraction) {
                scale++;
            }
        } else {
            break;
        }
    }
    if (*p == 'e' || *p == 'E') {
        int down = *++p == '-', exponent = 0;

        if (*p == '+' || *p == '-') p++;
        for (; *p >= '0' && *p <= '9'; p++)
            if (exponent < 1000) exponent = exponent * 10 + *p - '0';
        scale += down ? -exponent : exponent;
    }
    if (*p) return 0;
    while (value > 0 && scale > 0) {
        if (value > DBL_MAX / 10.0) return 0;
        value *= 10.0;
        scale--;
    }
    while (value > 0 && scale < 0) {
        value /= 10.0;
        scale++;
    }
    return negative ? -value : value;
}

/* Render the eight significant digits used by the original %.8g output. */
void unit_number_text(char *text, double value)
{
    char digits[9];
    char *p = text;
    unsigned long rounded;
    int exponent = 0, length = 8, i;

    if (value != value) {
        strcpy(text, "nan");
        return;
    }
    if (value < 0) {
        *p++ = '-';
        value = -value;
    }
    if (value > DBL_MAX) {
        strcpy(p, "inf");
        return;
    }
    if (value == 0) {
        strcpy(text, "0");
        return;
    }
    while (value >= 10.0) {
        value /= 10.0;
        exponent++;
    }
    while (value < 1.0) {
        value *= 10.0;
        exponent--;
    }
    rounded = (unsigned long)(value * 10000000.0 + 0.5);
    if (rounded == 100000000UL) {
        rounded = 10000000UL;
        exponent++;
    }
    snprintf(digits, sizeof digits, "%08lu", rounded);
    while (length > 1 && digits[length - 1] == '0') length--;
    if (exponent < -4 || exponent >= 8) {
        *p++ = digits[0];
        if (length > 1) {
            *p++ = '.';
            memcpy(p, digits + 1, length - 1);
            p += length - 1;
        }
        snprintf(p, UNIT_NUMBER_BYTES - (p - text), "e%c%02d",
            exponent < 0 ? '-' : '+', exponent < 0 ? -exponent : exponent);
        return;
    }
    if (exponent < 0) {
        *p++ = '0';
        *p++ = '.';
        for (i = exponent + 1; i < 0; i++) *p++ = '0';
        memcpy(p, digits, length);
        p += length;
    } else {
        for (i = 0; i < length || i <= exponent; i++) {
            if (i == exponent + 1) *p++ = '.';
            *p++ = i < length ? digits[i] : '0';
        }
    }
    *p = 0;
}
