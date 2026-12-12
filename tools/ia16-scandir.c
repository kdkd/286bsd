#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

int
alphasort(const struct dirent **a, const struct dirent **b)
{
    return strcmp((*a)->d_name, (*b)->d_name);
}

int
scandir(const char *path, struct dirent ***names,
    int (*select_entry)(const struct dirent *),
    int (*compare)(const struct dirent **, const struct dirent **))
{
    DIR *dir;
    struct dirent **list = NULL, **larger, *entry, *copy;
    const struct dirent *existing, *added;
    size_t count = 0, capacity = 0, next, low, high, middle;
    int saved_errno = errno, failure;

    errno = 0;
    dir = opendir(path);
    if (!dir) {
        if (!errno) errno = EIO;
        return -1;
    }
    for (;;) {
        errno = 0;
        entry = readdir(dir);
        if (!entry) {
            failure = errno;
            break;
        }
        if (select_entry && !select_entry(entry)) continue;
        if (count == capacity) {
            next = capacity ? capacity * 2 : 8;
            if (next > INT_MAX) next = INT_MAX;
            if (next == count || next > (size_t)-1 / sizeof(*list)) {
                failure = EOVERFLOW;
                break;
            }
            larger = realloc(list, next * sizeof(*list));
            if (!larger) {
                failure = ENOMEM;
                break;
            }
            list = larger;
            capacity = next;
        }
        copy = calloc(1, sizeof(*copy));
        if (!copy) {
            failure = ENOMEM;
            break;
        }
        memcpy(copy, entry, entry->d_reclen);
        low = count;
        if (compare) {
            added = copy;
            low = 0;
            high = count;
            /* Insert after existing equal names and preserve their order. */
            while (low < high) {
                middle = low + (high - low) / 2;
                existing = list[middle];
                if (compare(&existing, &added) <= 0)
                    low = middle + 1;
                else
                    high = middle;
            }
            if (low < count)
                memmove(list + low + 1, list + low, (count - low) * sizeof(*list));
        }
        list[low] = copy;
        ++count;
    }
    if (closedir(dir) && !failure) failure = EIO;
    if (failure) {
        while (count) free(list[--count]);
        free(list);
        errno = failure;
        return -1;
    }
    *names = list;
    errno = saved_errno;
    return (int)count;
}
