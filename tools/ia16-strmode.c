#include <string.h>
#include <sys/stat.h>

void strmode(mode_t mode, char *result)
{
    /* The high four mode bits select the file type character. */
    static const char types[] = "?pc?d?b?-?l?s?w?";
    char *permission = result + 1;
    int shift;

    result[0] = types[(mode & S_IFMT) >> 12];
    for (shift = 6; shift >= 0; shift -= 3) {
        unsigned int bits = (mode >> shift) & S_IRWXO;

        *permission++ = bits & S_IROTH ? 'r' : '-';
        *permission++ = bits & S_IWOTH ? 'w' : '-';
        *permission++ = bits & S_IXOTH ? 'x' : '-';
    }

    if (mode & S_ISUID) result[3] = mode & S_IXUSR ? 's' : 'S';
    if (mode & S_ISGID) result[6] = mode & S_IXGRP ? 's' : 'S';
    if (mode & S_ISVTX) result[9] = mode & S_IXOTH ? 't' : 'T';
    result[10] = ' ';
    result[11] = 0;
}
