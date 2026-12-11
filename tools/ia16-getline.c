#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

static ssize_t line_error(FILE *stream, int error)
{
    int fd = fileno(stream);

    if (fd >= 0) ((unsigned char *)NATIVE_STDIO_FLAGS)[fd] |= NATIVE_STDIO_ERROR;
    errno = error;
    return -1;
}

static int grow_line(char **line, size_t *capacity, size_t needed)
{
    size_t size = *line ? *capacity : 0;
    char *expanded;
    int previous = errno;

    size = size < 64 ? 64 : size + size / 2;
    if (size < needed) size = needed;
    if (size > (size_t)SSIZE_MAX + 1) size = (size_t)SSIZE_MAX + 1;
    expanded = realloc(*line, size);
    if (!expanded && size > needed) {
        size = needed;
        expanded = realloc(*line, size);
    }
    if (!expanded) return 1;
    *line = expanded;
    *capacity = size;
    errno = previous;
    return 0;
}

ssize_t getdelim(char **line, size_t *capacity, int delimiter, FILE *stream)
{
    size_t used = 0;
    int ch;

    if (!line || !capacity || !stream || delimiter < 0 || delimiter > UCHAR_MAX)
        return line_error(stream, EINVAL);
    if (fileno(stream) < 0) return -1;
    while ((ch = fgetc(stream)) != EOF) {
        if (used == SSIZE_MAX) {
            ungetc(ch, stream);
            return line_error(stream, EOVERFLOW);
        }
        if ((!*line || used + 1 >= *capacity) && grow_line(line, capacity, used + 2)) {
            ungetc(ch, stream);
            return line_error(stream, ENOMEM);
        }
        (*line)[used++] = ch;
        (*line)[used] = 0;
        if (ch == delimiter) return used;
    }
    if (ferror(stream)) return line_error(stream, EIO);
    return used ? (ssize_t)used : -1;
}

ssize_t getline(char **line, size_t *capacity, FILE *stream)
{
    return getdelim(line, capacity, '\n', stream);
}
