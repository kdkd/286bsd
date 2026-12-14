#include <errno.h>
#include <limits.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int getdtablesize(void)
{
    return NATIVE_FD_COUNT;
}

long sysconf(int name)
{
    switch (name) {
    case _SC_ARG_MAX:
        return NATIVE_ARG_BYTES;
    case _SC_CLK_TCK:
        return 100;
    case _SC_NGROUPS_MAX:
        return 0;
    case _SC_OPEN_MAX:
    case _SC_STREAM_MAX:
        return getdtablesize();
    case _SC_NPROCESSORS_CONF:
    case _SC_NPROCESSORS_ONLN:
        return 1;
    case _SC_PAGESIZE:
    case _SC_VERSION:
        return -1;
    default:
        errno = EINVAL;
        return -1;
    }
}

static long file_limit(int name, mode_t mode)
{
    switch (name) {
    case _PC_LINK_MAX:
        return 1;
    case _PC_NAME_MAX:
        return NAME_MAX;
    case _PC_PATH_MAX:
        return PATH_MAX;
    case _PC_PIPE_BUF:
        if (S_ISFIFO(mode) || S_ISDIR(mode)) return NATIVE_PIPE_BYTES;
        break;
    }
    errno = EINVAL;
    return -1;
}

long pathconf(const char *path, int name)
{
    struct stat info;

    if (!path) {
        errno = EFAULT;
        return -1;
    }
    if (strnlen(path, PATH_MAX) == PATH_MAX) {
        errno = ENAMETOOLONG;
        return -1;
    }
    if (!*path || stat(path, &info) < 0) {
        errno = ENOENT;
        return -1;
    }
    return file_limit(name, info.st_mode);
}

long fpathconf(int fd, int name)
{
    struct stat info;

    if (fstat(fd, &info) < 0) {
        errno = EBADF;
        return -1;
    }
    return file_limit(name, info.st_mode);
}
