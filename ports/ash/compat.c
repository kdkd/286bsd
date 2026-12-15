#include <errno.h>
#include <signal.h>
#include <unistd.h>

const char ash_copyright[] = "Copyright 1989 by Kenneth Almquist.";

/* Terminal reads supply raw bytes, so handle line endings and echo here. */
ssize_t ash_read_command(char *buffer, size_t capacity)
{
    static int after_cr;
    size_t count = 0;
    char ch;
    ssize_t got;

    while (count < capacity) {
        got = read(STDIN_FILENO, &ch, 1);
        if (got <= 0) {
            if (count) return count;
            return got;
        }
        if (after_cr) {
            after_cr = 0;
            if (ch == '\n') continue;
        }
        if (ch == '\r' || ch == '\n') {
            after_cr = ch == '\r';
            buffer[count++] = '\n';
            write(STDERR_FILENO, "\n", 1);
            break;
        }
        if (ch == 4 && !count) return 0;
        if (ch == '\b' || ch == 127 || ch == 21 || ch == 23) {
            size_t keep = count;

            if (ch == 21) {
                keep = 0;
            } else if (ch == 23) {
                while (keep && buffer[keep - 1] == ' ') --keep;
                while (keep && buffer[keep - 1] != ' ') --keep;
            } else if (keep) {
                --keep;
            }
            while (count > keep) {
                --count;
                write(STDERR_FILENO, "\b \b", 3);
            }
        } else if (ch >= ' ' && ch < 127) {
            buffer[count++] = ch;
            write(STDERR_FILENO, &ch, 1);
        }
    }
    return count;
}

/* The standalone shell can run exit traps. The kernel has no user handlers. */
sighandler_t signal(int number, sighandler_t action)
{
    (void)number;
    (void)action;
    errno = ENOSYS;
    return SIG_ERR;
}

int kill(pid_t pid, int number)
{
    if (pid == getpid() && number == SIGINT) _exit(130);
    errno = ENOSYS;
    return -1;
}
