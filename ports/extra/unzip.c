#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define INFLATE_ZIP_LIMITS
#include "inflate.inc"

#define ZIP_END_SIZE 22
#define ZIP_CENTRAL_SIZE 46
#define ZIP_LOCAL_SIZE 30
#define ZIP_END_SIGNATURE UINT32_C(0x06054b50)
#define ZIP_CENTRAL_SIGNATURE UINT32_C(0x02014b50)
#define ZIP_LOCAL_SIGNATURE UINT32_C(0x04034b50)
#define ZIP_DESCRIPTOR 8
#define ZIP_EXTRACT_FLAGS 0x080e

struct directory {
    uint32_t start, end;
    unsigned count;
};

struct member {
    uint32_t name, local, packed, size, crc;
    unsigned name_size, method, flags;
};

static unsigned little16(const unsigned char *bytes)
{
    return bytes[0] | ((unsigned)bytes[1] << 8);
}

static uint32_t little32(const unsigned char *bytes)
{
    return little16(bytes) | ((uint32_t)little16(bytes + 2) << 16);
}

static int read_at(uint32_t offset, unsigned char *bytes, unsigned size)
{
    ssize_t count;

    if (offset > INT32_MAX || lseek(gz.fd, (off_t)offset, SEEK_SET) != (off_t)offset) return -1;
    while (size) {
        count = read(gz.fd, bytes, size);
        if (count <= 0) return -1;
        bytes += count;
        size -= count;
    }
    return 0;
}

static int directory_end(struct directory *directory, uint32_t size)
{
    unsigned char block[512];
    uint32_t floor, high = size, base, end, start, length;
    unsigned entries;
    int bytes, pos;

    if (size < ZIP_END_SIZE) return -1;
    floor = size > UINT32_C(65535) + ZIP_END_SIZE ? size - UINT32_C(65535) - ZIP_END_SIZE : 0;
    for (;;) {
        base = high - floor > sizeof(block) ? high - sizeof(block) : floor;
        bytes = high - base;
        if (read_at(base, block, bytes)) return -1;
        for (pos = bytes - ZIP_END_SIZE; pos >= 0; pos--) {
            const unsigned char *record = block + pos;

            if (little32(record) != ZIP_END_SIGNATURE) continue;
            end = base + pos;
            if (little16(record + 20) != size - end - ZIP_END_SIZE) continue;
            if (little32(record + 4)) continue;
            entries = little16(record + 10);
            if (entries == UINT16_MAX || little16(record + 8) != entries) continue;
            start = little32(record + 16);
            length = little32(record + 12);
            if (start > end || end - start != length || (uint32_t)entries * ZIP_CENTRAL_SIZE > length) continue;
            directory->start = start;
            directory->end = end;
            directory->count = entries;
            return 0;
        }
        if (base == floor) return -1;
        high = base + ZIP_END_SIZE - 1;
    }
}

static int read_member(struct member *member, uint32_t *offset,
    const struct directory *directory)
{
    unsigned char header[ZIP_CENTRAL_SIZE];
    uint32_t fields;

    if (directory->end - *offset < sizeof(header) || read_at(*offset, header, sizeof(header))) return -1;
    if (little32(header) != ZIP_CENTRAL_SIGNATURE || little16(header + 34)) return -1;
    member->name_size = little16(header + 28);
    member->name = *offset + sizeof(header);
    fields = (uint32_t)member->name_size + little16(header + 30) + little16(header + 32);
    if (!member->name_size || fields > directory->end - member->name) return -1;
    member->flags = little16(header + 8);
    member->method = little16(header + 10);
    member->crc = little32(header + 16);
    member->packed = little32(header + 20);
    member->size = little32(header + 24);
    member->local = little32(header + 42);
    if (member->local >= directory->start || member->size == UINT32_MAX || member->packed == UINT32_MAX)
        return -1;
    *offset = member->name + fields;
    return 0;
}

static int list_name(const struct member *member)
{
    unsigned char name[128];
    unsigned i, size, left = member->name_size;
    uint32_t offset = member->name;

    while (left) {
        size = left < sizeof(name) ? left : sizeof(name);
        if (read_at(offset, name, size)) return -1;
        for (i = 0; i < size; i++) {
            if (putchar(name[i] >= 32 && name[i] <= 126 ? name[i] : '?') == EOF) return -1;
        }
        offset += size;
        left -= size;
    }
    return putchar('\n') == EOF ? -1 : 0;
}

/* Compare fixed-size chunks so archive filenames have no stack-size limit. */
static int same_name(uint32_t first, uint32_t second, unsigned left)
{
    unsigned char a[128], b[128];
    unsigned size;

    while (left) {
        size = left < sizeof(a) ? left : sizeof(a);
        if (read_at(first, a, size) || read_at(second, b, size) || memcmp(a, b, size)) return -1;
        first += size;
        second += size;
        left -= size;
    }
    return 0;
}

static int requested_name(const struct member *member, const char *name)
{
    unsigned char block[128];
    unsigned left = member->name_size, size;
    uint32_t offset = member->name;

    if (strlen(name) != left) return 0;
    while (left) {
        size = left < sizeof(block) ? left : sizeof(block);
        if (read_at(offset, block, size)) return -1;
        if (memcmp(block, name, size)) return 0;
        offset += size;
        name += size;
        left -= size;
    }
    return 1;
}

static int unpack_member(const struct member *member, uint32_t limit)
{
    unsigned char header[ZIP_LOCAL_SIZE];
    uint32_t name, fields, data;
    int byte;

    if (member->flags & ~ZIP_EXTRACT_FLAGS) return -1;
    if (member->method != 0 && member->method != 8) return -1;
    if (limit - member->local < sizeof(header) || read_at(member->local, header, sizeof(header))) return -1;
    if (little32(header) != ZIP_LOCAL_SIGNATURE || little16(header + 6) != member->flags ||
        little16(header + 8) != member->method || little16(header + 26) != member->name_size) return -1;
    if (!(member->flags & ZIP_DESCRIPTOR) && (little32(header + 14) != member->crc ||
        little32(header + 18) != member->packed || little32(header + 22) != member->size)) return -1;
    name = member->local + sizeof(header);
    fields = (uint32_t)member->name_size + little16(header + 28);
    if (fields > limit - name) return -1;
    data = name + fields;
    if (member->packed > limit - data || same_name(member->name, name, member->name_size)) return -1;
    if (lseek(gz.fd, (off_t)data, SEEK_SET) != (off_t)data) return -1;

    gz.input_next = gz.input_end = gz.output_used = 0;
    gz.cursor = gz.history = 0;
    gz.crc = UINT32_MAX;
    gz.size = 0;
    gz.input_left = member->packed;
    gz.output_limit = member->size;
    if (member->method == 8) {
        if (inflate_member()) return -1;
    } else {
        if (member->packed != member->size) return -1;
        while (gz.size < member->size) {
            byte = get_byte();
            if (byte < 0 || emit(byte)) return -1;
        }
    }
    if (gz.input_left || gz.input_next != gz.input_end || gz.size != member->size || ~gz.crc != member->crc)
        return -1;
    return flush_output();
}

static int walk(const struct directory *directory, int mode, const char *name)
{
    struct member member;
    uint32_t offset = directory->start;
    unsigned i;
    int match;

    for (i = 0; i < directory->count; i++) {
        if (read_member(&member, &offset, directory)) return -1;
        if (mode == 'p') {
            match = requested_name(&member, name);
            if (match < 0) return -1;
            if (match) return unpack_member(&member, directory->start);
        } else if (mode == 't') {
            if (unpack_member(&member, directory->start)) return -1;
        } else {
            if (mode == 'l') printf("%10lu  ", (unsigned long)member.size);
            if (list_name(&member)) return -1;
        }
    }
    if (offset != directory->end) return -1;
    if (mode == 'p') return 1;
    return 0;
}

int main(int argc, char **argv)
{
    struct directory directory;
    const char *name = 0;
    off_t size;
    int mode, result;

    if (argc < 3 || argv[1][0] != '-' || strlen(argv[1]) != 2) goto usage;
    mode = argv[1][1];
    if (mode == 'p' && argc == 4) name = argv[3];
    else if (argc != 3 || (mode != 'l' && mode != '1' && mode != 't')) goto usage;
    gz.fd = open(argv[2], O_RDONLY);
    if (gz.fd < 0) {
        fprintf(stderr, "unzip: cannot open %s\n", argv[2]);
        return 1;
    }
    size = lseek(gz.fd, 0, SEEK_END);
    result = -1;
    if (size >= 0 && !directory_end(&directory, size)) {
        if (mode == 'p' || mode == 't') {
            gz.window = malloc(WINDOW_SIZE);
            if (!gz.window) {
                fputs("unzip: cannot allocate the 32 KiB history window\n", stderr);
                close(gz.fd);
                return 1;
            }
        }
        gz.test = mode == 't';
        result = walk(&directory, mode, name);
        if (gz.window) free(gz.window);
    }
    if (close(gz.fd)) result = -1;
    if (result < 0) fprintf(stderr, "unzip: %s: invalid or unsupported ZIP archive\n", argv[2]);
    else if (result) fprintf(stderr, "unzip: member not found: %s\n", name);
    else if (mode == 't') printf("%s: ZIP data OK\n", argv[2]);
    return result != 0;
usage:
    fputs("usage: unzip -l|-1|-t ARCHIVE | unzip -p ARCHIVE MEMBER\n", stderr);
    return 2;
}
