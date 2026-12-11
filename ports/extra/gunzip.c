#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define WINDOW_SIZE 32768u
#define WINDOW_MASK (WINDOW_SIZE - 1)
#define MAX_BITS 15
#define LITERAL_CODES 288
#define DISTANCE_CODES 32

struct huffman {
    unsigned count[MAX_BITS + 1];
    unsigned symbol[LITERAL_CODES];
};

struct stream {
    int fd, test, read_error;
    unsigned input_next, input_end, output_used;
    unsigned bit_buffer, bit_count, cursor, history;
    uint32_t crc, size;
    unsigned char *window;
    unsigned char input[512], output[512];
    unsigned char lengths[LITERAL_CODES + DISTANCE_CODES];
    struct huffman literal, distance;
};

static struct stream gz;

static int get_byte(void)
{
    ssize_t n;

    if (gz.input_next == gz.input_end) {
        n = read(gz.fd, gz.input, sizeof(gz.input));
        if (n <= 0) {
            gz.read_error = n < 0;
            return -1;
        }
        gz.input_next = 0;
        gz.input_end = n;
    }
    return gz.input[gz.input_next++];
}

static int get_bits(unsigned count)
{
    int byte, low, high;

    /* Keep at most 15 bits in the 286's word-sized buffer. */
    if (count > 8) {
        low = get_bits(8);
        high = get_bits(count - 8);
        if (low < 0 || high < 0) return -1;
        return (high << 8) | low;
    }
    if (gz.bit_count < count) {
        byte = get_byte();
        if (byte < 0) return -1;
        gz.bit_buffer |= (unsigned)byte << gz.bit_count;
        gz.bit_count += 8;
    }
    low = gz.bit_buffer & ((1u << count) - 1);
    gz.bit_buffer >>= count;
    gz.bit_count -= count;
    return low;
}

static void align_byte(void)
{
    gz.bit_buffer = 0;
    gz.bit_count = 0;
}

static void crc_byte(unsigned byte)
{
    static const uint32_t table[16] = {
        0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac,
        0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
        0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c,
        0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c
    };
    uint32_t crc = gz.crc ^ byte;

    crc = (crc >> 4) ^ table[crc & 15];
    gz.crc = (crc >> 4) ^ table[crc & 15];
}

static int flush_output(void)
{
    unsigned pos = 0;

    while (pos < gz.output_used) {
        ssize_t n = write(1, gz.output + pos, gz.output_used - pos);
        if (n <= 0) return -1;
        pos += n;
    }
    gz.output_used = 0;
    return 0;
}

static int emit(unsigned byte)
{
    gz.window[gz.cursor] = byte;
    gz.cursor = (gz.cursor + 1) & WINDOW_MASK;
    if (gz.history < WINDOW_SIZE) gz.history++;
    gz.size++;
    crc_byte(byte);
    if (gz.test) return 0;
    gz.output[gz.output_used++] = byte;
    if (gz.output_used == sizeof(gz.output)) return flush_output();
    return 0;
}

/* Sort symbols by length and then by number. A gap is valid only for
 * the single-symbol codes and the unused distance tree. */
static int build_tree(struct huffman *tree, const unsigned char *lengths,
    unsigned length, int strict)
{
    unsigned offsets[MAX_BITS + 1];
    unsigned i, bits, available = 1;

    memset(tree->count, 0, sizeof(tree->count));
    for (i = 0; i < length; i++) tree->count[lengths[i]]++;
    offsets[1] = 0;
    for (bits = 1; bits <= MAX_BITS; bits++) {
        available <<= 1;
        if (tree->count[bits] > available) return -1;
        available -= tree->count[bits];
        if (bits < MAX_BITS) offsets[bits + 1] = offsets[bits] + tree->count[bits];
    }
    if (available && (strict ||
        (tree->count[0] != length && tree->count[1] != length - tree->count[0]))) return -1;
    for (i = 0; i < length; i++) {
        bits = lengths[i];
        if (bits) tree->symbol[offsets[bits]++] = i;
    }
    return 0;
}

static int symbol(const struct huffman *tree)
{
    unsigned bits, code = 0, first = 0, index = 0;
    int bit;

    for (bits = 1; bits <= MAX_BITS; bits++) {
        bit = get_bits(1);
        if (bit < 0) return -1;
        code = (code << 1) | bit;
        if (code - first < tree->count[bits]) return tree->symbol[index + code - first];
        index += tree->count[bits];
        first = (first + tree->count[bits]) << 1;
    }
    return -1;
}

static void fixed_trees(void)
{
    memset(gz.lengths, 8, 144);
    memset(gz.lengths + 144, 9, 112);
    memset(gz.lengths + 256, 7, 24);
    memset(gz.lengths + 280, 8, 8);
    build_tree(&gz.literal, gz.lengths, LITERAL_CODES, 1);
    memset(gz.lengths, 5, DISTANCE_CODES);
    build_tree(&gz.distance, gz.lengths, DISTANCE_CODES, 1);
}

static int dynamic_trees(void)
{
    static const unsigned char order[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };
    int nlit = get_bits(5), ndist = get_bits(5), ncode = get_bits(4);
    int i, code, count, value;

    if (nlit < 0 || nlit > 29 || ndist < 0 || ncode < 0) return -1;
    nlit += 257;
    ndist++;
    ncode += 4;
    memset(gz.lengths, 0, 19);
    for (i = 0; i < ncode; i++) {
        code = get_bits(3);
        if (code < 0) return -1;
        gz.lengths[order[i]] = code;
    }
    if (build_tree(&gz.distance, gz.lengths, 19, 1)) return -1;
    for (i = 0; i < nlit + ndist;) {
        code = symbol(&gz.distance);
        if (code < 0) return -1;
        if (code < 16) {
            gz.lengths[i++] = code;
            continue;
        }
        value = 0;
        if (code == 16) {
            if (!i) return -1;
            value = gz.lengths[i - 1];
            count = get_bits(2);
        } else if (code == 17) {
            count = get_bits(3);
        } else {
            count = get_bits(7);
        }
        if (count < 0) return -1;
        count += code == 18 ? 11 : 3;
        if (count > nlit + ndist - i) return -1;
        memset(gz.lengths + i, value, count);
        i += count;
    }
    if (!gz.lengths[256] || build_tree(&gz.literal, gz.lengths, nlit, 0)) return -1;
    return build_tree(&gz.distance, gz.lengths + nlit, ndist, 0);
}

static int copy_match(unsigned code)
{
    unsigned length, distance, extra;
    int bits, next;

    if (code <= 264) length = code - 254;
    else if (code == 285) length = 258;
    else {
        code -= 265;
        extra = (code >> 2) + 1;
        bits = get_bits(extra);
        if (bits < 0) return -1;
        length = 3 + ((4 + (code & 3)) << extra) + bits;
    }
    next = symbol(&gz.distance);
    if (next < 0 || next > 29) return -1;
    if (next < 4) distance = next + 1;
    else {
        extra = ((unsigned)next >> 1) - 1;
        bits = get_bits(extra);
        if (bits < 0) return -1;
        distance = 1 + ((2u + (next & 1)) << extra) + bits;
    }
    if (distance > gz.history) return -1;
    while (length--) {
        if (emit(gz.window[(gz.cursor - distance) & WINDOW_MASK])) return -1;
    }
    return 0;
}

static int stored_block(void)
{
    int lo, hi, inverse_lo, inverse_hi, byte;
    unsigned length;

    align_byte();
    lo = get_byte();
    hi = get_byte();
    inverse_lo = get_byte();
    inverse_hi = get_byte();
    if (lo < 0 || hi < 0 || (lo ^ inverse_lo) != 255 || (hi ^ inverse_hi) != 255) return -1;
    length = ((unsigned)hi << 8) | lo;
    while (length--) {
        byte = get_byte();
        if (byte < 0 || emit(byte)) return -1;
    }
    return 0;
}

static int inflate_member(void)
{
    int end, type, code;

    do {
        end = get_bits(1);
        type = get_bits(2);
        if (end < 0 || type < 0 || type == 3) return -1;
        if (!type) {
            if (stored_block()) return -1;
            continue;
        }
        if (type == 1) fixed_trees();
        else if (dynamic_trees()) return -1;
        for (;;) {
            code = symbol(&gz.literal);
            if (code < 0 || code > 285) return -1;
            if (code == 256) break;
            if (code < 256 ? emit(code) : copy_match(code)) return -1;
        }
    } while (!end);
    align_byte();
    return 0;
}

static int header_byte(void)
{
    int byte = get_byte();

    if (byte >= 0) crc_byte(byte);
    return byte;
}

static int header(int first)
{
    int flags, byte, high;
    unsigned i, size;

    if (first != 31) return -1;
    gz.crc = UINT32_MAX;
    crc_byte(first);
    if (header_byte() != 139 || header_byte() != 8) return -1;
    flags = header_byte();
    if (flags < 0 || (flags & 224)) return -1;
    for (i = 0; i < 6; i++) if (header_byte() < 0) return -1;
    if (flags & 4) {
        byte = header_byte();
        high = header_byte();
        if (byte < 0 || high < 0) return -1;
        size = ((unsigned)high << 8) | byte;
        while (size--) if (header_byte() < 0) return -1;
    }
    for (i = 8; i <= 16; i <<= 1) {
        if (flags & i) {
            do byte = header_byte(); while (byte > 0);
            if (byte < 0) return -1;
        }
    }
    if (flags & 2) {
        if (get_byte() != (int)((~gz.crc) & 255) ||
            get_byte() != (int)(((~gz.crc) >> 8) & 255)) return -1;
    }
    return 0;
}

static int trailer_word(uint32_t expected)
{
    unsigned i;

    for (i = 0; i < 4; i++, expected >>= 8) {
        if (get_byte() != (int)(expected & 255)) return -1;
    }
    return 0;
}

static int decompress(void)
{
    int byte = get_byte();

    if (byte < 0) return -1;
    do {
        if (header(byte)) return -1;
        gz.cursor = gz.history = 0;
        gz.crc = UINT32_MAX;
        gz.size = 0;
        if (inflate_member() || trailer_word(~gz.crc) || trailer_word(gz.size)) return -1;
        byte = get_byte();
    } while (byte >= 0);
    if (gz.read_error) return -1;
    return flush_output();
}

int main(int argc, char **argv)
{
    int arg = 1, to_stdout = 0, result;
    const char *name = "standard input";
    const char *option;

    for (; arg < argc && argv[arg][0] == '-' && argv[arg][1]; arg++) {
        if (!strcmp(argv[arg], "--")) {
            arg++;
            break;
        }
        for (option = argv[arg] + 1; *option; option++) {
            if (*option == 'c') to_stdout = 1;
            else if (*option == 't') gz.test = 1;
            else goto usage;
        }
    }
    if (argc - arg > 1) goto usage;
    if (arg < argc && strcmp(argv[arg], "-")) {
        if (!to_stdout && !gz.test) goto usage;
        name = argv[arg];
        gz.fd = open(name, O_RDONLY);
        if (gz.fd < 0) {
            fprintf(stderr, "gunzip: cannot open %s\n", name);
            return 1;
        }
    }
    gz.window = malloc(WINDOW_SIZE);
    if (!gz.window) {
        fputs("gunzip: cannot allocate the 32 KiB history window\n", stderr);
        if (gz.fd > 0) close(gz.fd);
        return 1;
    }
    result = decompress();
    free(gz.window);
    if (gz.fd > 0) close(gz.fd);
    if (result) fprintf(stderr, "gunzip: %s: invalid gzip stream or I/O error\n", name);
    return result != 0;
usage:
    fputs("usage: gunzip [-ct] [FILE]\n", stderr);
    return 2;
}
