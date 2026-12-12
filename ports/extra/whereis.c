#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define BINARIES 1
#define MANUALS 2
#define SOURCES 4

static int paths(char *list, char *name, char *suffix, int mode, int output)
{
    char path[64];
    int info[3], size, count = 0;

    while (*list) {
        /* Packed executables can report a file type alone. */
        size = snprintf(path, sizeof path, "%s/%s%s", list, name, suffix);
        if (size > 0 && size < sizeof path && !stat(path, info) &&
            (info[0] & S_IFMT) == (mode & S_IFMT) &&
            (!(mode & 0111) || !(info[0] & 0777) || (info[0] & 0111))) {
            if (output) printf(" %s", path);
            count++;
            if (mode == (S_IFREG | 0111)) break;
        }
        list += strlen(list) + 1;
    }
    return count;
}

static int search(char *name, int types, int output)
{
    char *bin = "/bin\0/sbin\0/usr/bin\0/usr/sbin\0/usr/local/bin\0/spool/bin\0";
    char *man1 = "/usr/man/man1\0/usr/share/man/man1\0";
    char *man5 = "/usr/man/man5\0/usr/share/man/man5\0";
    char *man6 = "/usr/man/man6\0/usr/share/man/man6\0";
    char *man8 = "/usr/man/man8\0/usr/share/man/man8\0";
    char *source = "/usr/src/bin\0/usr/src/usr.bin\0/usr/src/sbin\0/usr/src/usr.sbin\0"
        "/usr/src/freebsd-2.2.8/bin\0/usr/src/freebsd-2.2.8/usr.bin\0";
    char *ports = "/usr/src/ports\0/usr/src/ports/extra\0/usr/src/ports/games\0";
    int matches, unusual = 0;

    if (types & BINARIES) {
        if (!paths(bin, name, "", S_IFREG | 0111, output)) unusual = 1;
    }
    if (types & MANUALS) {
        matches = paths(man1, name, ".1", S_IFREG, output);
        matches += paths(man5, name, ".5", S_IFREG, output);
        matches += paths(man6, name, ".6", S_IFREG, output);
        matches += paths(man8, name, ".8", S_IFREG, output);
        if (matches != 1) unusual = 1;
    }
    if (types & SOURCES) {
        matches = paths(source, name, "", S_IFDIR, output);
        matches += paths(ports, name, ".c", S_IFREG, output);
        matches += paths(ports, name, ".s", S_IFREG, output);
        if (matches != 1) unusual = 1;
    }
    return unusual;
}

int main(int argc, char **argv)
{
    char *name, *base;
    int flags = 0, unusual = 0, option;

    opterr = 0;
    while ((option = getopt(argc, argv, "bmsu")) != -1) {
        if (option == 'b') flags |= BINARIES;
        else if (option == 'm') flags |= MANUALS;
        else if (option == 's') flags |= SOURCES;
        else if (option == 'u') unusual = 1;
        else break;
    }
    if (option != -1 || optind >= argc) {
        fputs("usage: whereis [-bmsu] name ...\n", stderr);
        return 2;
    }
    if (!flags) flags = BINARIES | MANUALS | SOURCES;
    while (optind < argc) {
        name = argv[optind++];
        base = strrchr(name, '/');
        if (base) name = base + 1;
        if (!*name) continue;
        if (unusual) {
            if (search(name, flags, 0)) printf("%s:\n", name);
        } else {
            printf("%s:", name);
            search(name, flags, 1);
            puts("");
        }
    }
    return 0;
}
