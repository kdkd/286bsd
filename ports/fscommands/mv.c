#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static int
move_into(const char *source, const char *directory)
{
    const char *name;
    char target[PATH_MAX];
    size_t prefix, length;

    length = strlen(source);
    while (length && source[length - 1] == '/')
        --length;
    name = source + length;
    while (name > source && name[-1] != '/')
        --name;
    length -= name - source;
    prefix = strlen(directory);
    if (!length || !prefix || prefix >= sizeof(target))
        return -1;
    memcpy(target, directory, prefix);
    if (target[prefix - 1] != '/')
        target[prefix++] = '/';
    if (length >= sizeof(target) - prefix)
        return -1;
    memcpy(target + prefix, name, length);
    target[prefix + length] = '\0';
    return rename(source, target);
}

int
main(int argc, char **argv)
{
    const char *destination;
    struct stat info;
    int arg = 1, directory, result, failed = 0;

    for (; arg < argc && argv[arg][0] == '-' && argv[arg][1]; ++arg) {
        if (!strcmp(argv[arg], "--")) {
            ++arg;
            break;
        }
        if (strcmp(argv[arg], "-f"))
            goto usage;
    }
    if (argc - arg < 2)
        goto usage;

    destination = argv[argc - 1];
    directory = stat(destination, &info) == 0 && S_ISDIR(info.st_mode);
    if (argc - arg > 2 && !directory) {
        fprintf(stderr, "mv: %s: not a directory\n", destination);
        return 1;
    }
    for (; arg < argc - 1; ++arg) {
        result = directory ? move_into(argv[arg], destination) : rename(argv[arg], destination);
        if (result < 0) {
            fprintf(stderr, "mv: cannot move %s to %s\n", argv[arg], destination);
            failed = 1;
        }
    }
    return failed;

usage:
    fputs("usage: mv [-f] source ... destination\n", stderr);
    return 1;
}
