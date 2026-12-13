#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef __286BSD__
#include <stdio.h>
#define PATH_MAX 64
#else
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#endif

enum { PATH_OK, PATH_MISSING, PATH_NOT_DIR, PATH_LONG };

static int path_type(char *path)
{
#ifdef __286BSD__
    int info[3];

    if (stat(path, info)) return 0;
    return info[0] & S_IFMT;
#else
    struct stat info;

    if (stat(path, &info)) return 0;
    return info.st_mode & S_IFMT;
#endif
}

static int canonical_path(const char *source, char *path)
{
    const char *component;
    int used, length, type;

    if (!*source) return PATH_MISSING;
    if (*source=='/') {
        path[0]='/';
        path[1]=0;
    } else if (!getcwd(path, PATH_MAX)) {
        return PATH_MISSING;
    }
    used=strlen(path);
    while (*source) {
        if (*source=='/') {
            source++;
            continue;
        }
        component=source;
        length=0;
        while (*source && *source!='/') {
            source++;
            length++;
            if (length==PATH_MAX) return PATH_LONG;
        }
        if (component[0]=='.' && length==1) continue;
        if (component[0]=='.' && length==2 && component[1]=='.') {
            while (used>1 && path[used-1]!='/') used--;
            if (used>1) used--;
            path[used]=0;
            continue;
        }
        if (used+(used>1)+length>=PATH_MAX) return PATH_LONG;
        if (used>1) path[used++]='/';
        memcpy(path+used, component, length);
        used+=length;
        path[used]=0;
        if (*source) {
            type=path_type(path);
            if (!type) return PATH_MISSING;
            if (type!=S_IFDIR) return PATH_NOT_DIR;
        }
    }
    if (!path_type(path)) return PATH_MISSING;
    return PATH_OK;
}

#ifdef __286BSD__
int main(int argc, char **argv)
{
    char path[PATH_MAX];
    char *source, *message;
    int option, quiet=0, status=0, next, result;

    opterr=0;
    while ((option=getopt(argc, argv, "q"))!=-1) {
        if (option!='q') {
            fputs("usage: realpath [-q] [path ...]\r\n", stderr);
            return 1;
        }
        quiet=1;
    }
    next=optind;
    do {
        source=".";
        if (next<argc) source=argv[next++];
        result=canonical_path(source, path);
        if (result==PATH_OK) {
            puts(path);
        } else {
            status=1;
            if (quiet) continue;
            message="No such file or directory";
            if (result==PATH_NOT_DIR) message="Not a directory";
            if (result==PATH_LONG) message="File name too long";
            fputs("realpath: ", stderr);
            fputs(source, stderr);
            fputs(": ", stderr);
            fputs(message, stderr);
            fputs("\r\n", stderr);
        }
    } while (next<argc);
    return status;
}
#else
char *realpath(const char *source, char *destination)
{
    char path[PATH_MAX];
    int result;
    size_t bytes;

    if (!source) {
        errno=EINVAL;
        return NULL;
    }
    result=canonical_path(source, path);
    if (result!=PATH_OK) {
        errno=result==PATH_LONG ? ENAMETOOLONG : result==PATH_NOT_DIR ? ENOTDIR : ENOENT;
        return NULL;
    }
    bytes=strlen(path)+1;
    if (!destination) {
        destination=malloc(bytes);
        if (!destination) {
            errno=ENOMEM;
            return NULL;
        }
    }
    return memcpy(destination, path, bytes);
}
#endif
