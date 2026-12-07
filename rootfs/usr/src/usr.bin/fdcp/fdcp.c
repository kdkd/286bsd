#include <fcntl.h>
#include <unistd.h>

#define BLOCK 512

int main(int argc, char **argv)
{
    char buf[BLOCK];
    int from, to, n, at, sent;

    if (argc != 3)
        return 2;
    from = open(argv[1], O_RDONLY);
    if (from < 0)
        return 1;
    to = open(argv[2], O_WRONLY | O_CREAT | O_EXCL);
    if (to < 0)
        return 1;
    n = read(from, buf, BLOCK);
    while (n > 0) {
        at = 0;
        while (at < n) {
            sent = write(to, &buf[at], n - at);
            if (sent < 1)
                return 1;
            at = at + sent;
        }
        n = read(from, buf, BLOCK);
    }
    close(to);
    close(from);
    if (n < 0)
        return 1;
    return 0;
}
