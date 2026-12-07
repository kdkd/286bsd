#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char buf[80];
    int fd, count = 80, n, at, sent;
    off_t end;

    if (argc < 2 || argc > 3)
        return 2;
    if (argc == 3)
        count = atoi(argv[2]);
    if (count < 0)
        return 2;
    fd = open(argv[1], O_RDONLY);
    if (fd < 0)
        return 1;
    end = lseek(fd, 0, SEEK_END);
    if (end < 0)
        return 1;
    if (count > end)
        count = end;
    if (lseek(fd, end - count, SEEK_SET) < 0)
        return 1;
    n = read(fd, buf, 80);
    while (n > 0) {
        at = 0;
        while (at < n) {
            sent = write(STDOUT_FILENO, &buf[at], n - at);
            if (sent < 1)
                return 1;
            at = at + sent;
        }
        n = read(fd, buf, 80);
    }
    close(fd);
    if (n < 0)
        return 1;
    return 0;
}
