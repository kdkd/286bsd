#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static int all, almost_all, directory, inode, slash, reverse;

static int
visible(const struct dirent *entry)
{
    const char *name = entry->d_name;

    return all || name[0] != '.' ||
        (almost_all && strcmp(name, ".") && strcmp(name, ".."));
}

static int
file_number(const char *path, unsigned long *number)
{
    char *absolute, *separator, *name;
    struct dirent *entry;
    DIR *parent;
    int fat, found = 0;

    absolute = realpath(path, NULL);
    if (!absolute)
        return -1;
    if (!strcmp(absolute, "/")) {
        *number = 1;
        free(absolute);
        return 0;
    }

    /* Read the file number from the parent directory. */
    fat = !strncmp(absolute, "/mnt/dos/", 9) || !strncmp(absolute, "/dos/", 5);
    separator = strrchr(absolute, '/');
    name = separator + 1;
    *separator = '\0';
    parent = opendir(separator == absolute ? "/" : absolute);
    if (parent) {
        while ((entry = readdir(parent)) != NULL) {
            if (!(fat ? strcasecmp(entry->d_name, name) : strcmp(entry->d_name, name))) {
                *number = entry->d_fileno;
                found = 1;
                break;
            }
        }
        closedir(parent);
    }
    free(absolute);
    return found ? 0 : -1;
}

static void
show(const char *name, unsigned long number, int is_directory)
{
    if (inode)
        printf("%lu ", number);
    fputs(name, stdout);
    if (slash && is_directory && name[strlen(name) - 1] != '/')
        putchar('/');
    putchar('\n');
}

static int
list(const char *path, int heading)
{
    struct dirent **entries, *entry;
    struct stat info;
    unsigned long number = 0;
    int count, i, is_directory;

    if (stat(path, &info) < 0)
        goto failure;
    is_directory = S_ISDIR(info.st_mode);
    if (directory || !is_directory) {
        if (inode && file_number(path, &number) < 0)
            goto failure;
        show(path, number, is_directory);
        return 0;
    }

    count = scandir(path, &entries, visible, alphasort);
    if (count < 0)
        goto failure;
    if (heading)
        printf("%s:\n", path);
    for (i = 0; i < count; ++i) {
        entry = entries[reverse ? count - i - 1 : i];
        show(entry->d_name, entry->d_fileno, entry->d_type == DT_DIR);
        free(entry);
    }
    free(entries);
    return 0;

failure:
    fprintf(stderr, "ls: %s: cannot list\n", path);
    return 1;
}

int
main(int argc, char **argv)
{
    int arg = 1, result = 0, heading;
    const char *option;

    for (; arg < argc && argv[arg][0] == '-' && argv[arg][1]; ++arg) {
        option = argv[arg] + 1;
        if (option[0] == '-' && !option[1]) {
            ++arg;
            break;
        }
        for (; *option; ++option) {
            switch (*option) {
            case '1': break;
            case 'A': all = 0; almost_all = 1; break;
            case 'a': all = 1; break;
            case 'd': directory = 1; break;
            case 'i': inode = 1; break;
            case 'p': slash = 1; break;
            case 'r': reverse = 1; break;
            default:
                fputs("usage: ls [-1Aadipr] [file ...]\n", stderr);
                return 1;
            }
        }
    }
    if (arg == argc)
        return list(".", 0);
    heading = argc - arg > 1;
    for (; arg < argc; ++arg)
        result |= list(argv[arg], heading);
    return result;
}
