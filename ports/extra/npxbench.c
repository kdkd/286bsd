#include <stdio.h>
#include <string.h>
#include <sys/npx.h>
#include <unistd.h>

#ifndef ATINFO_NPX_SQRT
#define ATINFO_NPX_SQRT 0xfffe
#endif

static int integer_sqrt(int value)
{
    int root = 0, bit = 128, trial;

    while (bit) {
        trial = root + bit;
        if (trial <= value / trial) root = trial;
        bit = bit >> 1;
    }
    return root;
}

static int sample_count(const char *s)
{
    int count = 0, digit;

    while (*s) {
        digit = *s++ - '0';
        if (digit < 0 || digit > 9 || count > (8192 - digit) / 10) return 0;
        count = count * 10 + digit;
    }
    return count;
}

int main(int argc, char **argv)
{
    int operand[1] = {0};
    int arg = 1, count = 4096, software = 0, i, root, sum = 0;

    if (argc > arg && !strcmp(argv[arg], "-s")) {
        software = 1;
        arg++;
    }
    if (argc > arg) {
        count = sample_count(argv[arg]);
        arg++;
    }
    if (argc != arg || count == 0) {
        fputs("usage: npxbench [-s] [count]\n", stderr);
        return 2;
    }

    for (i = 0; i < count; i++) {
        if (!software) {
            root = atinfo(ATINFO_NPX_SQRT, operand, sizeof(operand));
            if (root < 0) software = 1;
        }
        if (software) root = integer_sqrt(operand[0]);
        if (sum > 32767 - root) sum = sum - (32767 - root) - 1;
        else sum += root;
        if (operand[0] >= 24577) operand[0] = operand[0] - 24577;
        else operand[0] = operand[0] + 8191;
    }
    printf("%s: %d roots, checksum %d\n", software ? "software" : "x87", count, sum);
    return 0;
}
