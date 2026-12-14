#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static unsigned char crc_table[] =
    "\x00\x00\x00\x00\x64\x10\xb7\x1d\xc8\x20\x6e\x3b\xac\x30\xd9\x26"
    "\x90\x41\xdc\x76\xf4\x51\x6b\x6b\x58\x61\xb2\x4d\x3c\x71\x05\x50"
    "\x20\x83\xb8\xed\x44\x93\x0f\xf0\xe8\xa3\xd6\xd6\x8c\xb3\x61\xcb"
    "\xb0\xc2\x64\x9b\xd4\xd2\xd3\x86\x78\xe2\x0a\xa0\x1c\xf2\xbd\xbd";
static unsigned char reverse_nibble[16] = {
    0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15
};
static unsigned char output[128];
static int queued, pending, pending_bits, failed;

static void flush_output(void)
{
    int start = 0, sent;

    while (start < queued && !failed) {
        sent = write(1, output + start, queued - start);
        if (sent <= 0) failed = 1;
        else start += sent;
    }
    queued = 0;
}

static void emit_byte(int value)
{
    output[queued++] = value;
    if (queued == sizeof(output)) flush_output();
}

static void emit_bits(int value, int width)
{
    int take = 8 - pending_bits;

    while (width >= take) {
        emit_byte(pending | ((value & ((1 << take) - 1)) << pending_bits));
        value = value >> take;
        width -= take;
        pending_bits = 0;
        pending = 0;
        take = 8;
    }
    pending |= value << pending_bits;
    pending_bits += width;
}

/* Huffman codes send their most significant bit first. */
static void emit_code(int value, int width)
{
    int reversed = (reverse_nibble[value & 15] << 4) | reverse_nibble[(value >> 4) & 15];

    if (width == 9) reversed = (reversed << 1) | (value >> 8);
    else reversed = reversed >> (8 - width);
    emit_bits(reversed, width);
}

static void emit_match(int length, int distance)
{
    int value = length - 3, code = value, extra = 0;

    while (code >= 8) {
        code = code >> 1;
        extra++;
    }
    code += 1 + 4 * extra;
    if (code < 24) emit_code(code, 7);
    else emit_code(168 + code, 8);
    emit_bits(value & ((1 << extra) - 1), extra);

    value = distance - 1;
    code = value;
    extra = 0;
    while (code >= 4) {
        code = code >> 1;
        extra++;
    }
    emit_code(code + 2 * extra, 5);
    emit_bits(value & ((1 << extra) - 1), extra);
}

static void deflate_chunk(unsigned char *input, int size)
{
    unsigned char previous[256];
    int offset = 0, key, match, count, byte;

    memset(previous, 0, sizeof(previous));
    while (offset < size) {
        count = 0;
        byte = input[offset];
        if (offset + 2 < size) {
            key = (byte ^ input[offset + 1] * 13 ^ input[offset + 2] * 53) & 255;
            match = previous[key] - 1;
            previous[key] = offset + 1;
            if (match >= 0) {
                while (offset + count < size &&
                    input[match + count] == input[offset + count]) count++;
            }
        }
        if (count >= 3) {
            emit_match(count, offset - match);
            offset += count;
        } else {
            if (byte < 144) emit_code(48 + byte, 8);
            else emit_code(256 + byte, 9);
            offset++;
        }
    }
}

static void checksum(unsigned char *crc, unsigned char *input, int size)
{
    int i, nibble, index;

    for (i = 0; i < size; i++) {
        crc[0] = crc[0] ^ input[i];
        for (nibble = 0; nibble < 2; nibble++) {
            index = (crc[0] & 15) * 4;
            crc[0] = ((crc[0] >> 4) | ((crc[1] & 15) << 4)) ^ crc_table[index];
            crc[1] = ((crc[1] >> 4) | ((crc[2] & 15) << 4)) ^ crc_table[index + 1];
            crc[2] = ((crc[2] >> 4) | ((crc[3] & 15) << 4)) ^ crc_table[index + 2];
            crc[3] = (crc[3] >> 4) ^ crc_table[index + 3];
        }
    }
}

static int compress_stream(int fd)
{
    unsigned char input[256], crc[4], length[4];
    char *header = "\x1f\x8b\x08\x00\x00\x00\x00\x00\x00\xff";
    int i, count, received, carry;

    memset(crc, 255, 4);
    memset(length, 0, 4);
    for (i = 0; i < 10; i++) emit_byte(header[i]);
    emit_bits(3, 3);             /* One final block with fixed Huffman codes. */
    while (!failed) {
        count = 0;
        while (count < (int)sizeof(input)) {
            received = read(fd, input + count, sizeof(input) - count);
            if (received < 0) return 1;
            if (!received) break;
            count += received;
        }
        if (!count) break;
        checksum(crc, input, count);
        carry = count;
        for (i = 0; i < 4; i++) {
            carry += length[i];
            length[i] = carry;
            carry = carry >> 8;
        }
        deflate_chunk(input, count);
        if (!received) break;
    }
    emit_code(0, 7);             /* End of block. */
    if (pending_bits) emit_byte(pending);
    for (i = 0; i < 4; i++) emit_byte(crc[i] ^ 255);
    for (i = 0; i < 4; i++) emit_byte(length[i]);
    flush_output();
    return failed;
}

int main(int argc, char **argv)
{
    int option, fd = 0, status;

    while ((option = getopt(argc, argv, "cn")) != -1)
        if (option != 'c' && option != 'n') break;
    if (option != -1 || argc - optind > 1) {
        fputs("usage: gzip [-cn] [FILE]\n", stderr);
        return 2;
    }
    if (optind < argc && strcmp(argv[optind], "-")) {
        fd = open(argv[optind], O_RDONLY);
        if (fd < 0) {
            fprintf(stderr, "gzip: cannot open %s\n", argv[optind]);
            return 1;
        }
    }
    status = compress_stream(fd);
    if (fd) close(fd);
    if (status) fputs("gzip: read or write failed\n", stderr);
    return status;
}
