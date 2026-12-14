#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#define PATH_BYTES 64
#define ENTRY_BYTES 72

static char *type_name(int type)
{
    if (type == S_IFDIR) return "dir";
    if (type == S_IFREG) return "file";
    if (type == S_IFCHR) return "char";
    if (type == S_IFIFO) return "fifo";
    return 0;
}

/* Divide a little-endian size by ten in place. Each step fits in an int. */
static void size_text(unsigned char *size, char *digits)
{
    unsigned char part[4];
    int at = 10, i, value, remainder;

    memcpy(part, size, 4);
    digits[at] = 0;
    do {
        remainder = 0;
        for (i = 3; i >= 0; i--) {
            value = remainder * 256 + part[i];
            part[i] = value / 10;
            remainder = value % 10;
        }
        digits[--at] = '0' + remainder;
    } while (part[0] || part[1] || part[2] || part[3]);
    memmove(digits, digits + at, 11 - at);
}

static int name_byte(int ch)
{
    return isalnum(ch) || ch == '.' || ch == '_' || ch == '-';
}

static int print_entry(char *name, unsigned char *st)
{
    char escaped[4 * (PATH_BYTES - 1) + 1];
    char digits[11];
    int mode = (st[1] & 0xf0) << 8;
    char *type = type_name(mode);
    int ch, used = 0;

    if (!type) return 1;
    while ((ch = *name++ & 255)) {
        if (name_byte(ch)) {
            escaped[used++] = ch;
        } else {
            escaped[used++] = 92;
            escaped[used++] = '0' + (ch >> 6);
            escaped[used++] = '0' + ((ch >> 3) & 7);
            escaped[used++] = '0' + (ch & 7);
        }
    }
    escaped[used] = 0;
    if (mode == S_IFREG) {
        size_text(st + 2, digits);
        return printf("%s type=%s size=%s\n", escaped, type, digits) < 0;
    }
    return printf("%s type=%s\n", escaped, type) < 0;
}

static int walk_tree(int dirs)
{
    char path[PATH_BYTES];
    char entry[ENTRY_BYTES];
    unsigned char st[6];
    int parent[PATH_BYTES + 2];
    int fd, size, count, length, is_dir;
    int depth = 0;
    int used = 1;
    int cursor = 2;

    strcpy(path, ".");
    if (stat(path, st) || print_entry(path, st)) return 1;
    fd = open(path, O_RDONLY);
    if (fd < 0 || lseek(fd, cursor, SEEK_SET) < 0) return 1;
    for (;;) {
        /* The smallest successful buffer holds one complete record. */
        for (size = 12; size <= ENTRY_BYTES; size += 4) {
            count = getdirentries(fd, entry, size, &parent[PATH_BYTES]);
            if (count >= 0) break;
        }
        if (count < 0) return 1;
        if (count) {
            length = entry[7];
            if (used + length + 1 >= PATH_BYTES) return 1;
            path[used] = '/';
            memcpy(path + used + 1, entry + 8, length + 1);
            if (stat(path, st)) return 1;
            is_dir = (st[1] & 0xf0) == 64;
            if (!dirs || is_dir) {
                if (print_entry(entry + 8, st)) return 1;
            }
            if (!is_dir) continue;
            /* Save the directory cursor so depth does not consume fds. */
            cursor = lseek(fd, 0, SEEK_CUR);
            if (cursor < 0 || close(fd)) return 1;
            parent[depth++] = used;
            parent[depth++] = cursor;
            used += length + 1;
            cursor = 2;
        } else {
            if (close(fd) || puts("..") < 0) return 1;
            if (!depth) return 0;
            cursor = parent[--depth];
            used = parent[--depth];
            path[used] = 0;
        }
        fd = open(path, O_RDONLY);
        if (fd < 0 || lseek(fd, cursor, SEEK_SET) < 0) return 1;
    }
}

static int usage(void)
{
    fputs("usage: mtree -c [-d] [-p path]\n", stderr);
    return 1;
}

int main(int argc, char **argv)
{
    int ch, create = 0, dirs = 0;
    char *root = ".";

    opterr = 0;
    while ((ch = getopt(argc, argv, "cdp:")) != -1) {
        if (ch == 'c') create = 1;
        else if (ch == 'd') dirs = 1;
        else if (ch == 'p') root = optarg;
        else return usage();
    }
    if (!create || optind != argc) return usage();
    if (chdir(root) || walk_tree(dirs)) {
        fputs("mtree: could not read tree or write specification\n", stderr);
        return 1;
    }
    return 0;
}
