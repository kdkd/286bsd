#include <limits.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define SLEEP_CHUNK 300
#define TICK_MS 10

static int parse_delay(const char *text, int *milliseconds)
{
    int seconds = 0, ticks = 0, scale = 10, round_up = 0;
    int digit, digits = 0;

    while (*text >= '0' && *text <= '9') {
        digit = *text++ - '0';
        if (seconds > (INT_MAX - digit) / 10) return -1;
        seconds = 10 * seconds + digit;
        digits = 1;
    }
    if (*text == '.') {
        ++text;
        while (*text >= '0' && *text <= '9') {
            digit = *text++ - '0';
            if (scale) {
                ticks += scale * digit;
                scale /= 10;
            } else if (digit) {
                round_up = 1;
            }
            digits = 1;
        }
    }
    if (!digits || *text) return -1;
    *milliseconds = (ticks + round_up) * TICK_MS;
    return seconds;
}

static int timer_error(void)
{
    fputs("sleep: timer unavailable\n", stderr);
    return 1;
}

int main(int argc, char **argv)
{
    int seconds = -1, milliseconds, operand = 1;

    if (argc == 3 && !strcmp(argv[1], "--")) operand = 2;
    if (argc == operand + 1) seconds = parse_delay(argv[operand], &milliseconds);
    if (seconds < 0) {
        fputs("usage: sleep seconds (0-32767 whole seconds, fractions accepted)\n", stderr);
        return 1;
    }
    while (seconds > SLEEP_CHUNK) {
        if (sleep(SLEEP_CHUNK)) return timer_error();
        seconds -= SLEEP_CHUNK;
    }
    if (seconds && sleep(seconds)) return timer_error();
    /* Allow for the partial PIT tick when each wait begins. */
    if ((seconds || milliseconds) && poll(0, 0, milliseconds + TICK_MS) < 0)
        return timer_error();
    return 0;
}
