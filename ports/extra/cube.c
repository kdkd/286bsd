#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define WIDTH 44
#define HEIGHT 16
#define STRIDE (WIDTH + 1)
#define FRAME_BYTES (STRIDE * HEIGHT)
#define MAX_FRAMES 320

/* One full turn, with 64 representing one. */
static int sine[32] = {
    0, 12, 24, 36, 45, 53, 59, 63, 64, 63, 59, 53, 45, 36, 24, 12,
    0, -12, -24, -36, -45, -53, -59, -63, -64, -63, -59, -53, -45, -36, -24, -12
};

static int frame_count(char *arg)
{
    int count = 0, digit;

    while (*arg) {
        digit = *arg++ - '0';
        if (digit < 0 || digit > 9 || count > MAX_FRAMES / 10) return 0;
        count = count * 10 + digit;
    }
    if (count > MAX_FRAMES) return 0;
    return count;
}

static void edge(char *frame, int *from, int *to)
{
    int x = from[0], y = from[1], dx = to[0] - x, dy = to[1] - y;
    int sx = 1, sy = 1, error, step;

    if (dx < 0) {
        dx = -dx;
        sx = -1;
    }
    if (dy < 0) sy = -1;
    else dy = -dy;
    error = dx + dy;
    for (;;) {
        frame[y * STRIDE + x] = '#';
        if (x == to[0] && y == to[1]) return;
        step = 2 * error;
        if (step >= dy) {
            error += dy;
            x += sx;
        }
        if (step <= dx) {
            error += dx;
            y += sy;
        }
    }
}

static int draw(char *frame, int angle)
{
    int vertex[16];
    int x, y, z, axis, i, horizontal, depth, vertical;
    int turn = sine[angle], cosine = sine[(angle + 8) & 31];
    int tilt = sine[(angle * 3 + 4) & 31], level = sine[(angle * 3 + 12) & 31];

    memset(frame, ' ', FRAME_BYTES);
    for (i = 0; i < HEIGHT; i++) frame[i * STRIDE + WIDTH] = '\n';
    for (i = 0; i < 8; i++) {
        x = (i & 1) ? 16 : -16;
        y = (i & 2) ? 16 : -16;
        z = (i & 4) ? 16 : -16;
        horizontal = (x * cosine + z * turn) / 64;
        depth = (z * cosine - x * turn) / 64;
        vertical = (y * level + depth * tilt) / 64;
        vertex[2 * i] = WIDTH / 2 + horizontal * 7 / 8;
        vertex[2 * i + 1] = HEIGHT / 2 + vertical / 4;
    }
    for (i = 0; i < 8; i++) {
        for (axis = 1; axis < 8; axis *= 2) {
            if (!(i & axis)) edge(frame, vertex + 2 * i, vertex + 2 * (i | axis));
        }
    }
    return (int)fwrite(frame, 1, FRAME_BYTES, stdout) != FRAME_BYTES;
}

int main(int argc, char **argv)
{
    char frame[FRAME_BYTES];
    char *term = getenv("TERM");
    int count, i, animate;

    animate = isatty(1) && term && strcmp(term, "dumb");
    count = animate ? 32 : 1;
    if (argc == 2) count = frame_count(argv[1]);
    if (argc > 2 || !count) {
        fputs("usage: cube [frames]\n", stderr);
        return 2;
    }
    if (animate && fputs("\033[2J", stdout) < 0) return 1;
    for (i = 0; i < count; i++) {
        if (animate && fputs("\033[H", stdout) < 0) return 1;
        if (draw(frame, (i + 5) & 31)) return 1;
    }
#ifndef __286BSD__
    if (fflush(stdout)) return 1;
#endif
    return 0;
}
