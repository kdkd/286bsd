#ifndef ASH_PACKVAR_H
#define ASH_PACKVAR_H

char *packvar(char *);
unsigned packvar_size(const char *);
void unpackvar(const char *, void (*)(int, void *), void *);
void unpackvar_into(const char *, char *);

#endif
