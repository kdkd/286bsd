#ifndef _STRING_H
#define _STRING_H

int strlen(char *text);
int strcmp(char *left, char *right);
int strncmp(char *left, char *right, int length);
char *strchr(char *text, int ch);
char *strrchr(char *text, int ch);
char *strstr(char *text, char *pattern);
char *strcpy(char *dest, char *source);
char *strcat(char *dest, char *source);
char *strncpy(char *dest, char *source, int length);
char *strncat(char *dest, char *source, int length);
void *memcpy(void *dest, void *source, int length);
void *memmove(void *dest, void *source, int length);
void *memset(void *dest, int ch, int length);
void *memchr(void *buffer, int ch, int length);
int memcmp(void *left, void *right, int length);

#endif
