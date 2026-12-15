#ifndef _STDLIB_H
#define _STDLIB_H

#define NULL ((void *)0)
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1

int atoi(char *text);
int abs(int value);
void exit(int status);
void *malloc(int size);
void *calloc(int count, int size);
void *realloc(void *buffer, int size);
void free(void *buffer);

#endif
