#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define TERMINAL_PATH "/dev/ttyv0"

extern int __ia16_tty_index(void);

int ttyname_r(int fd, char *name, size_t size)
{
    struct stat status;
    int index, result, saved_errno = errno;

    result = isatty(fd);
    errno = saved_errno;
    if (!result) {
        result = fstat(fd, &status);
        errno = saved_errno;
        return result ? EBADF : ENOTTY;
    }
    if (size < sizeof(TERMINAL_PATH)) return ERANGE;
    index = __ia16_tty_index();
    memcpy(name, TERMINAL_PATH, sizeof(TERMINAL_PATH));
    name[9] = '0' + index;
    if (index > 0 && stat(name, &status) != 0) {
        name[8] = 'p';
        name[9]--;
    }
    errno = saved_errno;
    return 0;
}

char *ttyname(int fd)
{
    static char name[sizeof(TERMINAL_PATH)];
    int result = ttyname_r(fd, name, sizeof(name));

    if (!result) return name;
    errno = result;
    return NULL;
}
