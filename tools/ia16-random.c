#include <stdint.h>
#include <stdlib.h>

static uint32_t rand_state = 1;

void srand(unsigned int seed)
{
    rand_state = seed;
}

int rand(void)
{
    rand_state = rand_state * UINT32_C(1103515245) + UINT32_C(12345);
    return (int)((rand_state >> 16) & 32767);
}

/* A 31-word additive generator with taps three words apart. */
#define STATE_WORDS 31

static uint32_t words[STATE_WORDS];
static unsigned front, rear;
static int seeded;

static long advance(void)
{
    uint32_t value = words[front] + words[rear];

    words[front] = value;
    if (++front == STATE_WORDS) front = 0;
    if (++rear == STATE_WORDS) rear = 0;
    return (long)(value >> 1);
}

void srandom(unsigned long seed)
{
    unsigned i;
    int32_t value = seed % UINT32_C(2147483647);

    if (!value) value = 1;
    words[0] = value;
    for (i = 1; i < STATE_WORDS; i++) {
        /* Schrage's calculation keeps both products within signed 32 bits. */
        value = 16807L * (value % 127773L) - 2836L * (value / 127773L);
        if (value < 0) value += INT32_C(2147483647);
        words[i] = value;
    }
    front = 3;
    rear = 0;
    for (i = 0; i < 10 * STATE_WORDS; i++) advance();
    seeded = 1;
}

long random(void)
{
    if (!seeded) srandom(1);
    return advance();
}
