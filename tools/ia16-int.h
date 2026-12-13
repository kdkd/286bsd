#ifndef IA16_INT_H
#define IA16_INT_H

#include <stdint.h>

/* GCC IA-16 stores integers in little-endian order. */
union ia16_integer {
    unsigned long long wide;
    uint32_t narrow;
    uint16_t words[4];
};

/* Multiply by a small base, add a digit, and return the overflow word. */
static inline uint16_t integer_digit(union ia16_integer *number,
    unsigned words, unsigned base, unsigned digit)
{
    uint32_t carry = digit;
    unsigned i;

    for (i = 0; i < words; ++i) {
        carry += (uint32_t)number->words[i] * base;
        number->words[i] = (uint16_t)carry;
        carry >>= 16;
    }
    return (uint16_t)carry;
}

static inline void integer_negate(union ia16_integer *number, unsigned words)
{
    uint32_t carry = 1;
    unsigned i;

    for (i = 0; i < words; ++i) {
        carry += (uint16_t)~number->words[i];
        number->words[i] = (uint16_t)carry;
        carry >>= 16;
    }
}

#endif
