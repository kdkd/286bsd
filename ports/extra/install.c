#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PATH_BYTES 64
#define COMPARE_BYTES 128
#define UNCHANGED 2

static int failure(char *message, char *path)
{
    write(2, "install: ", 9);
    write(2, message, strlen(message));
    write(2, path, strlen(path));
    write(2, "\r\n", 2);
    return 1;
}

static int is_directory(char *path)
{
    int info[3];

    return stat(path, info) == 0 && (info[0] & S_IFMT) == S_IFDIR;
}

static int ensure_dir(char *path)
{
    if (is_directory(path)) return 0;
    if (!mkdir(path, 0755)) return 0;
    return !is_directory(path);
}

static int make_tree(char *path)
{
    int i, bad;

    if (!path[0] || strlen(path) >= PATH_BYTES) return 1;
    for (i = 1; path[i]; i++) {
        if (path[i] == '/' && path[i - 1] != '/') {
            path[i] = 0;
            bad = ensure_dir(path);
            path[i] = '/';
            if (bad) return 1;
        }
    }
    if (path[i - 1] == '/') return 0;
    return ensure_dir(path);
}

static int target_path(char *path, char *destination, char *source, int directory)
{
    int n = strlen(destination), start = 0, i;

    if (!n || n >= PATH_BYTES) return 1;
    memcpy(path, destination, n + 1);
    if (!directory) return 0;
    for (i = 0; source[i]; i++) {
        if (source[i] == '/') start = i + 1;
    }
    if (start == i) return 1;
    if (path[n - 1] != '/') {
        if (n == PATH_BYTES - 1) return 1;
        path[n++] = '/';
    }
    if (n + i - start >= PATH_BYTES) return 1;
    memcpy(&path[n], &source[start], i - start + 1);
    return 0;
}

/* Place the temporary file on the destination filesystem for rename. */
static int open_temp(char *temp, char *path)
{
    char *hex = "0123456789abcdef";
    int i, prefix = 0, pid = getpid(), fd;

    for (i = 0; path[i]; i++) {
        if (path[i] == '/') prefix = i + 1;
    }
    if (prefix + 7 >= PATH_BYTES) return -1;
    memcpy(temp, path, prefix);
    memcpy(&temp[prefix], ".i00000", 8);
    for (i = 0; i < 4; i++) {
        temp[prefix + 2 + i] = hex[pid & 15];
        pid = pid >> 4;
    }
    for (i = 0; i < 16; i++) {
        temp[prefix + 6] = hex[i];
        fd = open(temp, O_WRONLY | O_CREAT | O_EXCL, 0644);
        if (fd >= 0) return fd;
    }
    return -1;
}

static int transfer(int in, int out)
{
    unsigned char buffer[256];
    int got, at, sent;

    while ((got = read(in, buffer, sizeof(buffer))) > 0) {
        at = 0;
        while (at < got) {
            sent = write(out, &buffer[at], got - at);
            if (sent < 1) return 1;
            at += sent;
        }
    }
    return got < 0;
}

/* A regular-file read may stop at a disk buffer boundary. */
static int compare_block(int fd, unsigned char *buffer)
{
    int used = 0, got;

    while (used < COMPARE_BYTES) {
        got = read(fd, &buffer[used], COMPARE_BYTES - used);
        if (got < 0) return -1;
        if (!got) break;
        used += got;
    }
    return used;
}

static int same_file(int in, int other)
{
    unsigned char source[COMPARE_BYTES], target[COMPARE_BYTES];
    int n;

    for (;;) {
        n = compare_block(in, source);
        if (n < 0) return -1;
        if (compare_block(other, target) != n) return 0;
        if (!n) return 1;
        if (memcmp(source, target, n)) return 0;
    }
}

static int install_file(char *source, char *path, int compare, int mode)
{
    char temp[PATH_BYTES];
    int info[3], in, out, bad, equal;

    if (stat(source, info) ||
        ((info[0] & S_IFMT) != S_IFREG && strcmp(source, "/dev/null")))
        return failure("cannot read ", source);
    in = open(source, O_RDONLY);
    if (in < 0) return failure("cannot read ", source);
    if (compare) {
        out = open(path, O_RDONLY);
        if (out >= 0) {
            equal = same_file(in, out);
            close(out);
            if (equal > 0) {
                close(in);
                if (mode && chmod(path, mode)) return failure("cannot set mode on ", path);
                return UNCHANGED;
            }
            if (equal < 0 || (strcmp(source, "/dev/null") && lseek(in, 0, SEEK_SET) != 0)) {
                close(in);
                return failure("cannot read ", source);
            }
        }
    }
    out = open_temp(temp, path);
    if (out < 0) {
        close(in);
        return failure("cannot create temporary file for ", path);
    }
    bad = transfer(in, out);
    if (close(out)) bad = 1;
    close(in);
    if (!bad && mode) bad = chmod(temp, mode);
    if (!bad && !rename(temp, path)) return 0;
    unlink(temp);
    return failure("cannot install ", path);
}

static int install_usage(void)
{
    char *usage = "usage: install [-Ccv] [-m 644|755] SRC ... DEST | install -d [-m 755] [-v] DIR ...\r\n";

    write(2, usage, strlen(usage));
    return 2;
}

int main(int argc, char **argv)
{
    char path[PATH_BYTES], *destination, *value;
    int ch, i, tree = 0, directory, verbose = 0, compare = 0, mode = 0;

    while ((ch = getopt(argc, argv, "Ccdm:v")) != -1) {
        if (ch == 'd') tree = 1;
        else if (ch == 'C') compare = 1;
        else if (ch == 'v') verbose = 1;
        else if (ch == 'm') {
            value = optarg;
            if (*value == '0') value++;
            if (!strcmp(value, "644")) mode = 0644;
            else if (!strcmp(value, "755")) mode = 0755;
            else return install_usage();
        }
        else if (ch != 'c') return install_usage();
    }
    if (tree && optind < argc) {
        if (compare || mode == 0644) return install_usage();
        for (i = optind; i < argc; i++) {
            if (make_tree(argv[i])) return failure("cannot create directory ", argv[i]);
            if (verbose) puts(argv[i]);
        }
        return 0;
    }
    if (argc - optind < 2) return install_usage();
    destination = argv[argc - 1];
    directory = is_directory(destination);
    if (!directory && argc - optind > 2) return failure("not a directory: ", destination);
    for (i = optind; i < argc - 1; i++) {
        if (target_path(path, destination, argv[i], directory)) return failure("invalid destination ", destination);
        ch = install_file(argv[i], path, compare, mode);
        if (ch == 1) return 1;
        if (!ch && verbose) puts(path);
    }
    return 0;
}
