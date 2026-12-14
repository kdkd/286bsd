#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define HEADER_BYTES 110
#define PATH_BYTES 64
#define MODE_FIELD 14
#define LINKS_FIELD 38
#define SIZE_FIELD 54
#define NAME_FIELD 94

static char header[HEADER_BYTES];
static char path[PATH_BYTES+2];
static int failed_open;

static int write_exact(int fd, char *bytes, int count)
{
    int sent;

    while (count) {
        sent = write(fd, bytes, count);
        if (sent <= 0) return 1;
        bytes += sent;
        count -= sent;
    }
    return 0;
}

static int transfer(int input, int output, int remaining)
{
    char buffer[512];
    int got, count;

    while (remaining) {
        count = sizeof(buffer);
        if (!(remaining & 32768) && remaining < 512) count = remaining;
        got = read(input, buffer, count);
        if (got <= 0) return 1;
        if (output >= 0 && write_exact(output, buffer, got)) return 1;
        remaining -= got;
    }
    return 0;
}

static int read_exact(char *dest, int count)
{
    int got;

    while (count) {
        got = read(0, dest, count);
        if (got <= 0) return 1;
        dest += got;
        count -= got;
    }
    return 0;
}

static int read_hex(int offset, int *value)
{
    int i, digit;
    int result = 0;

    for (i = 0; i < 8; i++) {
        digit = header[offset + i];
        if (digit >= '0' && digit <= '9') digit -= '0';
        else {
            digit = digit | 32;
            if (digit < 'a' || digit > 'f') return 1;
            digit -= 'a' - 10;
        }
        if (i < 4 && digit) return 1;
        result = (result << 4) | digit;
    }
    *value = result;
    return 0;
}

static void hex_field(int offset, int value)
{
    int i, digit;

    for (i = 7; i >= 4; i--) {
        digit = value & 15;
        if (digit < 10) header[offset + i] = '0' + digit;
        else header[offset + i] = 'a' + digit - 10;
        value = value >> 4;
    }
}

static int padding(int length)
{
    return (4 - (length & 3)) & 3;
}

static int relative_path(void)
{
    char *p;

    if (!path[0] || path[0] == '/') return 0;
    for (p = path; *p; p++) {
        if (*p == '.' && p[1] == '.' && (!p[2] || p[2] == '/') &&
            (p == path || p[-1] == '/')) return 0;
    }
    return 1;
}

static int file_info(int fd, int *mode, int *size)
{
#ifdef __286BSD__
    int info[3];

    if (fstat(fd, info) || info[2]) return 1;
    *mode = info[0];
    *size = info[1];
#else
    struct stat info;

    if (fstat(fd, &info) || info.st_size < 0 || info.st_size > 65535) return 1;
    *mode = info.st_mode;
    *size = info.st_size;
#endif
    return 0;
}

static int make_directory(char *name)
{
#ifdef __286BSD__
    int info[3];

    if (!mkdir(name, 0755)) return 0;
    return stat(name, info) || (info[0] & S_IFMT) != S_IFDIR;
#else
    struct stat info;

    if (!mkdir(name, 0755)) return 0;
    return lstat(name, &info) || !S_ISDIR(info.st_mode);
#endif
}

static int extract(int mode, int size, int parents)
{
    char *p;
    int fd, failed;

    for (p = path + 1; *p; p++) {
        if (*p != '/') continue;
        *p = 0;
        if (parents && make_directory(path)) return 1;
#ifndef __286BSD__
        else if (!parents) {
            struct stat info;
            if (lstat(path, &info) || !S_ISDIR(info.st_mode)) return 1;
        }
#endif
        *p = '/';
    }
    if ((mode & S_IFMT) == S_IFDIR) return size || make_directory(path);
    if ((mode & S_IFMT) != S_IFREG) return 1;
    fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0) return failed_open = 1;
    failed = transfer(0, fd, size) || read_exact(header, padding(size));
    if (close(fd)) failed = 1;
    if (!failed && (mode & 0111)) failed = chmod(path, 0755);
    if (failed) unlink(path);
    return failed;
}

static int read_archive(int listing, int parents)
{
    int mode, length, size, links;

    for (;;) {
        if (read_exact(header, HEADER_BYTES) || memcmp(header, "070701", 6) ||
            read_hex(MODE_FIELD, &mode) || read_hex(SIZE_FIELD, &size) ||
            read_hex(NAME_FIELD, &length) || length < 2 || length > PATH_BYTES ||
            read_exact(path, length) || path[length - 1] || (int)strlen(path) != length - 1 ||
            read_exact(header, padding(HEADER_BYTES + length))) return 1;
        if (!strcmp(path, "TRAILER!!!")) return size != 0;
        if (listing) {
            if (puts(path) < 0 || transfer(0, -1, size) ||
                read_exact(header, padding(size))) return 1;
        } else {
            if (!relative_path() || read_hex(LINKS_FIELD, &links) ||
                ((mode & S_IFMT) == S_IFREG && links != 1) ||
                extract(mode, size, parents)) return 1;
        }
    }
}

static int emit_header(int index, int mode, int size)
{
    int length;

    length = strlen(path) + 1;
    memset(header, '0', HEADER_BYTES);
    memcpy(header, "070701", 6);
    hex_field(6, index);
    hex_field(MODE_FIELD, mode);
    hex_field(LINKS_FIELD, 1);
    hex_field(SIZE_FIELD, size);
    hex_field(NAME_FIELD, length);
    return write_exact(1, header, HEADER_BYTES) || write_exact(1, path, length) ||
           write_exact(1, "\0\0\0", padding(HEADER_BYTES + length));
}

static int next_path(void)
{
    int length = 0, byte;

    while ((byte = getchar()) >= 0 && byte != '\n') {
        if (!byte || length >= PATH_BYTES) return -1;
        path[length++] = byte;
    }
    if (byte < 0 && ferror(stdin)) return -1;
    if (byte < 0 && !length) return 0;
    if (length && path[length - 1] == '\r') length--;
    path[length] = 0;
    if (length >= PATH_BYTES || !relative_path() || !strcmp(path, "TRAILER!!!")) return -1;
    return 1;
}

static int write_archive(void)
{
    int mode, size, index = 1;
    int fd, next, failed;

    while ((next = next_path()) > 0) {
        fd = open(path, O_RDONLY);
        if (fd < 0) return failed_open = 1;
        failed = file_info(fd, &mode, &size);
        if (!failed) {
            if ((mode & S_IFMT) == S_IFDIR) {
                mode = S_IFDIR | 0755;
                size = 0;
            } else if ((mode & S_IFMT) == S_IFREG) {
                mode = S_IFREG | ((mode & 0111) ? 0755 : 0644);
            } else failed = 1;
        }
        if (!failed) failed = emit_header(index++, mode, size) || transfer(fd, 1, size);
        if (close(fd) || failed) return 1;
        if (write_exact(1, "\0\0\0", padding(size))) return 1;
    }
    if (next < 0) return 1;
    strcpy(path, "TRAILER!!!");
    return emit_header(0, 0, 0);
}

int main(int argc, char **argv)
{
    int status;

    if (argc == 4 && !strcmp(argv[1], "-o") && !strcmp(argv[2], "-H") &&
        !strcmp(argv[3], "newc")) status = write_archive();
    else if (argc == 2 && !strcmp(argv[1], "-o")) status = write_archive();
    else if (argc == 2 && (!strcmp(argv[1], "-it") || !strcmp(argv[1], "-t")))
        status = read_archive(1, 0);
    else if (argc == 2 && !strcmp(argv[1], "-i")) status = read_archive(0, 0);
    else if (argc == 2 && !strcmp(argv[1], "-id")) status = read_archive(0, 1);
    else {
        fputs("usage: cpio -o [-H newc] | cpio -i[d] | cpio -it\n", stderr);
        return 2;
    }
    if (failed_open) fprintf(stderr, "cpio: cannot open %s\n", path);
    else if (status) fputs("cpio: archive I/O error or unsupported entry\n", stderr);
    return status;
}
