#include <libgen.h>
#include <string.h>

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
