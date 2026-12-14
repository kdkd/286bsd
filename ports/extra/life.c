#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define WIDTH 32
#define HEIGHT 16
#define GRID_BYTES (WIDTH * HEIGHT / 8)
#define FRAME_BYTES ((WIDTH + 1) * HEIGHT)
#define MAX_STEPS 999

static int generations(char *text)
{
    int value = 0, digit;

    if (!*text) return -1;
    while (*text) {
        digit = *text++ - '0';
        if (digit < 0 || digit > 9 || value > MAX_STEPS / 10)
            return -1;
        value = value * 10 + digit;
    }
    return value;
}

static int alive(unsigned char *grid, int x, int y)
{
    if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT) return 0;
    return (grid[y * (WIDTH / 8) + (x >> 3)] >> (x & 7)) & 1;
}

static void plant(unsigned char *grid, int x, int y)
{
    int slot = y * (WIDTH / 8) + (x >> 3);

    grid[slot] = grid[slot] | (1 << (x & 7));
}

static int pattern(unsigned char *grid, char *path)
{
    FILE *input;
    int ch, x = 0, y = 0, status;

    if (!strcmp(path, "-")) input = stdin;
    else input = fopen(path, "r");
    if (!input) return 2;
    while ((ch = fgetc(input)) != EOF) {
        if (ch == '\r') continue;
        if (y >= HEIGHT) break;
        if (ch == '\n') {
            y++;
            x = 0;
            continue;
        }
        if (x >= WIDTH || (ch != '#' && ch != '.' && ch != ' ')) break;
        if (ch == '#') plant(grid, x, y);
        x++;
    }
    status = ch != EOF;
    if (ferror(input)) status = 2;
    if (input != stdin && fclose(input)) status = 2;
    return status;
}

static void glider(unsigned char *grid)
{
    plant(grid, 3, 2);
    plant(grid, 4, 3);
    plant(grid, 2, 4);
    plant(grid, 3, 4);
    plant(grid, 4, 4);
}

static int column(unsigned char *grid, int x, int y)
{
    return alive(grid, x, y - 1) + alive(grid, x, y) + alive(grid, x, y + 1);
}

static void advance(unsigned char *grid, unsigned char *next)
{
    int x, y, left, middle, right, neighbors, cell;

    memset(next, 0, GRID_BYTES);
    for (y = 0; y < HEIGHT; y++) {
        left = 0;
        middle = column(grid, 0, y);
        for (x = 0; x < WIDTH; x++) {
            right = column(grid, x + 1, y);
            cell = alive(grid, x, y);
            neighbors = left + middle + right - cell;
            if (neighbors == 3 || (neighbors == 2 && cell))
                plant(next, x, y);
            left = middle;
            middle = right;
        }
    }
}

static int display(unsigned char *grid, int step, int animate)
{
    char frame[FRAME_BYTES];
    int x, y, count = 0, offset = 0, cell;

    for (y = 0; y < HEIGHT; y++) {
        for (x = 0; x < WIDTH; x++) {
            cell = alive(grid, x, y);
            count += cell;
            frame[offset++] = cell ? '#' : '.';
        }
        frame[offset++] = '\n';
    }
    if (animate && fputs("\033[H", stdout) < 0) return 1;
    if (fwrite(frame, 1, FRAME_BYTES, stdout) != FRAME_BYTES) return 1;
    if (printf("Generation %3d  Population %3d\n", step, count) < 0) return 1;
#ifndef __286BSD__
    return fflush(stdout) != 0;
#else
    return 0;
#endif
}

int main(int argc, char **argv)
{
    unsigned char first[GRID_BYTES], second[GRID_BYTES], *grid, *next, *swap;
    char *terminal = getenv("TERM");
    int animate = isatty(1) && terminal && strcmp(terminal, "dumb");
    int count = animate ? 24 : 4, opt, step, status;

    while ((opt = getopt(argc, argv, "n:")) != -1) {
        if (opt != 'n') break;
        count = generations(optarg);
    }
    if (opt != -1 || count < 0 || argc - optind > 1) {
        fputs("usage: life [-n GENERATIONS] [PATTERN]\n", stderr);
        return 2;
    }
    grid = first;
    next = second;
    memset(grid, 0, GRID_BYTES);
    if (optind == argc) glider(grid);
    else {
        status = pattern(grid, argv[optind]);
        if (status) {
            if (status == 2) fputs("life: cannot read pattern\n", stderr);
            else fputs("life: expected up to 16 rows of 32 pattern cells\n", stderr);
            return 1;
        }
    }
    if (animate && fputs("\033[2J", stdout) < 0) return 1;
    for (step = 0; step < count; step++) {
        if (animate && display(grid, step, 1)) return 1;
        advance(grid, next);
        swap = grid;
        grid = next;
        next = swap;
        if (animate) poll(NULL, 0, 150);
    }
    return display(grid, count, animate);
}
