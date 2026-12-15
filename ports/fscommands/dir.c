#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int
make_directory(const char *path, int existing_ok)
{
    struct stat info;

    if (existing_ok && stat(path, &info) == 0)
        return S_ISDIR(info.st_mode) ? 0 : -1;
    if (mkdir(path, 0777) == 0)
        return 0;
    return existing_ok && stat(path, &info) == 0 && S_ISDIR(info.st_mode) ? 0 : -1;
}

static int
make_parents(const char *name)
{
    char path[PATH_MAX], *end;
    size_t length = strlen(name);

    if (!length || length >= sizeof(path))
        return -1;
    memcpy(path, name, length + 1);
    for (end = path + 1; *end; ++end) {
        if (*end != '/' || end[-1] == '/')
            continue;
        *end = '\0';
        if (make_directory(path, 1) < 0)
            return -1;
        *end = '/';
    }
    return make_directory(path, 1);
}

int
main(int argc, char **argv)
{
    const char *command = strrchr(argv[0], '/');
    int removing, parents = 0, next = 1, failed = 0, status;

    command = command ? command + 1 : argv[0];
    removing = !strcmp(command, "rmdir");
    if (!removing && next < argc && !strcmp(argv[next], "-p")) {
        parents = 1;
        ++next;
    }
    if (next < argc && !strcmp(argv[next], "--"))
        ++next;
    else if (next < argc && argv[next][0] == '-' && argv[next][1])
        next = argc;
    if (next == argc) {
        fputs(removing ? "usage: rmdir directory ...\n" : "usage: mkdir [-p] directory ...\n", stderr);
        return 1;
    }
    for (; next < argc; ++next) {
        if (removing)
            status = rmdir(argv[next]);
        else if (parents)
            status = make_parents(argv[next]);
        else
            status = make_directory(argv[next], 0);
        if (status < 0) {
            fprintf(stderr, "%s: %s: cannot %s directory\n", command,
                argv[next], removing ? "remove" : "create");
            failed = 1;
        }
    }
    return failed;
}
