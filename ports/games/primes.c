#include <ctype.h>
#include <stdio.h>

#define SIEVE_BYTES 256
#define SIEVE_SPAN (8 * SIEVE_BYTES)

/* Parse endpoints through 65536 without overflowing a signed 16-bit int. */
static int read_bound(const char *text, int *bound)
{
    int high = 0, low = 0, value;
    int ch = text ? (unsigned char)*text++ : getchar();

    while (!text && isspace(ch)) ch = getchar();
    if (!text && ch == EOF) return -1;
    if (ch == '+') ch = text ? (unsigned char)*text++ : getchar();
    if (!isdigit(ch)) return 1;

    do {
        value = low * 10 + ch - '0';
        low = value & 255;
        high = high * 10 + (value >> 8);
        if (high > 256 || (high == 256 && low)) return 1;
        ch = text ? (unsigned char)*text++ : getchar();
    } while (isdigit(ch));

    if (text ? ch != 0 : ch != EOF && !isspace(ch)) return 1;
    bound[0] = low;
    bound[1] = high;
    return 0;
}

static int is_prime(int number)
{
    int divisor;

    for (divisor = 3; divisor * divisor <= number; divisor += 2)
        if (number % divisor == 0) return 0;
    return 1;
}

/* Index i represents 2*i+1. Each sieve pass uses only 256 bytes. */
static int print_primes(int first, int last)
{
    unsigned char composite[SIEVE_BYTES];
    int end, p, square, offset, i, span, index, written;

    while (first <= last) {
        span = last - first;
        if (span >= SIEVE_SPAN) span = SIEVE_SPAN - 1;
        end = first + span;

        for (i = 0; i < SIEVE_BYTES; i++) composite[i] = 0;
        for (p = 3; p <= 255; p += 2) {
            square = (p + 1) * (p >> 1);
            if (square > end) break;
            if (!is_prime(p)) continue;
            offset = square - first;
            if (offset < 0) {
                offset = (first - square) % p;
                if (offset) offset = p - offset;
            }
            for (i = offset; i <= span; i += p)
                composite[i >> 3] = composite[i >> 3] | (1 << (i & 7));
        }

        for (i = 0; i <= span; i++) {
            if (composite[i >> 3] & (1 << (i & 7))) continue;
            index = first + i;
            if (index < 500) written = printf("%d\n", index * 2 + 1);
            else written = printf("%d%03d\n", index / 500, (index % 500) * 2 + 1);
            if (written < 0) return 1;
        }
        if (end == last) break;
        first = end + 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    int start[2], stop[2] = {0, 256};
    int first, last, status;
    const char *initial = 0;

    if (argc > 1) initial = argv[1];
    status = read_bound(initial, start);
    if (status < 0) return 0;
    if (argc > 3 || status ||
        (argc == 3 && read_bound(argv[2], stop)) || start[1] > stop[1] ||
        (start[1] == stop[1] && start[0] > stop[0])) {
        fputs("usage: primes [start [stop]], bounds 0 to 65536\n", stderr);
        return 1;
    }
    if (start[0] == stop[0] && start[1] == stop[1]) return 0;
    if (!start[1] && start[0] <= 2 && (stop[1] || stop[0] > 2))
        if (puts("2") < 0) return 1;

    first = (start[1] << 7) | (start[0] >> 1);
    if (first < 1) first = 1;
    last = stop[1] == 256 ? 32767 : ((stop[1] << 7) | (stop[0] >> 1)) - 1;
    return print_primes(first, last);
}
