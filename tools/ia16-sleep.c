#include <errno.h>
#include <poll.h>
#include <stddef.h>
#include <time.h>
#include <unistd.h>

#define NANOSECONDS_PER_SECOND 1000000000L
#define NANOSECONDS_PER_TICK 10000000L
#define MILLISECONDS_PER_TICK 10

int clock_getres(clockid_t clock, struct timespec *resolution)
{
    if (clock != CLOCK_REALTIME && clock != CLOCK_MONOTONIC) {
        errno = EINVAL;
        return -1;
    }
    if (resolution) {
        resolution->tv_sec = clock == CLOCK_REALTIME;
        resolution->tv_nsec = clock == CLOCK_MONOTONIC ? NANOSECONDS_PER_TICK : 0;
    }
    return 0;
}

static int wait_milliseconds(int milliseconds)
{
    /* Allow for the partial tick when the wait starts. */
    if (poll(0, 0, milliseconds + MILLISECONDS_PER_TICK) < 0) {
        errno = ENOSYS;
        return -1;
    }
    return 0;
}

int nanosleep(const struct timespec *duration, struct timespec *remaining)
{
    time_t seconds;
    long nanoseconds;
    int milliseconds;

    (void)remaining; /* The kernel has no signal handlers to interrupt a wait. */
    if (!duration) {
        errno = EFAULT;
        return -1;
    }
    seconds = duration->tv_sec;
    nanoseconds = duration->tv_nsec;
    if ((long)seconds < 0 || nanoseconds < 0 || nanoseconds >= NANOSECONDS_PER_SECOND) {
        errno = EINVAL;
        return -1;
    }
    while (seconds >= 30) {
        if (wait_milliseconds(30000)) return -1;
        seconds -= 30;
    }
    milliseconds = (int)seconds * 1000;
    while (nanoseconds > 0) {
        milliseconds += MILLISECONDS_PER_TICK;
        nanoseconds -= NANOSECONDS_PER_TICK;
    }
    return milliseconds ? wait_milliseconds(milliseconds) : 0;
}

int usleep(useconds_t microseconds)
{
    struct timespec duration;

    duration.tv_sec = microseconds / 1000000UL;
    duration.tv_nsec = (microseconds % 1000000UL) * 1000UL;
    return nanosleep(&duration, NULL);
}
