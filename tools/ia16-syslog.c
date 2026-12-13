#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

static const char *log_ident;
static int log_options;
static int log_facility = LOG_USER;
static int log_mask = LOG_UPTO(LOG_DEBUG);

void openlog(const char *ident, int options, int facility)
{
    log_ident = ident;
    log_options = options;
    if (facility && !(facility & ~LOG_FACMASK))
        log_facility = facility;
}

void closelog(void)
{
    log_ident = NULL;
    log_options = 0;
    log_facility = LOG_USER;
}

int setlogmask(int mask)
{
    int previous = log_mask;

    if (mask)
        log_mask = mask;
    return previous;
}

static const char *errno_conversion(const char *format)
{
    const char *percent;

    while ((percent = strchr(format, '%')) != NULL) {
        if (percent[1] == 'm')
            return percent;
        if (!percent[1])
            return NULL;
        format = percent + 2;
    }
    return NULL;
}

static int format_message(char *output, size_t capacity, const char *format,
    va_list arguments, int error)
{
    char local[2 * LOG_MESSAGE_BYTES];
    const char *match = errno_conversion(format);
    const char *description, *character, *cursor;
    char *expanded, *next;
    size_t bytes, description_bytes = 0, prefix;
    int result;

    if (!match)
        return vsnprintf(output, capacity, format, arguments);
    description = strerror(error);
    for (character = description; *character; ++character)
        description_bytes += *character == '%' ? 2 : 1;
    bytes = strlen(format) + 1;
    for (cursor = match; cursor; cursor = errno_conversion(cursor + 2)) {
        if (description_bytes > (size_t)-1 - (bytes - 2))
            return -1;
        bytes = bytes - 2 + description_bytes;
    }
    expanded = bytes <= sizeof(local) ? local : malloc(bytes);
    if (!expanded)
        return -1;
    next = expanded;
    while (match) {
        prefix = match - format;
        memcpy(next, format, prefix);
        next += prefix;
        for (character = description; *character; ++character) {
            *next++ = *character;
            if (*character == '%')
                *next++ = '%';
        }
        format = match + 2;
        match = errno_conversion(format);
    }
    strcpy(next, format);
    result = vsnprintf(output, capacity, expanded, arguments);
    if (expanded != local)
        free(expanded);
    return result;
}

void vsyslog(int priority, const char *format, va_list arguments)
{
    char message[LOG_MESSAGE_BYTES];
    const char *ident;
    size_t payload, available, size;
    int prefix, used, status, error = errno;

    if (!(log_mask & LOG_MASK(LOG_PRI(priority))))
        return;
    priority &= LOG_PRIMASK | LOG_FACMASK;
    if (!(priority & LOG_FACMASK))
        priority |= log_facility;
    prefix = snprintf(message, sizeof(message), "<%d>", priority);
    if (prefix < 0 || (size_t)prefix >= sizeof(message))
        goto done;
    payload = prefix;
    ident = log_ident ? log_ident : getprogname();
    available = sizeof(message) - payload;
    if (log_options & LOG_PID)
        used = snprintf(message + payload, available, "%s[%d]: ", ident, getpid());
    else
        used = snprintf(message + payload, available, "%s: ", ident);
    if (used < 0)
        goto done;
    if ((size_t)used < available &&
        format_message(message + payload + used, available - used, format, arguments, error) < 0)
        goto done;
    size = strlen(message);
    while (size > payload && (message[size - 1] == '\r' || message[size - 1] == '\n'))
        message[--size] = 0;

    status = logwrite(message);
    if ((log_options & LOG_PERROR) || (status && (log_options & LOG_CONS))) {
        fputs(message + payload, stderr);
        fputc('\n', stderr);
    }
done:
    errno = error;
}

void syslog(int priority, const char *format, ...)
{
    va_list arguments;

    va_start(arguments, format);
    vsyslog(priority, format, arguments);
    va_end(arguments);
}
