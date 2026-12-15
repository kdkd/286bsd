#ifndef _SYS_STAT_H
#define _SYS_STAT_H

#define S_IFMT  0170000
#define S_IFIFO 0010000
#define S_IFCHR 0020000
#define S_IFDIR 0040000
#define S_IFREG 0100000
#define S_IFSOCK 0140000

struct stat {
    int st_mode;
    int st_size[2];
};

int stat(char *path, struct stat *info);
int fstat(int fd, struct stat *info);

#endif
