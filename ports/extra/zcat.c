#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CLEAR_CODE 256
#define INITIAL_WIDTH 9
#define MAX_WIDTH 13
#define IO_BYTES 128

static unsigned char code_group[MAX_WIDTH];
static int group_bits, offset;
static unsigned char input[IO_BYTES];
static unsigned char output[IO_BYTES];
static int input_pos, input_used, output_used;

static int read_block(int fd, unsigned char *bytes, int length)
{
    int count = 0, got;

    while (count < length) {
        if (input_pos == input_used) {
            input_pos = 0;
            input_used = read(fd, input, IO_BYTES);
            if (input_used < 0) return -1;
            if (!input_used) break;
        }
        got = length - count;
        if (got > input_used - input_pos) got = input_used - input_pos;
        memcpy(&bytes[count], &input[input_pos], got);
        input_pos += got;
        count += got;
    }
    return count;
}

/* Compress pads up to eight codes at the old width before a width
 * change or table reset. Start the next group on a byte boundary.
 */
static int read_code(int fd, int width)
{
    int index, shift, count, mask, value;

    if (offset + width > group_bits) {
        count = read_block(fd, code_group, width);
        if (count < 0 || count == 1) return -2;
        if (!count) return -1;
        group_bits = count * 8;
        offset = 0;
    }
    index = offset >> 3;
    shift = offset & 7;
    mask = (1 << width) - 1;
    value = (code_group[index] >> shift) |
        ((code_group[index + 1] & (mask >> (8 - shift))) << (8 - shift));
    if (shift + width > 16) {
        value = value | ((code_group[index + 2] & (mask >> (16 - shift))) << (16 - shift));
    }
    offset += width;
    return value;
}

static int write_block(unsigned char *bytes, int length)
{
    int count = 0, sent;

    while (count < length) {
        sent = write(1, &bytes[count], length - count);
        if (sent < 1) return 1;
        count += sent;
    }
    return 0;
}

static int emit(unsigned char *bytes, int length)
{
    if (length + output_used > IO_BYTES) {
        if (write_block(output, output_used)) return 1;
        output_used = 0;
    }
    if (length >= IO_BYTES) return write_block(bytes, length);
    memcpy(&output[output_used], bytes, length);
    output_used += length;
    return 0;
}

static int expand(int fd, int max_width, int block)
{
    int capacity = 1 << max_width, width = INITIAL_WIDTH;
    int previous = -1, next = CLEAR_CODE + block, first = 0;
    int code, incoming, bad = 0;
    unsigned char *prefix;
    unsigned char *suffix;
    unsigned char *end;
    unsigned char *out;

    prefix = malloc(capacity * 4);
    if (!prefix) return -1;
    suffix = prefix + 2 * capacity;
    end = suffix + 2 * capacity;
    group_bits = offset = 0;
    for (;;) {
        if (next >= (1 << width) && width < max_width) {
            width++;
            group_bits = offset = 0;
        }
        code = read_code(fd, width);
        if (code == -1) break;
        if (block && code == CLEAR_CODE) {
            width = INITIAL_WIDTH;
            next = CLEAR_CODE + 1;
            previous = -1;
            group_bits = offset = 0;
            continue;
        }
        if (code < 0 || code > next || (previous < 0 && code >= CLEAR_CODE)) {
            bad = 1;
            break;
        }
        incoming = code;
        out = end;
        if (code == next) {
            out--;
            *out = first;
            code = previous;
        }
        while (code >= CLEAR_CODE) {
            out--;
            *out = suffix[code];
            code = prefix[2 * code] | (prefix[2 * code + 1] << 8);
        }
        first = code;
        out--;
        *out = first;
        if (emit(out, end - out)) {
            bad = 1;
            break;
        }
        if (previous >= 0 && next < capacity) {
            prefix[2 * next] = previous & 255;
            prefix[2 * next + 1] = previous >> 8;
            suffix[next] = first;
            next++;
        }
        previous = incoming;
    }
    free(prefix);
    if (!bad) bad = write_block(output, output_used);
    return bad;
}

static int decompress(int fd)
{
    unsigned char header[3];
    int width;

    if (read_block(fd, header, 3) != 3) return 1;
    if (header[0] != 0x1f || header[1] != 0x9d || (header[2] & 0x60)) return 1;
    width = header[2] & 31;
    if (width < 10 || width > MAX_WIDTH) return 1;
    return expand(fd, width, !!(header[2] & 128));
}

int main(int argc, char **argv)
{
    int fd = 0, bad;

    if (argc > 2) {
        write(2, "usage: zcat [FILE]\r\n", 20);
        return 2;
    }
    if (argc == 2 && strcmp(argv[1], "-")) fd = open(argv[1], O_RDONLY);
    bad = 1;
    if (fd >= 0) bad = decompress(fd);
    if (fd > 0) close(fd);
    if (bad < 0) write(2, "zcat: extended memory required\r\n", 32);
    else if (bad) write(2, "zcat: cannot expand .Z input (10 to 13 bits)\r\n", 46);
    return bad != 0;
}
