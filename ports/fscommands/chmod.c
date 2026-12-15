#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

int
main(int argc, char **argv)
{
    const char *mode;
    int arg = 1, permissions, failed = 0;

    if (arg < argc && !strcmp(argv[arg], "--"))
        ++arg;
    if (argc - arg < 2)
        goto usage;
    mode = argv[arg++];
    if (!strcmp(mode, "755") || !strcmp(mode, "0755") ||
        !strcmp(mode, "+x") || !strcmp(mode, "a+x"))
        permissions = 0755;
    else if (!strcmp(mode, "644") || !strcmp(mode, "0644") ||
        !strcmp(mode, "-x") || !strcmp(mode, "a-x"))
        permissions = 0644;
    else
        goto usage;

    for (; arg < argc; ++arg) {
        if (chmod(argv[arg], permissions) < 0) {
            fprintf(stderr, "chmod: %s: cannot change mode\n", argv[arg]);
            failed = 1;
        }
    }
    return failed;

usage:
    fputs("usage: chmod 644|755|+x|-x file ...\n", stderr);
    return 1;
}
