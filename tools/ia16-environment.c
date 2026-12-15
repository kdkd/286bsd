#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int __ia16_execve(const char *, char * const [], const unsigned char *);

#define RECORD_MAX (NATIVE_ENV_BYTES - 2)

static size_t name_bytes(const char *name)
{
    return name && *name && !strchr(name, '=') ? strlen(name) + 1 : 0;
}

static size_t record_size(const unsigned char *record)
{
    return record[0] | ((size_t)(record[1] & NATIVE_ENV_LENGTH_HIGH) << 8);
}

static int matches(const unsigned char *record, size_t size, const char *name, size_t bytes)
{
    return bytes <= size - 3 && !memcmp(record + 2, name, bytes);
}

/* A record contains its size, flags, NUL-terminated name and value. */
static unsigned char *scan_environment(const char *name, size_t bytes, unsigned char **first)
{
    unsigned char *record = (unsigned char *)NATIVE_ENVIRONMENT;
    const unsigned char *limit = record + NATIVE_ENV_BYTES;

    *first = NULL;
    while (limit - record >= 2) {
        size_t size = record_size(record);
        if (!size) return record;
        if (size < 5 || size > (size_t)(limit - record - 2)) break;
        if (!*first && matches(record, size, name, bytes)) *first = record;
        record += size;
    }
    return NULL;
}

int setenv(const char *name, const char *value, int overwrite)
{
    unsigned char *end, *record;
    size_t namesize = name_bytes(name), valuesize, size, available, oldsize = 0;

    if (!namesize || !value || !(end = scan_environment(name, namesize, &record))) {
        errno = EINVAL;
        return -1;
    }
    if (record) {
        if (!overwrite) return 0;
        oldsize = record_size(record);
    } else record = end;
    valuesize = strlen(value);
    if (namesize > RECORD_MAX - 3 || valuesize > RECORD_MAX - 3 - namesize) {
        errno = ENOMEM;
        return -1;
    }
    size = 3 + namesize + valuesize;
    available = (unsigned char *)(NATIVE_ENVIRONMENT + NATIVE_ENV_BYTES) - end - 2;
    if (size > available + oldsize) {
        errno = ENOMEM;
        return -1;
    }
    unsigned char update[size];
    update[0] = size;
    update[1] = (size >> 8) | NATIVE_ENV_EXPORT_FLAG;
    memcpy(update + 2, name, namesize);
    memcpy(update + 2 + namesize, value, valuesize + 1);
    memmove(record + size, record + oldsize, end - record - oldsize + 2);
    memcpy(record, update, size);
    return 0;
}

int unsetenv(const char *name)
{
    unsigned char *end, *record, *destination;
    size_t bytes = name_bytes(name), size;

    if (!bytes || !(end = scan_environment(name, bytes, &record))) {
        errno = EINVAL;
        return -1;
    }
    if (!record) return 0;
    /* The caller's name can itself be a value in this environment. */
    char key[bytes];
    memcpy(key, name, bytes);
    destination = record;
    while (record < end) {
        size = record_size(record);
        if (!matches(record, size, key, bytes)) {
            memmove(destination, record, size);
            destination += size;
        }
        record += size;
    }
    destination[0] = 0;
    destination[1] = 0;
    return 0;
}

int clearenv(void)
{
    unsigned char *record = (unsigned char *)NATIVE_ENVIRONMENT;

    record[0] = 0;
    record[1] = 0;
    return 0;
}

const char *__ia16_env_next(size_t *offset, const char **value)
{
    const unsigned char *record;
    const char *name, *separator;
    size_t size;

    if (*offset > NATIVE_ENV_BYTES - 2) return NULL;
    record = (const unsigned char *)NATIVE_ENVIRONMENT + *offset;
    size = record_size(record);
    if (size < 5 || size > NATIVE_ENV_BYTES - *offset - 2) return NULL;
    name = (const char *)record + 2;
    separator = memchr(name, 0, size - 3);
    if (!separator || record[size - 1]) return NULL;
    *value = separator + 1;
    *offset += size;
    return name;
}

static int pack_environment(unsigned char *record, char * const envp[])
{
    size_t available = RECORD_MAX;

    for (; envp && *envp; ++envp) {
        size_t length, size;
        const char *entry = *envp, *equals;

        if (available < 5) return E2BIG;
        length = strnlen(entry, available - 2);
        if (length == available - 2) return E2BIG;
        equals = memchr(entry, '=', length);
        if (!equals || equals == entry) return EINVAL;

        size = length + 3;
        record[0] = size;
        record[1] = (size >> 8) | NATIVE_ENV_EXPORT_FLAG;
        memcpy(record + 2, entry, length + 1);
        record[2 + (equals - entry)] = 0;
        record += size;
        available -= size;
    }
    memset(record, 0, available + 2);
    return 0;
}

static int argument_count(char * const argv[])
{
    size_t count, length, available = NATIVE_ARG_BYTES;

    for (count = 0; count < NATIVE_ARG_COUNT && argv[count]; ++count) {
        length = strnlen(argv[count], available);
        if (length == available) break;
        available -= length + 1;
    }
    return argv[count] ? -1 : (int)count;
}

static int exec_file(const char *path, char * const argv[], const unsigned char *environment)
{
    struct stat status;

    __ia16_execve(path, argv, environment);
    if (stat(path, &status) < 0) return ENOENT;
    if (!S_ISREG(status.st_mode) ||
        ((status.st_mode & 0777) && !(status.st_mode & 0111))) return EACCES;
    return ENOEXEC;
}

static int script_space(char ch)
{
    return ch == ' ' || ch == '\t';
}

static int exec_script(const char *path, char * const argv[], int count,
    const unsigned char *environment)
{
    char line[NATIVE_ARG_BYTES + 1], *interpreter, *end, *word;
    char *arguments[NATIVE_ARG_COUNT + 1];
    int fd, bytes, used = 0;

    fd = open(path, O_RDONLY);
    if (fd < 0) return ENOEXEC;
    bytes = read(fd, line, sizeof(line) - 1);
    close(fd);
    if (bytes < 3 || line[0] != '#' || line[1] != '!') return ENOEXEC;
    end = memchr(line, '\n', bytes);
    if (!end) {
        if (bytes == sizeof(line) - 1) return ENOEXEC;
        end = line + bytes;
    }
    if (memchr(line, 0, end - line)) return ENOEXEC;
    while (end > line + 2 && (script_space(end[-1]) || end[-1] == '\r')) --end;
    *end = 0;

    interpreter = line + 2;
    while (script_space(*interpreter)) ++interpreter;
    if (*interpreter != '/') return ENOEXEC;
    word = interpreter;
    while (*word && !script_space(*word)) ++word;
    if ((size_t)(word - interpreter) >= PATH_MAX) return ENAMETOOLONG;
    arguments[used++] = interpreter;
    if (*word) {
        *word++ = 0;
        while (script_space(*word)) ++word;
        if (*word) arguments[used++] = word;
    }
    arguments[used++] = (char *)path;
    if (used + count - 1 > NATIVE_ARG_COUNT) return E2BIG;
    memcpy(arguments + used, argv + 1, count * sizeof(*argv));
    if (argument_count(arguments) < 0) return E2BIG;
    return exec_file(interpreter, arguments, environment);
}

int execve(const char *path, char * const argv[], char * const envp[])
{
    unsigned char replacement[NATIVE_ENV_BYTES];
    int count, error;

    if (!path || !argv || !argv[0]) {
        errno = EINVAL;
        return -1;
    }
    if (strnlen(path, PATH_MAX) == PATH_MAX) {
        errno = ENAMETOOLONG;
        return -1;
    }
    count = argument_count(argv);
    if (count < 0) {
        errno = E2BIG;
        return -1;
    }
    error = pack_environment(replacement, envp);
    if (error) {
        errno = error;
        return -1;
    }
    error = exec_file(path, argv, replacement);
    errno = error == ENOEXEC ? exec_script(path, argv, count, replacement) : error;
    return -1;
}
