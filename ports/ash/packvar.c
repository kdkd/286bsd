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

/* The flat header owns the allocation. Encoded fragments can retain it. */
#define FLAT_REFS 2
#define FLAT_PREFIX 4
#define FLAT_LENGTH 6
#define FLAT_HEADER 8

static unsigned
read_word(const char *bytes)
{
    return (unsigned char)bytes[0] | ((unsigned)(unsigned char)bytes[1] << 8);
}

static void
write_word(char *bytes, unsigned value)
{
    bytes[0] = value & 255;
    bytes[1] = value >> 8;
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
    encode(value, length, value + FLAT_HEADER, 1);
    write_word((char *)value, length);
    write_word((char *)value + FLAT_REFS, 1);
    write_word((char *)value + FLAT_PREFIX, prefix);
    write_word((char *)value + FLAT_LENGTH, size - 1);
    result = realloc(assignment, prefix + FLAT_HEADER + size);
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
    /* A zero size stores a reference to a complete flat value. */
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

static char *
chunk_value(const struct pack_chunk *chunk)
{
    char *value;

    memcpy(&value, chunk->data, sizeof(value));
    return value;
}

static void
release_flat(char *value)
{
    unsigned refs = read_word(value + FLAT_REFS) - 1;

    if (refs)
        write_word(value + FLAT_REFS, refs);
    else
        free(value - read_word(value + FLAT_PREFIX));
}

static void
free_chunks(struct pack_chunk *chunk)
{
    while (chunk) {
        struct pack_chunk *next = chunk->next;

        if (!chunk->size)
            release_flat(chunk_value(chunk));
        free(chunk);
        chunk = next;
    }
}

void
packvar_free(char *assignment)
{
    char *value = strchr(assignment, '=') + 1;

    if (value[1] & 128) {
        free_chunks(chain_head(value));
        free(assignment);
    } else {
        release_flat(value);
    }
}

static void
start_reader(struct pack_reader *reader, const char *value)
{
    if (value[1] & 128) {
        reader->left = 0;
        reader->next = chain_head(value);
    } else {
        reader->at = (const unsigned char *)value + FLAT_HEADER;
        reader->left = read_word(value + FLAT_LENGTH);
        reader->next = NULL;
    }
}

static unsigned
read_byte(struct pack_reader *reader)
{
    if (!reader->left) {
        const struct pack_chunk *chunk = reader->next;

        if (!chunk)
            return 0;
        reader->next = chunk->next;
        if (chunk->size) {
            reader->at = chunk->data;
            reader->left = chunk->size;
        } else {
            const char *value = chunk_value(chunk);

            reader->at = (const unsigned char *)value + FLAT_HEADER;
            reader->left = read_word(value + FLAT_LENGTH);
        }
    }
    --reader->left;
    return *reader->at++;
}

static void
append_chunk(struct pack_writer *writer, struct pack_chunk *chunk, unsigned size)
{
    chunk->next = NULL;
    chunk->size = size;
    if (writer->tail)
        writer->tail->next = chunk;
    else
        writer->head = chunk;
    writer->tail = chunk;
}

static void
append_bytes(struct pack_writer *writer, const unsigned char *bytes, unsigned size)
{
    while (size && !writer->failed) {
        unsigned count = size;
        struct pack_chunk *chunk = malloc(sizeof(*chunk) + count);

        while (!chunk && count > 96) {
            count /= 2;
            chunk = malloc(sizeof(*chunk) + count);
        }
        if (!chunk) {
            writer->failed = 1;
            return;
        }
        append_chunk(writer, chunk, count);
        memcpy(chunk->data, bytes, count);
        bytes += count;
        size -= count;
    }
}

static unsigned
append_flat(struct pack_writer *writer, const char *value)
{
    if (writer && !writer->failed) {
        struct pack_chunk *chunk = malloc(sizeof(*chunk) + sizeof(value));

        if (chunk) {
            unsigned refs = read_word(value + FLAT_REFS) + 1;

            /* Only the reference count changes while chunks share the value. */
            append_chunk(writer, chunk, 0);
            memcpy(chunk->data, &value, sizeof(value));
            write_word((char *)value + FLAT_REFS, refs);
        } else {
            writer->failed = 1;
        }
    }
    return read_word(value + FLAT_LENGTH);
}

unsigned
packvar_span(const char *text, unsigned length, int packed, struct pack_writer *writer)
{
    unsigned total = 0;

    if (packed) {
        const struct pack_chunk *chunk;

        if (!(text[1] & 128))
            return append_flat(writer, text);
        for (chunk = chain_head(text); chunk; chunk = chunk->next) {
            if (chunk->size) {
                total += chunk->size;
                if (writer)
                    append_bytes(writer, chunk->data, chunk->size);
            } else {
                total += append_flat(writer, chunk_value(chunk));
            }
        }
    } else {
        unsigned char scratch[CHUNK_ENCODING_BYTES];

        while (length) {
            unsigned count = length > CHUNK_BYTES ? CHUNK_BYTES : length;
            unsigned size = encode((const unsigned char *)text, count, writer ? scratch : NULL, 0) - 1;

            if (writer)
                append_bytes(writer, scratch, size);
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

    if (!writer->failed)
        result = malloc(prefix + 2 + sizeof(writer->head));
    if (!result) {
        free_chunks(writer->head);
        return NULL;
    }
    memcpy(result, assignment, prefix);
    write_word(result + prefix, decoded | 0x8000);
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
