#ifndef _286BSD_GLOB_H_
#define _286BSD_GLOB_H_

#include <sys/types.h>

typedef struct {
    size_t gl_pathc;
    size_t gl_matchc;
    size_t gl_offs;
    int gl_flags;
    char **gl_pathv;
} glob_t;

#define GLOB_APPEND   0x0001
#define GLOB_DOOFFS   0x0002
#define GLOB_ERR      0x0004
#define GLOB_MARK     0x0008
#define GLOB_NOCHECK  0x0010
#define GLOB_NOSORT   0x0020
#define GLOB_NOESCAPE 0x2000

#define GLOB_NOSPACE (-1)
#define GLOB_ABORTED (-2)
#define GLOB_NOMATCH (-3)

int glob(const char *, int, int (*)(const char *, int), glob_t *);
void globfree(glob_t *);

#endif
