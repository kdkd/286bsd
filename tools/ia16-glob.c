#include <dirent.h>
#include <errno.h>
#include <fnmatch.h>
#include <glob.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define PATH_BYTES 64
#define PATTERN_BYTES (2 * PATH_BYTES)

struct walk {
    glob_t *result;
    size_t capacity;
    int (*report)(const char *, int);
    int match_flags;
    char path[PATH_BYTES + 1];
};

static int add_path(struct walk *walk, const char *path)
{
    glob_t *result = walk->result;
    size_t used = result->gl_offs + result->gl_pathc;
    size_t capacity;
    size_t max_slots = (size_t)-1 / sizeof(char *);
    char **paths;
    char *copy;
    int new_vector;

    if (used > max_slots - 2) return GLOB_NOSPACE;
    if (walk->capacity < used + 2) {
        capacity = walk->capacity > max_slots / 2 ?
            max_slots : walk->capacity * 2;
        if (capacity < used + 2) capacity = used + 2;
        new_vector = result->gl_pathv == NULL;
        paths = realloc(result->gl_pathv, capacity * sizeof(*paths));
        if (!paths) return GLOB_NOSPACE;
        if (new_vector) {
            memset(paths, 0, result->gl_offs * sizeof(*paths));
            paths[used] = NULL;
        }
        result->gl_pathv = paths;
        walk->capacity = capacity;
    }
    copy = strdup(path);
    if (!copy) return GLOB_NOSPACE;
    result->gl_pathv[used] = copy;
    result->gl_pathv[used + 1] = NULL;
    ++result->gl_pathc;
    return 0;
}

/* Remove backslash quoting. During scanning keep quotes except on '/'. */
static void copy_pattern(char *dest, const char *source, int noescape,
    int scan)
{
    while (*source) {
        if (!noescape && source[0] == '\\' && source[1]) {
            if (scan && source[1] != '/') *dest++ = *source;
            ++source;
        }
        *dest++ = *source++;
    }
    *dest = 0;
}

static int path_match(struct walk *walk, size_t used)
{
    struct stat status;
    int directory, slash;
    int result;

    if (used == 0 || stat(walk->path, &status) < 0) return 0;
    directory = (status.st_mode & S_IFMT) == S_IFDIR;
    slash = walk->path[used - 1] == '/';
    if (slash && !directory) return 0;
    if (directory && !slash && (walk->result->gl_flags & GLOB_MARK)) {
        walk->path[used] = '/';
        walk->path[used + 1] = 0;
    }
    result = add_path(walk, walk->path);
    if (result == 0) ++walk->result->gl_matchc;
    return result;
}

static int directory_error(const struct walk *walk, const char *path, int code)
{
    errno = code;
    if (walk->report && walk->report(path, code)) return GLOB_ABORTED;
    return walk->result->gl_flags & GLOB_ERR ? GLOB_ABORTED : 0;
}

static int walk_path(struct walk *, char *, size_t);

static int walk_directory(struct walk *walk, const char *component,
    char *tail, size_t used)
{
    const char *directory = used ? walk->path : ".";
    DIR *stream;
    struct dirent *entry;
    struct stat status;
    size_t length;
    int result = 0;

    errno = 0;
    stream = opendir(directory);
    if (!stream) {
        if (errno == ENOMEM) return GLOB_NOSPACE;
        if (stat(directory, &status) < 0)
            return directory_error(walk, directory, ENOENT);
        if ((status.st_mode & S_IFMT) != S_IFDIR)
            return directory_error(walk, directory, ENOTDIR);
        return directory_error(walk, directory, EIO);
    }
    for (;;) {
        errno = 0;
        entry = readdir(stream);
        if (!entry) {
            if (errno) result = directory_error(walk, directory, errno);
            break;
        }
        if (tail && entry->d_type != DT_DIR) continue;
        length = entry->d_namlen;
        if (length >= PATH_BYTES - used - (tail != NULL)) continue;
        if (fnmatch(component, entry->d_name, walk->match_flags)) continue;
        memcpy(walk->path + used, entry->d_name, length + 1);
        if (tail) {
            walk->path[used + length] = '/';
            result = walk_path(walk, tail, used + length + 1);
        } else {
            result = path_match(walk, used + length);
        }
        walk->path[used] = 0;
        if (result) break;
    }
    closedir(stream);
    return result;
}

static int walk_path(struct walk *walk, char *pattern, size_t used)
{
    char *end, *p;
    int magic, result;

    for (;;) {
        while (*pattern == '/') {
            if (used == PATH_BYTES - 1) return 0;
            walk->path[used++] = *pattern++;
        }
        walk->path[used] = 0;
        if (!*pattern) return path_match(walk, used);

        end = pattern;
        magic = 0;
        while (*end && *end != '/') {
            if (end[0] == '\\' && end[1] && end[1] != '/' &&
                !(walk->match_flags & FNM_NOESCAPE)) {
                end += 2;
                continue;
            }
            if (*end == '*' || *end == '?' || *end == '[') magic = 1;
            ++end;
        }
        if (magic) {
            char saved = *end;
            *end = 0;
            result = walk_directory(walk, pattern, saved ? end + 1 : NULL, used);
            *end = saved;
            return result;
        }
        for (p = pattern; p != end; ++p) {
            if (*p == '\\' && p + 1 != end &&
                !(walk->match_flags & FNM_NOESCAPE)) ++p;
            if (used == PATH_BYTES - 1) return 0;
            walk->path[used++] = *p;
        }
        pattern = end;
    }
}

static int path_order(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

int glob(const char *pattern, int flags, int (*report)(const char *, int),
    glob_t *result)
{
    struct walk walk;
    char mutable_pattern[PATTERN_BYTES];
    char *fallback;
    size_t previous;
    int status = 0;

    if (!(flags & GLOB_APPEND)) {
        result->gl_pathc = 0;
        result->gl_pathv = NULL;
        if (!(flags & GLOB_DOOFFS)) result->gl_offs = 0;
    }
    previous = result->gl_pathc;
    result->gl_matchc = 0;
    result->gl_flags = flags;
    walk.result = result;
    walk.capacity = result->gl_pathv ? result->gl_offs + previous + 1 : 0;
    walk.report = report;
    walk.match_flags = FNM_PERIOD;
    if (flags & GLOB_NOESCAPE) walk.match_flags |= FNM_NOESCAPE;
    if (strlen(pattern) < sizeof(mutable_pattern)) {
        copy_pattern(mutable_pattern, pattern, flags & GLOB_NOESCAPE, 1);
        status = walk_path(&walk, mutable_pattern, 0);
    }
    if (!status && result->gl_pathc == previous) {
        if (!(flags & GLOB_NOCHECK)) return GLOB_NOMATCH;
        fallback = strdup(pattern);
        if (!fallback) {
            errno = ENOMEM;
            return GLOB_NOSPACE;
        }
        copy_pattern(fallback, pattern, flags & GLOB_NOESCAPE, 0);
        status = add_path(&walk, fallback);
        free(fallback);
    }
    if (status == GLOB_NOSPACE) errno = ENOMEM;
    if (!status && !(flags & GLOB_NOSORT)) {
        qsort(result->gl_pathv + result->gl_offs + previous,
            result->gl_pathc - previous, sizeof(char *), path_order);
    }
    return status;
}

void globfree(glob_t *result)
{
    size_t i;

    for (i = 0; i < result->gl_pathc; ++i)
        free(result->gl_pathv[result->gl_offs + i]);
    free(result->gl_pathv);
    result->gl_pathc = 0;
    result->gl_matchc = 0;
    result->gl_pathv = NULL;
}
