#include <stdio.h>
#include <unistd.h>

#define SCALE 64
#define RADIUS (2 * SCALE)
#define RADIUS_SQUARED (RADIUS * RADIUS)
#define MAX_WIDTH 78
#define MAX_HEIGHT 40
#define MAX_ITERATIONS 192

static char levels[] = " .,:;irsXA253hMHGS#9B&@";

static int dimension(char *text, int max)
{
    int value = 0, digit;

    while (*text) {
        digit = *text++ - '0';
        if (digit < 0 || digit > 9) return 0;
        value = value * 10 + digit;
        if (value > max) return 0;
    }
    return value;
}

static int escape_steps(int real, int imaginary, int limit)
{
    int x = 0, y = 0, xx, yy, next, steps;

    for (steps = 0; steps < limit; steps++) {
        if (x < -RADIUS || x > RADIUS || y < -RADIUS || y > RADIUS) break;
        xx = x * x;
        yy = y * y;
        if (xx > RADIUS_SQUARED - yy) break;
        /* Inside the radius, 2xy fits because its magnitude is at most x*x + y*y. */
        next = (xx - yy) / SCALE + real;
        y = 2 * x * y / SCALE + imaginary;
        x = next;
    }
    return steps;
}

static int write_row(char *row, int bytes)
{
    int written;

    while (bytes) {
        written = write(1, row, bytes);
        if (written < 1) return 1;
        row += written;
        bytes -= written;
    }
    return 0;
}

int main(int argc, char **argv)
{
    char row[MAX_WIDTH + 2];
    int width = 76, height = 22, limit = 48;
    int x, y, real, imaginary, steps;

    if (argc > 1) width = dimension(argv[1], MAX_WIDTH);
    if (argc > 2) height = dimension(argv[2], MAX_HEIGHT);
    if (argc > 3) limit = dimension(argv[3], MAX_ITERATIONS);
    if (argc > 4 || width < 2 || height < 2 || !limit) {
        fputs("usage: mandel [width [height [iterations]]]\n", stderr);
        return 2;
    }

    row[width] = '\r';
    row[width + 1] = '\n';
    for (y = 0; y < height; y++) {
        imaginary = (2 * y - height + 1) * 82 / (height - 1);
        for (x = 0; x < width; x++) {
            real = -154 + x * 218 / (width - 1);
            steps = escape_steps(real, imaginary, limit);
            row[x] = levels[steps * (sizeof levels - 2) / limit];
        }
        if (write_row(row, width + 2)) return 1;
    }
    return 0;
}
