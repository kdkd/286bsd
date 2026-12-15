#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define SECTOR_BYTES 512
#define BOOT_HEADER 128
#define DIR_FIRST 4096
#define DIR_GROUPS 16
#define DIR_STRIDE 898
#define DIR_ENTRY 64
#define DIR_NAME 57
#define WIDE_MIN_HIGH 146

static int word(char *bytes)
{
    return (bytes[0] & 255) | ((bytes[1] & 255) << 8);
}

static int checksum(char *bytes, int sum)
{
    int offset;
    for (offset = 0; offset < SECTOR_BYTES; offset += 2)
        sum = ((sum << 1) | ((sum >> 15) & 1)) + word(bytes + offset);
    return sum;
}

static int seek_sector(int fd, int sector)
{
    int position[2];
    position[0] = sector << 9;
    position[1] = sector >> 7;
    return lseek32(fd, position, SEEK_SET);
}

static int read_sector(int fd, char *bytes)
{
    int filled = 0, count;
    while (filled < SECTOR_BYTES) {
        count = read(fd, bytes + filled, SECTOR_BYTES - filled);
        if (count <= 0) return 1;
        filled += count;
    }
    return 0;
}

static int check_boot(int fd, char *sector)
{
    int count, expected, remaining, sum = 0;
    if (seek_sector(fd, BOOT_HEADER) || read_sector(fd, sector) ||
        memcmp(sector, "286BSD-BOOT-v1", 15)) return 0;
    count = word(sector + 16);
    expected = word(sector + 18);
    if (count < 1 || count > 127) return 0;
    for (remaining = count; remaining; remaining--) {
        if (read_sector(fd, sector)) return 0;
        sum = checksum(sector, sum);
    }
    if (sum != expected) return 0;
    return count;
}

/* An unused alternate bank is zero-filled on a new image. */
static int check_bank(int fd, int lba, char *sector, int *generation)
{
    int offset, size, expected;
    if (seek_sector(fd, lba) || read_sector(fd, sector)) return -1;
    if (memcmp(sector, "286BSD-SPOOL-v6", 16)) {
        for (offset = 0; offset < SECTOR_BYTES; offset++)
            if (sector[offset]) return -1;
        return 0;
    }
    expected = word(sector + 18);
    sector[18] = 0;
    sector[19] = 0;
    if (checksum(sector, 0) != expected) return -1;
    *generation = word(sector + 16);
    for (offset = DIR_ENTRY; offset < SECTOR_BYTES; offset += DIR_ENTRY) {
        size = 0;
        while (size < DIR_NAME && sector[offset + size]) size++;
        if (size == DIR_NAME) return -1;
    }
    return 1;
}

static int check_image(int fd)
{
    char sector[SECTOR_BYTES];
    int length[2] = {0, 0};
    int generations[2];
    int count, group, lba, first, second, failed = 0;
    if (lseek32(fd, length, SEEK_END) || length[1] < WIDE_MIN_HIGH ||
        (length[0] & 511) || seek_sector(fd, 0) || read_sector(fd, sector) ||
        memcmp(sector, "286BSD-SWAP-v1", 15)) {
        fputs("fsck_cf: expected a wide 286BSD CF image\r\n", stderr);
        return 1;
    }
    count = check_boot(fd, sector);
    if (!count) {
        fputs("fsck_cf: invalid kernel header or checksum\r\n", stderr);
        failed = 1;
    } else printf("Kernel: %d sectors verified\r\n", count);
    lba = DIR_FIRST;
    for (group = 1; group <= DIR_GROUPS; group++) {
        first = check_bank(fd, lba, sector, generations);
        second = check_bank(fd, lba + 1, sector, generations + 1);
        if (first < 1 && second < 1) {
            printf("Directory group %d: no valid bank\r\n", group);
            failed = 1;
        } else if (first < 0 || second < 0 ||
                   (!first && generations[1] != 1) ||
                   (!second && generations[0] != 1)) {
            printf("Directory group %d: one damaged bank\r\n", group);
            failed = 1;
        }
        lba += DIR_STRIDE;
    }
    if (!failed) printf("Directory: %d groups verified\r\n", DIR_GROUPS);
    return failed;
}

int main(int argc, char **argv)
{
    int arg = 1, fd, result;
    if (argc == 3 && !strcmp(argv[1], "-n")) arg++;
    if (argc != arg + 1) {
        fputs("usage: fsck_cf [-n] IMAGE\r\n", stderr);
        return 2;
    }
    fd = open(argv[arg], O_RDONLY);
    if (fd < 0) {
        fputs("fsck_cf: cannot open image\r\n", stderr);
        return 1;
    }
    result = check_image(fd);
    close(fd);
    return result;
}
