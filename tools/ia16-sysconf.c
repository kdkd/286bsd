#include <errno.h>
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
