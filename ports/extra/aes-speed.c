#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <openssl/aes.h>

static const unsigned char key_bytes[AES_BLOCK_SIZE] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f
};
static const unsigned char plaintext[AES_BLOCK_SIZE] = {
    0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
    0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff
};
static const unsigned char ciphertext[AES_BLOCK_SIZE] = {
    0x69, 0xc4, 0xe0, 0xd8, 0x6a, 0x7b, 0x04, 0x30,
    0xd8, 0xcd, 0xb7, 0x80, 0x70, 0xb4, 0xc5, 0x5a
};

int main(int argc, char **argv)
{
    AES_KEY key;
    unsigned char chain[AES_BLOCK_SIZE];
    struct timespec start, finish;
    unsigned long count = 4096;
    unsigned long block;
    long seconds, nanos;
    unsigned int byte;
    char *end;

    if (argc == 2) {
        count = strtoul(argv[1], &end, 10);
        if (!count || count > 65536 || *end ||
            argv[1][0] < '0' || argv[1][0] > '9')
            count = 0;
    }
    if (!count || argc > 2) {
        fputs("usage: aes-speed [blocks]\n", stderr);
        return 2;
    }

    if (AES_set_encrypt_key(key_bytes, 128, &key))
        return 1;
    AES_encrypt(plaintext, chain, &key);
    if (memcmp(chain, ciphertext, sizeof(chain))) {
        fputs("AES-128 known-answer test failed\n", stderr);
        return 1;
    }

    memset(chain, 0, sizeof(chain));
    if (clock_gettime(CLOCK_MONOTONIC, &start))
        return 1;
    /* CBC with a zero IV and zero-filled input. */
    for (block = 0; block < count; block++)
        AES_encrypt(chain, chain, &key);
    if (clock_gettime(CLOCK_MONOTONIC, &finish))
        return 1;

    seconds = finish.tv_sec - start.tv_sec;
    nanos = finish.tv_nsec - start.tv_nsec;
    if (nanos < 0) {
        seconds--;
        nanos += 1000000000L;
    }
    printf("OpenSSL AES-128-CBC  %lu bytes  %ld.%06ld s\n",
        count * AES_BLOCK_SIZE, seconds, nanos / 1000L);
    for (byte = 0; byte < sizeof(chain); byte++)
        printf("%02x", (unsigned int)chain[byte]);
    putchar('\n');
    return 0;
}
