#ifndef _STRING_H_
#define _STRING_H_
#include <sys/types.h>
size_t strlen(const char *);
int strcmp(const char *, const char *);
int strncmp(const char *, const char *, size_t);
char *strchr(const char *, int);
char *strrchr(const char *, int);
#endif
