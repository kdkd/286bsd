#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
#ifndef __286BSD__
#include <time.h>
#endif

#define MAX_FRAMES 3600

static int segments[10] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};

static int clock_time(int *seconds, int *minutes, int *hours)
{
#ifdef __286BSD__
    unsigned char now[7];

    if (rtcget(now)) return 1;
    *seconds = now[0];
    *minutes = now[1];
    *hours = now[2];
#else
    time_t epoch = time(NULL);
    struct tm *now = gmtime(&epoch);

    if (!now) return 1;
    *seconds = now->tm_sec;
    *minutes = now->tm_min;
    *hours = now->tm_hour;
#endif
    return 0;
}

static void draw_digit(char *target, int digit, int row)
{
    int mask = segments[digit];
    int cell, left, right, horizontal;
    char bar = ' ';

    for (cell = 0; cell < 6; cell++) target[cell] = ' ';
    if (row == 1 || row == 3) {
        left = row == 1 ? 32 : 16;
        right = row == 1 ? 2 : 4;
        if (mask & left) target[0] = '|';
        if (mask & right) target[4] = '|';
    } else {
        horizontal = row == 0 ? 1 : (row == 2 ? 64 : 8);
        if (mask & horizontal) bar = '-';
        target[1] = bar;
        target[2] = bar;
        target[3] = bar;
    }
}

static int draw_clock(int hours, int minutes, int seconds)
{
    int digits[6], row, i, column;
    char line[44];

    digits[0] = hours / 10;
    digits[1] = hours % 10;
    digits[2] = minutes / 10;
    digits[3] = minutes % 10;
    digits[4] = seconds / 10;
    digits[5] = seconds % 10;
    if (fputs("\033[H", stdout) < 0) return 1;
    for (row = 0; row < 5; row++) {
        column = 0;
        for (i = 0; i < 6; i++) {
            if (i == 2 || i == 4) {
                line[column++] = row == 1 || row == 3 ? 'o' : ' ';
                line[column++] = ' ';
            }
            draw_digit(line + column, digits[i], row);
            column += 6;
        }
        line[column - 1] = '\n';
        line[column] = 0;
        if (fputs(line, stdout) < 0) return 1;
    }
    return fputs("UTC\n", stdout) < 0;
}

static int frame_count(char *word)
{
    int ch, count = 0;

    while (*word) {
        ch = *word++ - '0';
        if (ch < 0 || ch > 9 || count > MAX_FRAMES / 10) return 0;
        count = count * 10 + ch;
        if (count > MAX_FRAMES) return 0;
    }
    return count;
}

int main(int argc, char **argv)
{
    int seconds, minutes, hours, count, interactive;
    char *terminal = getenv("TERM");

    interactive = isatty(1) && (!terminal || strcmp(terminal, "dumb"));
    count = interactive ? -1 : 1;
    if (argc > 2 || (argc == 2 && !(count = frame_count(argv[1])))) {
        fputs("usage: clock [SECONDS]\r\n", stderr);
        return 2;
    }
    if (interactive && fputs("\033[2J", stdout) < 0) return 1;
    while (count) {
        if (clock_time(&seconds, &minutes, &hours)) {
            fputs("clock: cannot read the time\r\n", stderr);
            return 1;
        }
        if (interactive) {
            if (draw_clock(hours, minutes, seconds)) return 1;
        } else if (printf("%02d:%02d:%02d UTC\n", hours, minutes, seconds) < 0)
            return 1;
        if (count > 0) count--;
        if (count) sleep(1);
    }
    return 0;
}
