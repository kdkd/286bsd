#ifndef _DIRENT_H_
#define _DIRENT_H_

#include <sys/dirent.h>

typedef struct bsd_dir DIR;

DIR *opendir(const char *);
struct dirent *readdir(DIR *);
int closedir(DIR *);
int dirfd(DIR *);
void rewinddir(DIR *);

#endif
