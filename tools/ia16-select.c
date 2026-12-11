#include <errno.h>
#include <poll.h>
#include <sys/select.h>

static int poll_checked(struct pollfd *fds, unsigned int count, int timeout)
{
    int result = poll(fds, count, timeout);
    unsigned int slot;

    if (result < 0) {
        errno = ENOSYS;
        return -1;
    }
    for (slot = 0; slot < count; ++slot) {
        if (fds[slot].revents & POLLNVAL) {
            errno = EBADF;
            return -1;
        }
    }
    return result;
}

static int wait_descriptors(struct pollfd *fds, unsigned int count,
    const struct timeval *timeout)
{
    time_t seconds;
    unsigned long microseconds;
    int result, milliseconds = 0;

    if (!timeout) return poll_checked(fds, count, -1);
    seconds = timeout->tv_sec;
    while (seconds >= 30) {
        result = poll_checked(fds, count, 30000);
        if (result) return result;
        seconds -= 30;
    }
    /* Round up to milliseconds while keeping division within one word. */
    microseconds = (unsigned long)timeout->tv_usec + 999;
    while (microseconds >= 64000UL) {
        microseconds -= 64000UL;
        milliseconds += 64;
    }
    milliseconds += (unsigned int)microseconds / 1000U;
    return poll_checked(fds, count, (int)seconds * 1000 + milliseconds);
}

int select(int nfds, fd_set *readfds, fd_set *writefds, fd_set *exceptfds,
    struct timeval *timeout)
{
    struct pollfd fds[FD_SETSIZE];
    fd_set readable = 0, writable = 0;
    unsigned int count = 0, slot, kept;
    int fd, events, ready = 0;

    if (nfds < 0 || nfds > FD_SETSIZE || (timeout &&
        ((long)timeout->tv_sec < 0 || timeout->tv_usec < 0 ||
        timeout->tv_usec >= 1000000L))) {
        errno = EINVAL;
        return -1;
    }
    for (fd = 0; fd < nfds; ++fd) {
        events = 0;
        if (readfds && FD_ISSET(fd, readfds)) events |= POLLIN;
        if (writefds && FD_ISSET(fd, writefds)) events |= POLLOUT;
        if (!events && (!exceptfds || !FD_ISSET(fd, exceptfds))) continue;
        fds[count].fd = fd;
        fds[count].events = events;
        ++count;
    }

    /* Validate descriptors watched only for exceptional conditions.
     * The kernel has no out-of-band events for those descriptors. */
    if (exceptfds && *exceptfds) {
        if (poll_checked(fds, count, 0) < 0) return -1;
        kept = 0;
        for (slot = 0; slot < count; ++slot) {
            if (fds[slot].events) fds[kept++] = fds[slot];
        }
        count = kept;
    }
    if (wait_descriptors(fds, count, timeout) < 0) return -1;
    for (slot = 0; slot < count; ++slot) {
        fd = fds[slot].fd;
        events = fds[slot].events;
        if ((events & POLLIN) && (fds[slot].revents & (POLLIN | POLLHUP | POLLERR))) {
            FD_SET(fd, &readable);
            ++ready;
        }
        if ((events & POLLOUT) && (fds[slot].revents & (POLLOUT | POLLERR))) {
            FD_SET(fd, &writable);
            ++ready;
        }
    }
    if (readfds) *readfds = readable;
    if (writefds) *writefds = writable;
    if (exceptfds) FD_ZERO(exceptfds);
    return ready;
}
