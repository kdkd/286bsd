#include <stdlib.h>
#include <string.h>
#include "packvar.h"

#define CACHE_BYTES 1024
#define BYTE_AT(index) (packed ? cache[(index) & (CACHE_BYTES - 1)] : text[index])

/* A literal run has a length byte followed by its contents. A match has
 * a tagged length byte followed by its distance in the 256-byte window. */
static unsigned
encode(const unsigned char *text, unsigned length, unsigned char *packed)
{
    unsigned short last[256];
    unsigned char cache[CACHE_BYTES];
    unsigned at = 0, used = 0, literal = 0, count = 0, loaded = 0;

    memset(last, 0, sizeof(last));
    while (at < length) {
        unsigned match = 0, distance = 0, hash, previous, next, cursor;

        if (packed) {
            /* Look ahead past the worst literal tag overhead so in-place
             * output cannot overwrite bytes the encoder still needs. */
            unsigned until = length - at < 272 ? length : at + 272;

            while (loaded < until) {
                cache[loaded & (CACHE_BYTES - 1)] = text[loaded];
                ++loaded;
            }
        }
        next = at + 1;
        if (next < length) {
            hash = (BYTE_AT(at) * 31u + BYTE_AT(next)) & 255;
            if (last[hash]) {
                previous = last[hash] - 1;
                distance = at - previous;
                if (distance <= 256) {
                    while (match < 130 && match < length - at &&
                        BYTE_AT(previous + match) == BYTE_AT(at + match))
                        ++match;
                }
            }
        }
        if (match >= 3) {
            if (packed) {
                packed[used] = 0x80 | (match - 3);
                packed[used + 1] = distance - 1;
            }
            used += 2;
            next = at + match;
            count = 0;
        } else {
            if (count == 0 || count == 127) {
                literal = used++;
                count = 0;
            }
            ++count;
            if (packed) {
                packed[literal] = count;
                packed[used] = BYTE_AT(at);
            }
            ++used;
        }
        for (cursor = at; cursor < next && cursor + 1 < length; ++cursor) {
            hash = (BYTE_AT(cursor) * 31u + BYTE_AT(cursor + 1)) & 255;
            last[hash] = cursor + 1;
        }
        at = next;
    }
    if (packed)
        packed[used] = 0;
    return used + 1;
}

/* A successful conversion takes ownership of the original allocation. */
char *
packvar(char *assignment)
{
    unsigned char *value = (unsigned char *)strchr(assignment, '=') + 1;
    unsigned length = strlen((char *)value), prefix = (char *)value - assignment, size;
    char *result;

    if (length < 512 || length > 32767)
        return NULL;
    size = encode(value, length, NULL);
    if (size + 128 >= length)
        return NULL;
    encode(value, length, value + 2);
    value[0] = length & 255;
    value[1] = length >> 8;
    result = realloc(assignment, prefix + 2 + size);
    return result ? result : assignment;
}

unsigned
packvar_size(const char *value)
{
    const unsigned char *data = (const unsigned char *)value;

    return data[0] | ((unsigned)data[1] << 8);
}

void
unpackvar(const char *value, void (*emit)(int, void *), void *context)
{
    const unsigned char *data = (const unsigned char *)value + 2;
    unsigned char window[256], position = 0;
    unsigned count, distance;
    int byte;

    while ((count = *data++) != 0) {
        if (count & 0x80) {
            count = (count & 0x7f) + 3;
            distance = *data++ + 1;
            while (count--) {
                byte = window[(unsigned char)(position - distance)];
                window[position++] = byte;
                emit(byte, context);
            }
        } else {
            while (count--) {
                byte = *data++;
                window[position++] = byte;
                emit(byte, context);
            }
        }
    }
}

static void
append_byte(int byte, void *context)
{
    char **cursor = context;

    *(*cursor)++ = byte;
}

void
unpackvar_into(const char *value, char *buffer)
{
    unpackvar(value, append_byte, &buffer);
    *buffer = '\0';
}
