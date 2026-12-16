#include <stdlib.h>
#include <string.h>
#include "packvar.h"

#define CACHE_BYTES 1024
#define BYTE_AT(index) (inplace ? cache[(index) & (CACHE_BYTES - 1)] : text[index])

/* A literal run has a length byte followed by its contents. A match has
 * a tagged length byte followed by its distance in the 256-byte window. */
static unsigned
encode(const unsigned char *text, unsigned length, unsigned char *packed, int inplace)
{
    unsigned short last[256];
    unsigned char cache[CACHE_BYTES];
    unsigned at = 0, used = 0, literal = 0, count = 0, loaded = 0;

    memset(last, 0, sizeof(last));
    while (at < length) {
        unsigned match = 0, distance = 0, hash, previous, next, cursor;

        if (inplace) {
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
    size = encode(value, length, NULL, 0);
    if (size + 128 >= length)
        return NULL;
    encode(value, length, value + 2, 1);
    value[0] = length & 255;
    value[1] = length >> 8;
    result = realloc(assignment, prefix + 2 + size);
    return result ? result : assignment;
}

unsigned
packvar_size(const char *value)
{
    const unsigned char *data = (const unsigned char *)value;

    return data[0] | ((unsigned)(data[1] & 127) << 8);
}

#define CHUNK_BYTES 384
#define CHUNK_ENCODING_BYTES (CHUNK_BYTES + (CHUNK_BYTES + 126) / 127 + 1)

struct pack_chunk {
    struct pack_chunk *next;
    unsigned size;
    unsigned char data[];
};

struct pack_reader {
    const unsigned char *at;
    const struct pack_chunk *next;
    unsigned left;
};

static struct pack_chunk *
chain_head(const char *value)
{
    struct pack_chunk *first;

    memcpy(&first, value + 2, sizeof(first));
    return first;
}

static void
free_chunks(struct pack_chunk *chunk)
{
    while (chunk) {
        struct pack_chunk *next = chunk->next;

        free(chunk);
        chunk = next;
    }
}

void
packvar_free(char *assignment)
{
    const char *value = strchr(assignment, '=') + 1;

    if (value[1] & 128)
        free_chunks(chain_head(value));
    free(assignment);
}

static void
start_reader(struct pack_reader *reader, const char *value)
{
    reader->at = (const unsigned char *)value + 2;
    reader->left = 65535;
    reader->next = NULL;
    if (value[1] & 128) {
        reader->left = 0;
        reader->next = chain_head(value);
    }
}

static unsigned
read_byte(struct pack_reader *reader)
{
    if (!reader->left) {
        const struct pack_chunk *chunk = reader->next;

        if (!chunk)
            return 0;
        reader->at = chunk->data;
        reader->left = chunk->size;
        reader->next = chunk->next;
    }
    --reader->left;
    return *reader->at++;
}

static void
write_byte(struct pack_writer *writer, unsigned byte)
{
    struct pack_chunk *chunk;
    unsigned size;

    if (writer->failed)
        return;
    if (!writer->tail || writer->at == writer->tail->size) {
        size = writer->left > CHUNK_BYTES ? CHUNK_BYTES : writer->left;
        if (!size) {
            writer->failed = 1;
            return;
        }
        chunk = malloc(sizeof(*chunk) + size);
        while (!chunk && size > 96) {
            size /= 2;
            chunk = malloc(sizeof(*chunk) + size);
        }
        if (!chunk) {
            writer->failed = 1;
            return;
        }
        chunk->next = NULL;
        chunk->size = size;
        if (writer->tail)
            writer->tail->next = chunk;
        else
            writer->head = chunk;
        writer->tail = chunk;
        writer->at = 0;
        writer->left -= size;
    }
    writer->tail->data[writer->at++] = byte;
}

unsigned
packvar_span(const char *text, unsigned length, int packed, struct pack_writer *writer)
{
    unsigned size, total = 0;

    if (packed) {
        struct pack_reader reader;
        unsigned tag, payload;

        start_reader(&reader, text);
        while ((tag = read_byte(&reader)) != 0) {
            payload = tag & 128 ? 1 : tag;
            total += payload + 1;
            if (writer)
                write_byte(writer, tag);
            while (payload--) {
                unsigned byte = read_byte(&reader);

                if (writer)
                    write_byte(writer, byte);
            }
        }
    } else {
        unsigned char scratch[CHUNK_ENCODING_BYTES];

        while (length) {
            unsigned count = length > CHUNK_BYTES ? CHUNK_BYTES : length, i;

            size = encode((const unsigned char *)text, count, writer ? scratch : NULL, 0) - 1;
            for (i = 0; writer && i < size; ++i)
                write_byte(writer, scratch[i]);
            total += size;
            text += count;
            length -= count;
        }
    }
    return total;
}

char *
packvar_chain(const char *assignment, unsigned prefix, unsigned decoded,
    struct pack_writer *writer)
{
    char *result = NULL;

    write_byte(writer, 0);
    if (!writer->failed)
        result = malloc(prefix + 2 + sizeof(writer->head));
    if (!result) {
        free_chunks(writer->head);
        return NULL;
    }
    memcpy(result, assignment, prefix);
    result[prefix] = decoded & 255;
    result[prefix + 1] = (decoded >> 8) | 128;
    memcpy(result + prefix + 2, &writer->head, sizeof(writer->head));
    return result;
}

void
unpackvar(const char *value, void (*emit)(int, void *), void *context)
{
    struct pack_reader reader;
    unsigned char window[256], position = 0;
    unsigned count, distance;
    int byte;

    start_reader(&reader, value);
    while ((count = read_byte(&reader)) != 0) {
        if (count & 0x80) {
            count = (count & 0x7f) + 3;
            distance = read_byte(&reader) + 1;
            while (count--) {
                byte = window[(unsigned char)(position - distance)];
                window[position++] = byte;
                emit(byte, context);
            }
        } else {
            while (count--) {
                byte = read_byte(&reader);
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
