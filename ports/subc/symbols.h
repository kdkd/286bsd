#ifndef SUBC_SYMBOLS_H
#define SUBC_SYMBOLS_H

#include <stdio.h>

struct symbol;

struct symbols {
    struct symbol *bucket[64];
};

int scan_symbols(FILE *, long, struct symbols *, int);
void free_symbols(struct symbols *);

#endif
