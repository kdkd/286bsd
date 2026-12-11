#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* SHA-256 uses big-endian byte arrays to keep the arithmetic 16-bit. */
static unsigned char initial[32] = {
    0x6a,0x09,0xe6,0x67, 0xbb,0x67,0xae,0x85, 0x3c,0x6e,0xf3,0x72, 0xa5,0x4f,0xf5,0x3a,
    0x51,0x0e,0x52,0x7f, 0x9b,0x05,0x68,0x8c, 0x1f,0x83,0xd9,0xab, 0x5b,0xe0,0xcd,0x19
};
static unsigned char constants[256] = {
    0x42,0x8a,0x2f,0x98, 0x71,0x37,0x44,0x91, 0xb5,0xc0,0xfb,0xcf, 0xe9,0xb5,0xdb,0xa5,
    0x39,0x56,0xc2,0x5b, 0x59,0xf1,0x11,0xf1, 0x92,0x3f,0x82,0xa4, 0xab,0x1c,0x5e,0xd5,
    0xd8,0x07,0xaa,0x98, 0x12,0x83,0x5b,0x01, 0x24,0x31,0x85,0xbe, 0x55,0x0c,0x7d,0xc3,
    0x72,0xbe,0x5d,0x74, 0x80,0xde,0xb1,0xfe, 0x9b,0xdc,0x06,0xa7, 0xc1,0x9b,0xf1,0x74,
    0xe4,0x9b,0x69,0xc1, 0xef,0xbe,0x47,0x86, 0x0f,0xc1,0x9d,0xc6, 0x24,0x0c,0xa1,0xcc,
    0x2d,0xe9,0x2c,0x6f, 0x4a,0x74,0x84,0xaa, 0x5c,0xb0,0xa9,0xdc, 0x76,0xf9,0x88,0xda,
    0x98,0x3e,0x51,0x52, 0xa8,0x31,0xc6,0x6d, 0xb0,0x03,0x27,0xc8, 0xbf,0x59,0x7f,0xc7,
    0xc6,0xe0,0x0b,0xf3, 0xd5,0xa7,0x91,0x47, 0x06,0xca,0x63,0x51, 0x14,0x29,0x29,0x67,
    0x27,0xb7,0x0a,0x85, 0x2e,0x1b,0x21,0x38, 0x4d,0x2c,0x6d,0xfc, 0x53,0x38,0x0d,0x13,
    0x65,0x0a,0x73,0x54, 0x76,0x6a,0x0a,0xbb, 0x81,0xc2,0xc9,0x2e, 0x92,0x72,0x2c,0x85,
    0xa2,0xbf,0xe8,0xa1, 0xa8,0x1a,0x66,0x4b, 0xc2,0x4b,0x8b,0x70, 0xc7,0x6c,0x51,0xa3,
    0xd1,0x92,0xe8,0x19, 0xd6,0x99,0x06,0x24, 0xf4,0x0e,0x35,0x85, 0x10,0x6a,0xa0,0x70,
    0x19,0xa4,0xc1,0x16, 0x1e,0x37,0x6c,0x08, 0x27,0x48,0x77,0x4c, 0x34,0xb0,0xbc,0xb5,
    0x39,0x1c,0x0c,0xb3, 0x4e,0xd8,0xaa,0x4a, 0x5b,0x9c,0xca,0x4f, 0x68,0x2e,0x6f,0xf3,
    0x74,0x8f,0x82,0xee, 0x78,0xa5,0x63,0x6f, 0x84,0xc8,0x78,0x14, 0x8c,0xc7,0x02,0x08,
    0x90,0xbe,0xff,0xfa, 0xa4,0x50,0x6c,0xeb, 0xbe,0xf9,0xa3,0xf7, 0xc6,0x71,0x78,0xf2
};
/* Each row gives three bit counts and whether the last operation rotates. */
enum { SCHEDULE0 = 0, SCHEDULE1 = 4, ROUND0 = 8, ROUND1 = 12 };
static unsigned char rotations[16] = {
    7, 18, 3, 0,
    17, 19, 10, 0,
    2, 13, 22, 1,
    6, 11, 25, 1
};

static void add_word(unsigned char *out, unsigned char *word)
{
    int i, sum = 0;

    for (i = 3; i >= 0; i--) {
        sum = out[i] + word[i] + (sum >> 8);
        out[i] = sum & 255;
    }
}

static void xor_shift(unsigned char *out, unsigned char *word, int bits, int rotate)
{
    int offset = bits >> 3;
    int shift = bits & 7;
    int left = 8 - shift;
    int i, high;

    if (rotate) {
        for (i = 0; i < 4; i++) {
            high = (i + 4 - offset) & 3;
            out[i] = out[i] ^ ((word[high] >> shift) | (word[(high + 3) & 3] << left));
        }
    } else {
        out[offset] = out[offset] ^ (word[0] >> shift);
        for (i = offset + 1; i < 4; i++) {
            high = i - offset;
            out[i] = out[i] ^ ((word[high] >> shift) | (word[high - 1] << left));
        }
    }
}

static void sigma(unsigned char *out, unsigned char *word, unsigned char *options)
{
    memset(out, 0, 4);
    xor_shift(out, word, options[0], 1);
    xor_shift(out, word, options[1], 1);
    xor_shift(out, word, options[2], options[3]);
}

static void transform(unsigned char *block, unsigned char *state)
{
    unsigned char schedule[256];
    unsigned char work[32];
    unsigned char temporary[12];
    unsigned char *t1 = temporary;
    unsigned char *t2 = temporary + 4;
    unsigned char *mix = temporary + 8;
    unsigned char *word;
    int i, j;

    memcpy(schedule, block, 64);
    for (i = 64; i < 256; i += 4) {
        word = schedule + i;
        sigma(word, word - 60, rotations + SCHEDULE0);
        sigma(t1, word - 8, rotations + SCHEDULE1);
        add_word(word, t1);
        add_word(word, word - 28);
        add_word(word, word - 64);
    }
    memcpy(work, state, 32);
    for (i = 0; i < 256; i += 4) {
        sigma(t1, work + 16, rotations + ROUND1);
        for (j = 0; j < 4; j++)
            mix[j] = ((work[j+20] ^ work[j+24]) & work[j+16]) ^ work[j+24];
        add_word(t1, mix);
        add_word(t1, work + 28);
        add_word(t1, constants + i);
        add_word(t1, schedule + i);

        sigma(t2, work, rotations + ROUND0);
        for (j = 0; j < 4; j++)
            mix[j] = (work[j] & work[j+4]) | ((work[j] | work[j+4]) & work[j+8]);
        add_word(t2, mix);

        memmove(work + 4, work, 28);
        add_word(work + 16, t1);
        add_word(t1, t2);
        memcpy(work, t1, 4);
    }
    for (i = 0; i < 32; i += 4) add_word(state + i, work + i);
}

static int digest(int fd, unsigned char *state)
{
    unsigned char block[64];
    unsigned char bit_length[8];
    int size, used = 0, i, carry;
    int blocks = 1024;

    memcpy(state, initial, 32);
    memset(bit_length, 0, 8);
    /* The time trial reuses one generated block to avoid disk I/O. */
    if (fd < 0)
        for (i = 0; i < 64; i++) block[i] = i;
    for (;;) {
        if (fd < 0) {
            if (!blocks) break;
            blocks--;
            size = 64;
        } else size = read(fd, block + used, 64 - used);
        if (size < 0) return 1;
        if (!size) break;
        carry = size * 8;
        for (i = 7; i >= 0 && carry; i--) {
            carry += bit_length[i];
            bit_length[i] = carry & 255;
            carry = carry >> 8;
        }
        used += size;
        if (used == 64) {
            transform(block, state);
            used = 0;
        }
    }
    block[used++] = 128;
    memset(block + used, 0, 64 - used);
    if (used > 56) {
        transform(block, state);
        memset(block, 0, 56);
    }
    memcpy(block + 56, bit_length, 8);
    transform(block, state);
    return 0;
}

static int print_digest(char *name, int quiet, int reverse, int trial)
{
    char *hex = "0123456789abcdef";
    char result[65];
    unsigned char state[32];
    int fd = 0, i, failed;

    if (name && !strcmp(name, "-")) name = 0;
    if (name) fd = open(name, O_RDONLY);
    if (trial) {
        puts("SHA256 time trial: 64 KiB");
        fd = -1;
    }
    failed = (fd < 0 && !trial) || digest(fd, state);
    if (fd > 0) close(fd);
    if (failed) {
        fprintf(stderr, "sha256: cannot read %s\n", name ? name : "standard input");
        return 1;
    }
    for (i = 0; i < 32; i++) {
        result[i * 2] = hex[state[i] >> 4];
        result[i * 2 + 1] = hex[state[i] & 15];
    }
    result[64] = 0;
    if (!name || quiet) puts(result);
    else if (reverse) printf("%s %s\n", result, name);
    else printf("SHA256 (%s) = %s\n", name, result);
    return 0;
}

int main(int argc, char **argv)
{
    int option, quiet = 0, reverse = 0, failed = 0, i;

    if (argc == 2 && !strcmp(argv[1], "-t")) return print_digest(0, 1, 0, 1);
    while ((option = getopt(argc, argv, "qr")) != -1) {
        if (option == 'q') quiet = 1;
        else if (option == 'r') reverse = 1;
        else {
            fprintf(stderr, "usage: sha256 [-qr] [FILE ...] | sha256 -t\n");
            return 2;
        }
    }
    if (optind == argc) return print_digest(0, quiet, reverse, 0);
    for (i = optind; i < argc; i++)
        if (print_digest(argv[i], quiet, reverse, 0)) failed = 1;
    return failed;
}
