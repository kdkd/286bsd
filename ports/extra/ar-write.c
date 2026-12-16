#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define HEADER_BYTES 60
#define PATH_BYTES 64
#define SHORT_NAME 16

static char header[HEADER_BYTES];
static char buffer[128];
static char temporary[PATH_BYTES];
static char replaced[16];

static int error(char *path)
{
    fprintf(stderr, "ar: cannot write archive: %s\r\n", path);
    return 1;
}

static int write_all(int fd, char *bytes, int length)
{
    int sent;

    while (length) {
        sent = write(fd, bytes, length);
        if (sent < 1) return 1;
        bytes += sent;
        length -= sent;
    }
    return 0;
}

/* Return 0 at EOF, 1 for one complete block, or -1 for a short read. */
static int read_block(int fd, char *bytes, int length)
{
    int got, used = 0;

    while (used < length) {
        got = read(fd, bytes + used, length - used);
        if (got < 0) return -1;
        if (!got) return used ? -1 : 0;
        used += got;
    }
    return 1;
}

static int copy_body(int input, int output, int size)
{
    int blocks = (size >> 7) & 511, count;

    for (; blocks >= 0; blocks--) {
        count = blocks ? sizeof(buffer) : size & 127;
        if (!count) break;
        if (read_block(input, buffer, count) != 1) return 1;
        if (output >= 0 && write_all(output, buffer, count)) return 1;
    }
    return 0;
}

static void decimal(char *target, int word)
{
    char digits[6];
    int count;

    /* Print an unsigned 16-bit word. */
    count = snprintf(digits, sizeof(digits), "%u", word);
    memcpy(target, digits, count);
}

static int field_length(int first, int end, int *size)
{
    int high = 0, low = 0, digit;

    while (first < end && header[first] == ' ') first++;
    if (first == end) return 1;
    while (first < end && header[first] != ' ') {
        digit = header[first++] - '0';
        if (digit < 0 || digit > 9) return 1;
        low = low * 10 + digit;
        high = high * 10 + (low >> 8);
        if (high > 255) return 1;
        low &= 255;
    }
    while (first < end && header[first] == ' ') first++;
    if (first != end) return 1;
    *size = (high << 8) | low;
    return 0;
}

static char *basename_of(char *path)
{
    char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static int add_member(int output, char *path)
{
    int info[3], input, length, extra, status, size, lo, hi, stored_size;
    char *name = basename_of(path);
    length = strlen(name);
    if (!length || length >= PATH_BYTES || strchr(name, '\r') || strchr(name, '\n')) return 1;
    input = open(path, O_RDONLY);
    if (input < 0) return 1;
    if (fstat(input, info) || (info[0] & S_IFMT) != S_IFREG || info[2]) {
        close(input);
        return 1;
    }
    size = info[1];
    extra = 0;
    memset(header, ' ', HEADER_BYTES);
    if (length > SHORT_NAME || strchr(name, ' ')) {
        extra = length;
        memcpy(header, "#1/", 3);
        decimal(header + 3, extra);
    } else memcpy(header, name, length);
    lo = (size & 255) + extra;
    hi = ((size >> 8) & 255) + (lo >> 8);
    if (hi > 255) {
        close(input);
        return 1;
    }
    stored_size = (hi << 8) | (lo & 255);
    memcpy(header + 16, "0           0     0     100644  ", 32);
    if (info[0] & 0111) memcpy(header + 40, "100755", 6);
    decimal(header + 48, stored_size);
    header[58] = '`';
    header[59] = '\n';
    status = write_all(output, header, HEADER_BYTES) ||
        (extra && write_all(output, name, extra)) || copy_body(input, output, size);
    if (!status && (stored_size & 1)) status = write_all(output, "\n", 1);
    if (close(input)) status = 1;
    return status;
}

static int old_name(int input, int size, char *name, int *metadata)
{
    int length, extra = 0;

    *metadata = header[0] == '/';
    if (*metadata && header[1] != ' ') return -1;
    if (!memcmp(header, "#1/", 3)) {
        if (field_length(3, SHORT_NAME, &length) || length <= 0 || length >= PATH_BYTES ||
            (size >= 0 && length > size) || read_block(input, name, length) != 1)
            return -1;
        extra = length;
    } else {
        length = SHORT_NAME;
        while (length && header[length - 1] == ' ') length--;
        if (length && header[length - 1] == '/') length--;
        memcpy(name, header, length);
    }
    name[length] = 0;
    if (length >= 9 && !memcmp(name, "__.SYMDEF", 9)) *metadata = 1;
    return extra;
}

static int open_temporary(char *path)
{
    int i, prefix = 0, key = 0, length = strlen(path);

    if (!length || length >= PATH_BYTES || path[length - 1] == '/') return -1;
    for (i = 0; i < length; i++) {
        if (path[i] == '/') prefix = i + 1;
    }
    if (prefix + 7 >= PATH_BYTES) return -1;
    /* Lock writers by archive name. */
    for (i = prefix; i < length; i++) key = ((key & 1023) * 31) ^ path[i];
    memcpy(temporary, path, prefix);
    snprintf(temporary + prefix, 8, ".ar%04x", key);
    if (!strcmp(path, temporary)) temporary[prefix + 2] = 'q';
    return open(temporary, O_WRONLY | O_CREAT | O_EXCL, 0644);
}

int main(int argc, char **argv)
{
    int old, output, status, index, info[3], replace;
    int size, extra, selected, target, metadata;
    char *archive, *path;
    char name[PATH_BYTES];

    if (argc < 4 || argc > sizeof(replaced)) return 2;
    replace = 0;
    if (strchr(argv[1], 'r')) replace = 1;
    archive = argv[2];
    output = open_temporary(archive);
    if (output < 0) return error(archive);
    old = open(archive, O_RDONLY);
    status = old < 0 && !stat(archive, info);
    if (!status) status = write_all(output, "!<arch>\n", 8);
    if (!status && old >= 0) {
        status = read_block(old, buffer, 8) != 1 || memcmp(buffer, "!<arch>\n", 8);
        while (!status) {
            status = read_block(old, header, HEADER_BYTES);
            if (status != 1) break;
            if (header[58] != '`' || header[59] != '\n' || field_length(48, 58, &size)) break;
            extra = 0;
            selected = -1;
            target = output;
            if (replace) {
                extra = old_name(old, size, name, &metadata);
                if (extra < 0) break;
                if (metadata) target = -1;
                for (index = 3; target >= 0 && index < argc; index++) {
                    path = basename_of(argv[index]);
                    if (!replaced[index] && !strcmp(name, path)) {
                        selected = index;
                        target = -1;
                    }
                }
            }
            if (target >= 0 && (write_all(target, header, HEADER_BYTES) ||
                (extra && write_all(target, name, extra)))) break;
            if (copy_body(old, target, size - extra)) break;
            if ((size & 1) && copy_body(old, target, 1)) break;
            status = 0;
            if (selected >= 0) {
                status = add_member(output, argv[selected]);
                replaced[selected] = 1;
            }
        }
    }
    if (old >= 0 && close(old)) status = 1;
    for (index = 3; !status && index < argc; index++) {
        if (!replaced[index]) status = add_member(output, argv[index]);
    }
    if (close(output)) status = 1;
    if (!status && !rename(temporary, archive)) return 0;
    unlink(temporary);
    return error(archive);
}
