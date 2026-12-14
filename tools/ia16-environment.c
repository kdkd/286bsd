#include <errno.h>
#include <stdlib.h>
#include <string.h>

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
