#include <fcntl.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char buf[80];
    int fd, n, at, sent;

    if (argc != 2)
        return 2;
    fd = open(argv[1], O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0)
        return 1;
    n = read(STDIN_FILENO, buf, 80);
    while (n > 0) {
        at = 0;
        while (at < n) {
            sent = write(fd, &buf[at], n - at);
            if (sent < 1)
                return 1;
            at = at + sent;
        }
        n = read(STDIN_FILENO, buf, 80);
    }
    close(fd);
    if (n < 0)
        return 1;
    return 0;
}
