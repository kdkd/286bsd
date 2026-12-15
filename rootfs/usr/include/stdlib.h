#ifndef _STDLIB_H_
#define _STDLIB_H_
#include <sys/types.h>
#ifndef NULL
#define NULL 0
#endif
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
int atoi(const char *);
long atol(const char *);
long strtol(const char *, char **, int);
unsigned long strtoul(const char *, char **, int);
char *getenv(const char *);
void *malloc(size_t);
void *calloc(size_t, size_t);
void *realloc(void *, size_t);
void free(void *);
#ifdef __ia16__
void exit(int) __attribute__((__noreturn__));
void abort(void) __attribute__((__noreturn__));
long long atoll(const char *);
long long strtoll(const char *, char **, int);
unsigned long long strtoull(const char *, char **, int);
int abs(int);
long labs(long);
long long llabs(long long);
int atexit(void (*)(void));
#define RAND_MAX 32767
int rand(void);
void srand(unsigned int);
long random(void);
void srandom(unsigned long);
const char *getprogname(void);
void setprogname(const char *);
#ifdef __ia16__
int getloadavg(double [], int);
int system(const char *);
#endif
int setenv(const char *, const char *, int);
int unsetenv(const char *);
int clearenv(void);
extern char *suboptarg;
int getsubopt(char **, char *const *, char **);
int mkstemp(char *);
int mkstemps(char *, int);
char *mkdtemp(char *);
char *realpath(const char *, char *);
void qsort(void *, size_t, size_t, int (*)(const void *, const void *));
void *bsearch(const void *, const void *, size_t, size_t,
    int (*)(const void *, const void *));
#else
void exit(int);
#endif
#endif
