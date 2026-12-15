#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

static int checksum;

static int header_word(char *bytes, int offset)
{
    return ((bytes[offset] & 255) << 8) | (bytes[offset + 1] & 255);
}

/* Sum the declared story bytes from byte 64, modulo one Z-machine word. */
static int sum_story(int fd, int low, int high)
{
    char chunk[128];
    int count, received, i;

    while (low || high) {
        count = 128;
        if (!high && low >= 0 && low < count) count = low;
        received = read(fd, chunk, count);
        if (received <= 0) return 1;
        if (low >= 0 && low < received) high--;
        low -= received;
        for (i = 0; i < received; i++) checksum += chunk[i] & 255;
    }
    return 0;
}

static int story_info(int fd)
{
    char header[64];
    char serial[7];
    int end[2];
    int size, low, high, i, expected;

    if (fread(header, 1, 64, fdopen(fd, "r")) != 64 || header[0] != 3) {
        puts("zinfo: expected a version 3 story header");
        return 1;
    }
    for (i = 0; i < 6; i++) {
        serial[i] = header[18 + i];
        if (serial[i] < ' ' || serial[i] > '~') serial[i] = '?';
    }
    serial[6] = 0;
    printf("Z-machine version 3, release %u, serial %s\n", header_word(header, 2), serial);
    printf("Start: %u, static memory: %u, dictionary: %u\n",
        header_word(header, 6), header_word(header, 14), header_word(header, 8));
    size = header_word(header, 26);
    if (!size) {
        puts("Story header has no length or checksum.");
        return 0;
    }
    low = size << 1;
    high = (size >> 15) & 1;
    if (!high && low >= 0 && low < 64) {
        puts("zinfo: invalid story length");
        return 1;
    }
    end[0] = 0;
    end[1] = 0;
    if (lseek32(fd, end, SEEK_END) || end[1] < high ||
        (end[1] == high && (end[0] ^ 0x8000) < (low ^ 0x8000))) {
        puts("zinfo: truncated or unreadable story");
        return 1;
    }
    end[0] = 64;
    end[1] = 0;
    if (low >= 0 && low < 64) high--;
    if (lseek32(fd, end, SEEK_SET) || sum_story(fd, low - 64, high)) {
        puts("zinfo: could not read story data");
        return 1;
    }
    expected = header_word(header, 28);
    if (checksum != expected) {
        printf("zinfo: checksum mismatch, found %u, expected %u\n", checksum, expected);
        return 1;
    }
    printf("Verified %u story words, checksum %u\n", size, expected);
    return 0;
}

int main(int argc, char **argv)
{
    int fd, status;

    if (argc != 2) {
        puts("usage: zinfo STORY");
        return 1;
    }
    fd = open(argv[1], O_RDONLY);
    if (fd < 0) {
        puts("zinfo: cannot open story");
        return 1;
    }
    status = story_info(fd);
    close(fd);
    return status;
}
