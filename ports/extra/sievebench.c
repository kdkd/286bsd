#include <stdio.h>

#define LAST_ODD 8191
#define SIEVE_BYTES 512
#define MAX_PASSES 32767
#define DEFAULT_PASSES 32

static int parse_passes(const char *text)
{
    int passes = 0;
    int digit;

    while (*text) {
        digit = *text++ - '0';
        if (digit < 0 || digit > 9 || passes > (MAX_PASSES - digit) / 10)
            return 0;
        passes = passes * 10 + digit;
    }
    return passes;
}

static int count_primes(int limit)
{
    unsigned char composite[SIEVE_BYTES];
    int i, n, k;
    int count = 1;

    for (i = 0; i < SIEVE_BYTES; i++)
        composite[i] = 0;

    /* Bit i records whether 2*i+1 is composite. */
    for (n = 3; n * n <= limit; n += 2) {
        i = n >> 1;
        if (composite[i >> 3] & (1 << (i & 7)))
            continue;
        for (k = (n * n) >> 1; k <= (limit >> 1); k += n)
            composite[k >> 3] = composite[k >> 3] | (1 << (k & 7));
    }

    for (i = 1; i <= (limit >> 1); i++)
        if (!(composite[i >> 3] & (1 << (i & 7))))
            count++;
    return count;
}

int main(int argc, char **argv)
{
    int passes = DEFAULT_PASSES;
    int i, count;
    int checksum = 0;

    if (argc == 2)
        passes = parse_passes(argv[1]);
    if (argc > 2 || !passes) {
        fputs("usage: sievebench [passes, 1 through 32767]\n", stderr);
        return 2;
    }

    for (i = 0; i < passes; i++) {
        count = count_primes(LAST_ODD - 2 * (i & 15));
        if (checksum > MAX_PASSES - count)
            checksum -= MAX_PASSES - count + 1;
        else
            checksum += count;
    }
    printf("Sieve passes %d, checksum %d\n", passes, checksum);
    return 0;
}
