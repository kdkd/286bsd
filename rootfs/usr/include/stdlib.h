#ifndef _STDLIB_H_
#define _STDLIB_H_
#include <sys/types.h>
#define NULL 0
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
int atoi(const char *);
char *getenv(const char *);
void *malloc(size_t);
void *calloc(size_t, size_t);
void *realloc(void *, size_t);
void free(void *);
void exit(int);
#endif
