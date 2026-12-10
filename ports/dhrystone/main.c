/* SPDX-License-Identifier: BSD-2-Clause */
#include <stdio.h>
#include "dhry.h"

#ifdef __ia16__
typedef unsigned long score_t;
#define DEFAULT_RUNS 30000
#define MAX_RUNS 32000
#else
typedef unsigned long long score_t;
#define DEFAULT_RUNS 200000000
#define MAX_RUNS 1000000000
#endif

static int run_count(const char *text)
{
    int value = 0;

    for (; *text; text++) {
        int digit = *text - '0';

        if (digit < 0 || digit > 9 || value > (MAX_RUNS - digit) / 10)
            return 0;
        value = value * 10 + digit;
    }
    return value;
}

static void print_value(const char *label, score_t value)
{
    char digits[3 * sizeof(value) + 1];
    char *next = digits + sizeof(digits) - 1;

    *next = 0;
    do {
        *--next = '0' + value % 10;
        value /= 10;
    } while (value);
    fputs(label, stdout);
    puts(next);
}

int main(int argc, char **argv)
{
    int runs = argc < 2 ? DEFAULT_RUNS : run_count(argv[1]);
    unsigned long milliseconds;

    if (argc > 2 || runs == 0) {
        fputs("usage: dhrystone [iterations]\n", stderr);
        return 2;
    }
    if (dhry(runs, &milliseconds)) {
        fputs("Dhrystone 2.1 failed\n", stderr);
        return 1;
    }

    puts("Dhrystone 2.1 (C), validation passed");
    print_value("Iterations: ", runs);
    print_value("Elapsed ms: ", milliseconds);
    if (milliseconds >= 2000)
        print_value("Dhrystones/second: ", (score_t)runs * 1000 / milliseconds);
    else
        puts("Use at least two seconds of measurement for a rate.");
    return 0;
}
