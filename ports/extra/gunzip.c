#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "inflate.inc"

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
