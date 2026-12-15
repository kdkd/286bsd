#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int crc_words[32] = {
    0x0000, 0x1064, 0x20c8, 0x30ac, 0x4190, 0x51f4, 0x6158, 0x713c,
    0x8320, 0x9344, 0xa3e8, 0xb38c, 0xc2b0, 0xd2d4, 0xe278, 0xf21c,
    0x0000, 0x1db7, 0x3b6e, 0x26d9, 0x76dc, 0x6b6b, 0x4db2, 0x5005,
    0xedb8, 0xf00f, 0xd6d6, 0xcb61, 0x9b64, 0x86d3, 0xa00a, 0xbdbd
};
static unsigned char reverse_nibble[16] = {
    0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15
};
static unsigned char output[128];
static int queued, pending, pending_bits, failed, output_fd;

static void flush_output(void)
{
    int start = 0, sent;

    while (start < queued && !failed) {
        sent = write(output_fd, output + start, queued - start);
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

/* Shift the reflected CRC four bits at a time using two 16-bit words. */
static void checksum(int *crc, unsigned char *input, int size)
{
    int i, nibble, index;
    int low = crc[0], high = crc[1];

    for (i = 0; i < size; i++) {
        low ^= input[i];
        for (nibble = 0; nibble < 2; nibble++) {
            index = low & 15;
            low = (((low >> 4) & 4095) | ((high & 15) << 12)) ^ crc_words[index];
            high = ((high >> 4) & 4095) ^ crc_words[index + 16];
        }
    }
    crc[0] = low;
    crc[1] = high;
}

static int compress_stream(int fd, int destination)
{
    unsigned char input[256], length[4];
    int crc[2];
    char *header = "\x1f\x8b\x08\x00\x00\x00\x00\x00\x00\xff";
    int i, count, received, carry;

    output_fd = destination;
    queued = pending = pending_bits = failed = 0;
    crc[0] = 65535;
    crc[1] = 65535;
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
    for (i = 0; i < 2; i++) {
        emit_byte((crc[i] & 255) ^ 255);
        emit_byte(((crc[i] >> 8) & 255) ^ 255);
    }
    for (i = 0; i < 4; i++) emit_byte(length[i]);
    flush_output();
    return failed;
}

static int compress_named(int fd, char *name)
{
#ifdef __286BSD__
    int info[3];
#else
    struct stat info;
#endif
    char archive[64];
    int length = strlen(name), destination, status, mode = 0;

#ifdef __286BSD__
    if (!fstat(fd, info)) mode = info[0];
#else
    if (!fstat(fd, &info)) mode = info.st_mode;
#endif
    if ((mode & S_IFMT) != S_IFREG) {
        fprintf(stderr, "gzip: %s is not a regular file\n", name);
        return 1;
    }
    if (length > (int)sizeof(archive) - 4) {
        fprintf(stderr, "gzip: filename too long: %s\n", name);
        return 1;
    }
    memcpy(archive, name, length);
    memcpy(archive + length, ".gz", 4);
    destination = open(archive, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (destination < 0) {
        fprintf(stderr, "gzip: cannot create %s\n", archive);
        return 1;
    }
    status = compress_stream(fd, destination);
    if (close(destination)) status = 1;
    if (status) {
        unlink(archive);
        fprintf(stderr, "gzip: read or write failed: %s\n", archive);
    }
    return status;
}

static int stream_stdout(int fd)
{
    int status = compress_stream(fd, 1);

    if (status) fputs("gzip: read or write failed\n", stderr);
    return status;
}

static int usage(void)
{
    fputs("usage: gzip [-cn] [FILE ...]\n       gzip -k [-n] FILE ...\n", stderr);
    return 2;
}

int main(int argc, char **argv)
{
    int option, fd, named = 0, to_stdout = 0, status = 0;
    char *name;

    while ((option = getopt(argc, argv, "ckn")) != -1) {
        if (option == 'k') named = 1;
        else if (option == 'c') to_stdout = 1;
        else if (option != 'n') return usage();
    }
    if (to_stdout) named = 0;
    if (optind == argc) {
        if (named) return usage();
        return stream_stdout(0);
    }
    while (optind < argc) {
        name = argv[optind++];
        if (!strcmp(name, "-")) {
            if (named) return usage();
            if (stream_stdout(0)) return 1;
            continue;
        }
        fd = open(name, O_RDONLY);
        if (fd < 0) {
            fprintf(stderr, "gzip: cannot open %s\n", name);
            status = 1;
            continue;
        }
        if (named) {
            if (compress_named(fd, name)) status = 1;
        } else if (stream_stdout(fd)) {
            close(fd);
            return 1;
        }
        close(fd);
    }
    return status;
}
