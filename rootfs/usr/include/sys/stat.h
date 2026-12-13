#ifndef _SYS_STAT_H_
#define _SYS_STAT_H_

#define S_IFMT  0170000
#define S_IFIFO 0010000
#define S_IFCHR 0020000
#define S_IFDIR 0040000
#define S_IFREG 0100000

struct stat {
    unsigned int st_mode;
    unsigned long st_size;
};

int stat(const char *, struct stat *);
int fstat(int, struct stat *);
int mkdir(const char *, unsigned int);
int chmod(const char *, unsigned int);

#endif
