#include <errno.h>
#include <stdlib.h>
#include <unistd.h>

#define EXIT_HANDLERS 32

static void (*handlers[EXIT_HANDLERS])(void);
static unsigned count;

int atexit(void (*handler)(void))
{
    if (count == EXIT_HANDLERS) {
        errno = ENOMEM;
        return -1;
    }
    handlers[count++] = handler;
    return 0;
}

void __ia16_finish(void)
{
    while (count) handlers[--count]();
}

void exit(int status)
{
    __ia16_finish();
    _exit(status);
}
