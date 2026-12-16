#include <stdlib.h>
#include <string.h>

#include "symbols.h"

struct symbol {
    struct symbol *next;
    int defined;
    char name[42];
};

static int record_symbol(struct symbols *symbols, const char *name,
    int definition, int search)
{
    struct symbol *entry, **bucket;
    const unsigned char *p = (const unsigned char *)name;
    unsigned hash = 0;

    while (*p) hash = hash * 31 + *p++;
    bucket = &symbols->bucket[hash % (sizeof(symbols->bucket) / sizeof(*bucket))];
    for (entry = *bucket; entry; entry = entry->next) {
        if (!strcmp(entry->name, name)) break;
    }
    if (search) return definition && entry && !entry->defined;
    if (!entry) {
        entry = malloc(sizeof(*entry));
        if (!entry) return -1;
        strcpy(entry->name, name);
        entry->defined = 0;
        entry->next = *bucket;
        *bucket = entry;
    }
    if (definition) entry->defined = 1;
    return 0;
}

/* Combined SubC modules use C-prefixed external names and M-prefixed
 * private names. This scanner only visits external labels and operands.
 * A negative limit denotes an ordinary assembly stream through EOF. */
int scan_symbols(FILE *input, long limit, struct symbols *symbols, int search)
{
    unsigned char buffer[512];
    char name[42];
    size_t count, i, want, length = 0;
    int c, quote = 0, comment = 0, needed = 0, result;

    while (limit) {
        want = limit < 0 || limit > (long)sizeof(buffer) ? sizeof(buffer) : (size_t)limit;
        count = fread(buffer, 1, want, input);
        if (limit >= 0) {
            if (count != want) return -1;
            limit -= count;
        }
        if (!count) break;
        for (i = 0; i < count; i++) {
            c = buffer[i];
            if (comment || quote) {
                if (c == '\n') comment = quote = 0;
                else if (c == quote) quote = 0;
                continue;
            }
            if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
                (c >= 'a' && c <= 'z') || c == '_' || c == '.' ||
                c == '$' || c == '?' || c == '@') {
                if (length < sizeof(name)) {
                    if (length + 1 < sizeof(name)) name[length] = (char)c;
                    length++;
                }
                continue;
            }
            if (length > 1 && length < sizeof(name) && name[0] == 'C') {
                name[length] = 0;
                result = record_symbol(symbols, name, c == ':', search);
                if (result < 0) return -1;
                if (result) needed = 1;
            }
            length = 0;
            if (c == ';' || c == '%') comment = 1;
            if (c == '\'' || c == '"' || c == '`') quote = c;
        }
    }
    if (!search && length > 1 && length < sizeof(name) && name[0] == 'C') {
        name[length] = 0;
        if (record_symbol(symbols, name, 0, 0) < 0) return -1;
    }
    return ferror(input) ? -1 : needed;
}

void free_symbols(struct symbols *symbols)
{
    struct symbol *entry, *next;
    size_t i;

    for (i = 0; i < sizeof(symbols->bucket) / sizeof(symbols->bucket[0]); i++) {
        for (entry = symbols->bucket[i]; entry; entry = next) {
            next = entry->next;
            free(entry);
        }
    }
}
