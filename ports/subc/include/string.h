#ifndef _STRING_H
#define _STRING_H

int strlen(char *text);
int strcmp(char *left, char *right);
char *strchr(char *text, int ch);
char *strcpy(char *dest, char *source);
char *strcat(char *dest, char *source);
char *strncpy(char *dest, char *source, int length);
void *memcpy(void *dest, void *source, int length);
void *memset(void *dest, int ch, int length);

#endif
