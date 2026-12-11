#include <errno.h>
#include <libgen.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char *last_component(char *path, char **end)
{
    char *last = path + strlen(path);

    while (last > path && last[-1] == '/') --last;
    *end = last;
    while (last > path && last[-1] != '/') --last;
    return last;
}

char *basename(char *path)
{
    char *name, *end;

    if (!path || !*path) return ".";
    name = last_component(path, &end);
    if (end == path) return "/";
    if (*end) *end = '\0';
    return name;
}

char *dirname(char *path)
{
    char *name, *end;

    if (!path || !*path) return ".";
    name = last_component(path, &end);
    if (end == path) return "/";
    if (name == path) return ".";
    while (name > path && name[-1] == '/') --name;
    if (name == path) return "/";
    *name = '\0';
    return path;
}

char *realpath(const char *source, char *destination)
{
    char path[PATH_MAX];
    struct stat info;
    const char *component;
    size_t used, length;

    if (!source || !*source) {
        errno = source ? ENOENT : EINVAL;
        return NULL;
    }
    if (*source == '/') {
        path[0] = '/';
        path[1] = '\0';
    } else if (!getcwd(path, sizeof(path))) {
        errno = ENOENT;
        return NULL;
    }
    used = strlen(path);
    while (*source) {
        if (*source == '/') {
            ++source;
            continue;
        }
        component = source;
        length = 0;
        while (*source && *source != '/') {
            ++source;
            if (++length == PATH_MAX) {
                errno = ENAMETOOLONG;
                return NULL;
            }
        }
        if (component[0] == '.' && length == 1) continue;
        if (component[0] == '.' && length == 2 && component[1] == '.') {
            while (used > 1 && path[used - 1] != '/') --used;
            if (used > 1) --used;
            path[used] = '\0';
            continue;
        }
        if (used + (used > 1) + length >= sizeof(path)) {
            errno = ENAMETOOLONG;
            return NULL;
        }
        if (used > 1) path[used++] = '/';
        memcpy(path + used, component, length);
        used += length;
        path[used] = '\0';
        if (*source) {
            if (stat(path, &info)) {
                errno = ENOENT;
                return NULL;
            }
            if ((info.st_mode & S_IFMT) != S_IFDIR) {
                errno = ENOTDIR;
                return NULL;
            }
        }
    }
    if (stat(path, &info)) {
        errno = ENOENT;
        return NULL;
    }
    if (!destination) {
        destination = malloc(used + 1);
        if (!destination) {
            errno = ENOMEM;
            return NULL;
        }
    }
    memcpy(destination, path, used + 1);
    return destination;
}
