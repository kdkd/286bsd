#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

static int state = 1;
static int echo_input;
static int after_cr;
static int errors;

static int draw(int bound)
{
    state = (state * 25173 + 13849) & 32767;
    return (state >> 3) % bound;
}

static int range_value(char *text)
{
    int val = 0, ch;

    while ((ch = *text++)) {
        if (ch < '0' || ch > '9') return 0;
        val = val * 10 + ch - '0';
        if (val > 181) return 0;
    }
    return val;
}

/* Return -1 for quit or EOF, and -2 for a malformed answer. */
static int read_answer(void)
{
    int val = 0, kind = 0, trailing = 0, ch;

    for (;;) {
        ch = getchar();
        if (ch < 0) {
            if (!kind) return -1;
            break;
        }
        if (after_cr) {
            after_cr = 0;
            if (ch == '\n') continue;
        }
        if (ch == '\r') {
            after_cr = 1;
            break;
        }
        if (ch == '\n') break;
        if (echo_input && ch >= ' ' && ch <= '~') putchar(ch);
        if (ch == ' ' || ch == '\t') {
            if (kind) trailing = 1;
            continue;
        }
        if (!kind && (ch == 'q' || ch == 'Q')) {
            kind = 2;
            continue;
        }
        if (kind > 1 || trailing || ch < '0' || ch > '9' ||
            val > 3276 || (val == 3276 && ch > '7')) {
            kind = 3;
            continue;
        }
        kind = 1;
        val = val * 10 + ch - '0';
    }
    if (echo_input) putchar('\n');
    if (kind == 2) return -1;
    if (kind != 1) return -2;
    return val;
}

static int ask(int op, int left, int right)
{
    int want, given;

    if (op == '-') {
        want = left;
        left += right;
    } else if (op == '/') {
        if (!right) right = 1;
        want = left;
        left *= right;
    } else if (op == 'x') want = left * right;
    else want = left + right;

    for (;;) {
        printf("%d %c %d = ", left, op, right);
        given = read_answer();
        if (given == -1) return -1;
        if (given == want) return 0;
        if (given == -2) puts("Enter a number or q.");
        else {
            if (errors < 32767) errors++;
            puts("Try again.");
        }
    }
}

int main(int argc, char **argv)
{
    char *ops = "+-";
    int range = 10, op, count, rounds = 0;
    int stamp[4];

    while ((op = getopt(argc, argv, "o:r:")) != -1) {
        if (op == 'o') ops = optarg;
        else if (op == 'r') range = range_value(optarg);
        else return 1;
    }
    count = strlen(ops);
    if (optind != argc || !count || !range) {
        puts("usage: arithmetic [-o +-x/] [-r 1..181]");
        return 1;
    }
    for (op = 0; op < count; op++) {
        if (!strchr("+-x/", ops[op])) {
            puts("arithmetic: choose operations from +-x/");
            return 1;
        }
    }
    if (gettimeofday(stamp, 0) == 0) state = (stamp[0] ^ stamp[1] ^ getpid()) & 32767;
    echo_input = isatty(0);
    puts("Arithmetic. Type q to finish.");
    while (rounds < 32767) {
        op = ops[draw(count)];
        if (ask(op, draw(range + 1), draw(range + 1)) < 0) break;
        rounds++;
        if (rounds % 20 == 0) printf("%d correct, %d wrong\n", rounds, errors);
    }
    printf("%d correct, %d wrong\n", rounds, errors);
    return 0;
}
