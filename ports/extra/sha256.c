#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define INPUT_BYTES 256

/* SHA-256 uses big-endian byte arrays to keep the arithmetic 16-bit. */
static unsigned char initial[] =
    "\x6a\x09\xe6\x67\xbb\x67\xae\x85\x3c\x6e\xf3\x72\xa5\x4f\xf5\x3a"
    "\x51\x0e\x52\x7f\x9b\x05\x68\x8c\x1f\x83\xd9\xab\x5b\xe0\xcd\x19";
static unsigned char constants[] =
    "\x42\x8a\x2f\x98\x71\x37\x44\x91\xb5\xc0\xfb\xcf\xe9\xb5\xdb\xa5"
    "\x39\x56\xc2\x5b\x59\xf1\x11\xf1\x92\x3f\x82\xa4\xab\x1c\x5e\xd5"
    "\xd8\x07\xaa\x98\x12\x83\x5b\x01\x24\x31\x85\xbe\x55\x0c\x7d\xc3"
    "\x72\xbe\x5d\x74\x80\xde\xb1\xfe\x9b\xdc\x06\xa7\xc1\x9b\xf1\x74"
    "\xe4\x9b\x69\xc1\xef\xbe\x47\x86\x0f\xc1\x9d\xc6\x24\x0c\xa1\xcc"
    "\x2d\xe9\x2c\x6f\x4a\x74\x84\xaa\x5c\xb0\xa9\xdc\x76\xf9\x88\xda"
    "\x98\x3e\x51\x52\xa8\x31\xc6\x6d\xb0\x03\x27\xc8\xbf\x59\x7f\xc7"
    "\xc6\xe0\x0b\xf3\xd5\xa7\x91\x47\x06\xca\x63\x51\x14\x29\x29\x67"
    "\x27\xb7\x0a\x85\x2e\x1b\x21\x38\x4d\x2c\x6d\xfc\x53\x38\x0d\x13"
    "\x65\x0a\x73\x54\x76\x6a\x0a\xbb\x81\xc2\xc9\x2e\x92\x72\x2c\x85"
    "\xa2\xbf\xe8\xa1\xa8\x1a\x66\x4b\xc2\x4b\x8b\x70\xc7\x6c\x51\xa3"
    "\xd1\x92\xe8\x19\xd6\x99\x06\x24\xf4\x0e\x35\x85\x10\x6a\xa0\x70"
    "\x19\xa4\xc1\x16\x1e\x37\x6c\x08\x27\x48\x77\x4c\x34\xb0\xbc\xb5"
    "\x39\x1c\x0c\xb3\x4e\xd8\xaa\x4a\x5b\x9c\xca\x4f\x68\x2e\x6f\xf3"
    "\x74\x8f\x82\xee\x78\xa5\x63\x6f\x84\xc8\x78\x14\x8c\xc7\x02\x08"
    "\x90\xbe\xff\xfa\xa4\x50\x6c\xeb\xbe\xf9\xa3\xf7\xc6\x71\x78\xf2";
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
        out[i] = sum;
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
    unsigned char block[INPUT_BYTES];
    unsigned char bit_length[8];
    int size, used = 0, i, carry;
    int blocks = 1024 / (INPUT_BYTES / 64);

    memcpy(state, initial, 32);
    memset(bit_length, 0, 8);
    if (fd < 0)
        for (i = 0; i < INPUT_BYTES; i++) block[i] = i & 63;
    for (;;) {
        if (fd < 0) {
            if (!blocks--) break;
            size = INPUT_BYTES;
        } else size = read(fd, block + used, INPUT_BYTES - used);
        if (size < 0) return 1;
        if (!size) break;
        carry = size * 8;
        for (i = 7; i >= 0 && carry; i--) {
            carry += bit_length[i];
            bit_length[i] = carry;
            carry = carry >> 8;
        }
        used += size;
        for (i = 0; used >= 64; i += 64) {
            transform(block + i, state);
            used -= 64;
        }
        if (used) memmove(block, block + i, used);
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

static int print_digest(char *name, int quiet, int reverse, int trial, const char *expected)
{
    char *hex = "0123456789abcdef";
    char result[65];
    unsigned char state[32];
    int fd = 0, i, failed, mismatch = 0;

    if (name && !strcmp(name, "-")) name = 0;
    if (name) fd = open(name, O_RDONLY);
    if (trial) {
        puts("SHA256 time trial: 64 KiB");
        fd = -1;
    }
    failed = 1;
    if (trial || fd >= 0) failed = digest(fd, state);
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
    if (expected) {
        for (i = 0; result[i]; i++)
            if (tolower((unsigned char)expected[i]) != result[i]) break;
        if (expected[i] || result[i]) mismatch = 2;
    }
    if (!name || quiet) fputs(result, stdout);
    else if (reverse) printf("%s %s", result, name);
    else printf("SHA256 (%s) = %s", name, result);
    if (mismatch && !quiet) puts(" [ Failed ]");
    else putchar('\n');
    return mismatch;
}

int main(int argc, char **argv)
{
    int option, quiet = 0, reverse = 0, status = 0, i;
    const char *expected = 0;

    if (argc == 2 && !strcmp(argv[1], "-t")) return print_digest(0, 1, 0, 1, 0);
    while ((option = getopt(argc, argv, "c:qr")) != -1) {
        if (option == 'q') quiet = 1;
        else if (option == 'r') reverse = 1;
        else if (option == 'c') expected = optarg;
        else {
            fputs("usage: sha256 [-qr] [-c DIGEST] [FILE ...] | sha256 -t\n", stderr);
            return 2;
        }
    }
    if (optind == argc) return print_digest(0, quiet, reverse, 0, expected);
    for (i = optind; i < argc; i++)
        status |= print_digest(argv[i], quiet, reverse, 0, expected);
    return (status & 1) ? 1 : status;
}
