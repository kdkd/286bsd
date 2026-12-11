#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

static struct {
    char *data;
    size_t capacity;
} lines[NATIVE_FD_COUNT];

extern int __stdio_fclose(FILE *);
extern FILE *__stdio_freopen(const char *, const char *, FILE *);

char *fgetln(FILE *stream, size_t *length)
{
    ssize_t count;
    int fd;

    if (!length) {
        errno = EINVAL;
        return NULL;
    }
    *length = 0;
    fd = fileno(stream);
    if (fd < 0) return NULL;
    count = getline(&lines[fd].data, &lines[fd].capacity, stream);
    if (count < 0) return NULL;
    *length = count;
    return lines[fd].data;
}

static void release_line(FILE *stream)
{
    int fd = fileno(stream);

    if (fd >= 0) {
        free(lines[fd].data);
        lines[fd].data = NULL;
        lines[fd].capacity = 0;
    }
}

/* Both operations can end a stream's lifetime. */
int fclose(FILE *stream)
{
    release_line(stream);
    return __stdio_fclose(stream);
}

FILE *freopen(const char *path, const char *mode, FILE *stream)
{
    if (path) release_line(stream);
    return __stdio_freopen(path, mode, stream);
}
