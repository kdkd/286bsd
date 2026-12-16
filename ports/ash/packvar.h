#ifndef ASH_PACKVAR_H
#define ASH_PACKVAR_H

char *packvar(char *);
unsigned packvar_size(const char *);
struct pack_chunk;
struct pack_writer {
    struct pack_chunk *head, *tail;
    unsigned left, at;
    int failed;
};
unsigned packvar_span(const char *, unsigned, int, struct pack_writer *);
char *packvar_chain(const char *, unsigned, unsigned, struct pack_writer *);
void packvar_free(char *);
void unpackvar(const char *, void (*)(int, void *), void *);
void unpackvar_into(const char *, char *);

#endif
