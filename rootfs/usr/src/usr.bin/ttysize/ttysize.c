#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

int number(int n)
{
    if (n > 9)
        number(n / 10);
    putchar('0' + n % 10);
    return 0;
}

int main(int argc, char **argv)
{
    char size[8];
    int key;

    if (argc > 1 && !isatty(STDIN_FILENO))
        return 1;
    while (1) {
        if (ioctl(STDERR_FILENO, TIOCGWINSZ, size) < 0)
            return 1;
        number(size[0] + size[1] * 256);
        putchar(' ');
        number(size[2] + size[3] * 256);
        putchar('\n');
        if (argc == 1)
            return 0;
        key = getchar();
        if (key == 'q' || key == EOF)
            return 0;
    }
}
