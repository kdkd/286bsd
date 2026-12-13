#include <ctype.h>
#include <float.h>
#include <stdio.h>
#include <string.h>

#include "port.h"

float lua_strnumber(const char *text, char **end)
{
    const char *p = text;
    float value = 0;
    int negative, fractional = 0, scale = 0, digits = 0;

    while (isspace((unsigned char)*p))
        p++;
    negative = *p == '-';
    if (*p == '-' || *p == '+')
        p++;
    while (isdigit((unsigned char)*p) || (*p == '.' && !fractional)) {
        if (*p == '.') {
            fractional = 1;
        } else {
            digits++;
            if (value < 10000000.0f) {
                value = value * 10.0f + (*p - '0');
                scale -= fractional;
            } else if (!fractional) {
                scale++;
            }
        }
        p++;
    }
    if (!digits) {
        if (end)
            *end = (char *)text;
        return 0;
    }
    if (*p == 'e' || *p == 'E') {
        const char *exponent = p + 1;
        int shift = 0, subtract = *exponent == '-';

        if (*exponent == '-' || *exponent == '+')
            exponent++;
        if (isdigit((unsigned char)*exponent)) {
            do {
                if (shift < 100)
                    shift = shift * 10 + *exponent - '0';
                exponent++;
            } while (isdigit((unsigned char)*exponent));
            p = exponent;
            scale += subtract ? -shift : shift;
        }
    }
    if (end)
        *end = (char *)p;
    while (scale > 0 && value > 0) {
        if (value > FLT_MAX / 10.0f) {
            value = __builtin_inff();
            break;
        }
        value *= 10.0f;
        scale--;
    }
    while (scale < 0 && value > 0) {
        value /= 10.0f;
        scale++;
    }
    return negative ? -value : value;
}

void lua_number_text(char *text, float value)
{
    char digits[7];
    unsigned long significant;
    int exponent = 0, length, i;

    if (value != value) {
        strcpy(text, "nan");
        return;
    }
    if (value < 0) {
        *text++ = '-';
        value = -value;
    }
    if (value > FLT_MAX) {
        strcpy(text, "inf");
        return;
    }
    if (value == 0) {
        strcpy(text, "0");
        return;
    }
    while (value >= 10.0f) {
        value /= 10.0f;
        exponent++;
    }
    while (value < 1.0f) {
        value *= 10.0f;
        exponent--;
    }
    significant = (unsigned long)(value * 100000.0f + 0.5f);
    if (significant == 1000000) {
        significant = 100000;
        exponent++;
    }
    snprintf(digits, sizeof digits, "%06lu", significant);
    length = 6;
    while (length > 1 && digits[length - 1] == '0')
        length--;
    digits[length] = 0;
    if (exponent < -4 || exponent >= 6) {
        *text++ = digits[0];
        if (length > 1) {
            *text++ = '.';
            memcpy(text, digits + 1, length - 1);
            text += length - 1;
        }
        snprintf(text, 5, "e%c%02d", exponent < 0 ? '-' : '+',
            exponent < 0 ? -exponent : exponent);
        return;
    }
    if (exponent < 0) {
        *text++ = '0';
        *text++ = '.';
        for (i = exponent + 1; i < 0; i++)
            *text++ = '0';
        strcpy(text, digits);
        return;
    }
    for (i = 0; i < length || i <= exponent; i++) {
        if (i == exponent + 1)
            *text++ = '.';
        *text++ = i < length ? digits[i] : '0';
    }
    *text = 0;
}
