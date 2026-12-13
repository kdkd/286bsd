#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>

static ssize_t vector_length(const struct iovec *iov, int count)
{
    size_t total = 0;
    int i;

    if (count <= 0 || count > IOV_MAX) {
        errno = EINVAL;
        return -1;
    }
    if (!iov) {
        errno = EFAULT;
        return -1;
    }
    for (i = 0; i < count; i++) {
        if (iov[i].iov_len > (size_t)SSIZE_MAX - total) {
            errno = EINVAL;
            return -1;
        }
        if (iov[i].iov_len && !iov[i].iov_base) {
            errno = EFAULT;
            return -1;
        }
        total += iov[i].iov_len;
    }
    return (ssize_t)total;
}

static ssize_t vector_io(int fd, const struct iovec *iov, int count, int sending)
{
    unsigned char local[256];
    unsigned char *buffer = local;
    ssize_t bytes = vector_length(iov, count);
    size_t offset, part, remaining;
    int i;

    if (bytes < 0) return -1;
    if (count == 1) {
        buffer = iov[0].iov_base;
    } else if ((size_t)bytes > sizeof(local)) {
        buffer = malloc(bytes);
        if (!buffer) {
            errno = ENOMEM;
            return -1;
        }
    }

    /* Keep all vectors in one device operation, including on a pipe. */
    if (sending) {
        if (count > 1) {
            offset = 0;
            for (i = 0; i < count; i++) {
                part = iov[i].iov_len;
                if (part) memcpy(buffer + offset, iov[i].iov_base, part);
                offset += part;
            }
        }
        bytes = write(fd, buffer, bytes);
    } else {
        bytes = read(fd, buffer, bytes);
        if (count > 1 && bytes > 0) {
            offset = 0;
            remaining = (size_t)bytes;
            for (i = 0; i < count && remaining; i++) {
                part = iov[i].iov_len;
                if (part > remaining) part = remaining;
                if (part) memcpy(iov[i].iov_base, buffer + offset, part);
                offset += part;
                remaining -= part;
            }
        }
    }
    if (count > 1 && buffer != local) free(buffer);
    if (bytes < 0) {
        struct stat info;

        errno = fstat(fd, &info) < 0 ? EBADF : EIO;
    }
    return bytes;
}

ssize_t readv(int fd, const struct iovec *iov, int count)
{
    return vector_io(fd, iov, count, 0);
}

ssize_t writev(int fd, const struct iovec *iov, int count)
{
    return vector_io(fd, iov, count, 1);
}
