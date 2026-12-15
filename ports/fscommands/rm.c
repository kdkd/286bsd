#include <errno.h>
#include <fts.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int force;

static int
failure(const char *path, const char *reason)
{
    fprintf(stderr, "rm: %s: %s\n", path, reason);
    return 1;
}

static int
remove_file(const char *path)
{
    struct stat info;

    if (unlink(path) == 0)
        return 0;
    if (strlen(path) >= PATH_MAX)
        return failure(path, "pathname too long");
    if (stat(path, &info) < 0)
        return force ? 0 : failure(path, "no such file");
    return failure(path, S_ISDIR(info.st_mode) ? "is a directory" : "cannot remove");
}

static int
remove_tree(char **paths)
{
    FTS *tree;
    FTSENT *entry;
    int failed = 0;

    tree = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
    if (!tree)
        return failure(paths[0], "cannot start directory traversal");
    while ((entry = fts_read(tree)) != NULL) {
        switch (entry->fts_info) {
        case FTS_D:
            if (entry->fts_level == FTS_ROOTLEVEL &&
                (!strcmp(entry->fts_name, ".") || !strcmp(entry->fts_name, "..") ||
                 !strcmp(entry->fts_name, "/"))) {
                entry->fts_number = 1;
                fts_set(tree, entry, FTS_SKIP);
                failed |= failure(entry->fts_path, "refusing to remove this directory");
            }
            break;
        case FTS_DP:
            if (!entry->fts_number && rmdir(entry->fts_accpath) < 0)
                failed |= failure(entry->fts_path, "cannot remove directory");
            break;
        case FTS_NS:
            if (entry->fts_errno != ENOENT)
                failed |= failure(entry->fts_path, "cannot access");
            else if (!force)
                failed |= failure(entry->fts_path, "no such file");
            break;
        case FTS_ERR:
        case FTS_DNR:
            failed |= failure(entry->fts_path, "cannot read directory");
            break;
        default:
            failed |= remove_file(entry->fts_accpath);
            break;
        }
    }
    if (errno)
        failed |= failure(paths[0], "cannot finish directory traversal");
    fts_close(tree);
    return failed;
}

int
main(int argc, char **argv)
{
    const char *option;
    int arg = 1, recurse = 0, failed = 0;

    for (; arg < argc && argv[arg][0] == '-' && argv[arg][1]; ++arg) {
        option = argv[arg] + 1;
        if (option[0] == '-' && !option[1]) {
            ++arg;
            break;
        }
        for (; *option; ++option) {
            if (*option == 'f')
                force = 1;
            else if (*option == 'R' || *option == 'r')
                recurse = 1;
            else
                goto usage;
        }
    }
    if (arg == argc) {
        if (force)
            return 0;
        goto usage;
    }
    if (recurse)
        return remove_tree(argv + arg);
    for (; arg < argc; ++arg)
        failed |= remove_file(argv[arg]);
    return failed;

usage:
    fputs("usage: rm [-fRr] file ...\n", stderr);
    return 1;
}
