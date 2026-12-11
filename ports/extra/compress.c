#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define FIRST_CODE 257
#define INITIAL_WIDTH 9
#define HASH_BYTES 2048
#define HASH_13_BYTES 1024
#define ENTRY_BYTES 5
#define IO_BYTES 128
#define MAX_WIDTH 13

static unsigned char input[IO_BYTES];
static unsigned char output[IO_BYTES];
static unsigned char group[MAX_WIDTH];
static int group_bits, output_used;

static int drain(void)
{
    int pos = 0, count;

    while (pos < output_used) {
        count = write(1, &output[pos], output_used - pos);
        if (count < 1) return 1;
        pos += count;
    }
    output_used = 0;
    return 0;
}

static int send_group(int bytes)
{
    if (!group_bits) return 0;
    if (output_used + bytes > IO_BYTES && drain()) return 1;
    memcpy(&output[output_used], group, bytes);
    output_used += bytes;
    group_bits = 0;
    memset(group, 0, MAX_WIDTH);
    return 0;
}

static int send_code(int code, int width)
{
    int index = group_bits >> 3, shift = group_bits & 7;

    group[index] = group[index] | ((code & (255 >> shift)) << shift);
    group[index + 1] = code >> (8 - shift);
    if (width + shift > 16) group[index + 2] = code >> (16 - shift);
    group_bits += width;
    if (group_bits == width * 8) return send_group(width);
    return 0;
}

static int read_word(unsigned char *bytes)
{
    return bytes[0] | (bytes[1] << 8);
}

static void store_word(unsigned char *bytes, int word)
{
    bytes[0] = word & 255;
    bytes[1] = word >> 8;
}

static int pack(int fd, int max_width)
{
    int capacity = 1 << max_width, width = INITIAL_WIDTH, next = FIRST_CODE;
    int hash_bytes = max_width == 13 ? HASH_13_BYTES : HASH_BYTES;
    int hash_mask = hash_bytes / 2 - 1;
    int count, i, parent = -1, byte, code;
    unsigned char *table;
    unsigned char *bucket;
    unsigned char *entry;

    /* Each entry holds a parent code, the next code in its bucket, and
     * the final byte. Only the bucket heads need to be initialized.
     * Use fewer buckets so that the 13-bit dictionary fits in the heap.
     */
    table = malloc(hash_bytes + (capacity - FIRST_CODE) * ENTRY_BYTES);
    if (!table) return -1;
    memset(table, 0, hash_bytes);
    output[0] = 0x1f;
    output[1] = 0x9d;
    output[2] = 128 | max_width;
    output_used = 3;
    while ((count = read(fd, input, IO_BYTES)) > 0) {
        for (i = 0; i < count; i++) {
            byte = input[i];
            if (parent < 0) {
                parent = byte;
                continue;
            }
            bucket = table + 2 * ((parent ^ (byte << 2) ^ (parent >> 7)) & hash_mask);
            code = read_word(bucket);
            while (code) {
                entry = table + hash_bytes + (code - FIRST_CODE) * ENTRY_BYTES;
                if (byte == entry[4] && parent == read_word(entry)) break;
                code = read_word(entry + 2);
            }
            if (code) {
                parent = code;
                continue;
            }
            if (send_code(parent, width)) return 1;
            /* The decoder advances its dictionary one code later. */
            if (next == (1 << width) && width < max_width) {
                if (send_group(width)) return 1;
                width++;
            }
            if (next < capacity) {
                entry = table + hash_bytes + (next - FIRST_CODE) * ENTRY_BYTES;
                store_word(entry, parent);
                store_word(entry + 2, read_word(bucket));
                entry[4] = byte;
                store_word(bucket, next++);
            }
            parent = byte;
        }
    }
    free(table);
    if (count < 0) return 1;
    if (parent >= 0 && send_code(parent, width)) return 1;
    if (send_group((group_bits + 7) >> 3)) return 1;
    return drain();
}

static int usage(void)
{
    write(2, "usage: compress [-c] [-b 10|11|12|13] [FILE]\r\n", 46);
    return 2;
}

int main(int argc, char **argv)
{
    int fd = 0, width = 12, i = 1, stdout_only = 0, status = 1;
    char *arg;

    while (i < argc) {
        arg = argv[i];
        if (!strcmp(arg, "-c")) stdout_only = 1;
        else if (!strncmp(arg, "-b", 2)) {
            arg += 2;
            if (!*arg) {
                i++;
                if (i == argc) return usage();
                arg = argv[i];
            }
            if (arg[0] != '1' || arg[1] < '0' || arg[1] > '3' || arg[2]) return usage();
            width = 10 + arg[1] - '0';
        } else if (!strcmp(arg, "--")) {
            i++;
            break;
        } else {
            if (arg[0] == '-' && arg[1]) return usage();
            break;
        }
        i++;
    }
    if (argc - i > 1) return usage();
    if (i < argc && strcmp(argv[i], "-")) {
        if (!stdout_only) return usage();
        fd = open(argv[i], O_RDONLY);
    }
    if (fd >= 0) status = pack(fd, width);
    if (fd > 0) close(fd);
    if (status < 0) write(2, "compress: extended memory required\r\n", 36);
    else if (status) write(2, "compress: input or output error\r\n", 33);
    return status != 0;
}
