#ifndef _STRING_H_
#define _STRING_H_
#include <sys/types.h>
size_t strlen(const char *);
int strcmp(const char *, const char *);
int strncmp(const char *, const char *, size_t);
char *strchr(const char *, int);
char *strrchr(const char *, int);
char *strstr(const char *, const char *);
size_t strspn(const char *, const char *);
size_t strcspn(const char *, const char *);
char *strpbrk(const char *, const char *);
char *strsep(char **, const char *);
char *strtok(char *, const char *);
char *strtok_r(char *, const char *, char **);
char *strcpy(char *, const char *);
char *strcat(char *, const char *);
char *strncpy(char *, const char *, size_t);
char *strncat(char *, const char *, size_t);
size_t strlcpy(char *, const char *, size_t);
char *strdup(const char *);
char *strndup(const char *, size_t);
void *memchr(const void *, int, size_t);
int memcmp(const void *, const void *, size_t);
void *memcpy(void *, const void *, size_t);
void *memmove(void *, const void *, size_t);
void *memset(void *, int, size_t);
#ifdef __ia16__
size_t strnlen(const char *, size_t);
char *strnstr(const char *, const char *, size_t);
char *strcasestr(const char *, const char *);
void *memrchr(const void *, int, size_t);
void *memmem(const void *, size_t, const void *, size_t);
size_t strlcat(char *, const char *, size_t);
void strmode(mode_t, char *);
char *strerror(int);
int strcoll(const char *, const char *);
size_t strxfrm(char *, const char *, size_t);
#endif
#endif
