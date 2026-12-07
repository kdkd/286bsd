#include <fcntl.h>
#include <unistd.h>
#include <string.h>

int main(int argc, char **argv)
{
    char buf[80];
    int fd, n, at, sent, i = 0;

    if (argc > 1)
        i = 1;
    while (i < argc) {
        fd = STDIN_FILENO;
        if (i > 0 && strcmp(argv[i], "-") != 0)
            fd = open(argv[i], O_RDONLY);
        if (fd < 0) {
            write(STDERR_FILENO, "fdcat: cannot open\r\n", 20);
            return 1;
        }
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
        if (fd > 0)
            close(fd);
        if (n < 0)
            return 1;
        i = i + 1;
    }
    return 0;
}
