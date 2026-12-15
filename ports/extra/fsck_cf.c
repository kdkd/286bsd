#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { SECTOR_BYTES = 512, BOOT_HEADER = 128, WIDE_MIN_HIGH = 146 };
enum { DIR_FIRST = 4096, DIR_GROUPS = 16, DIR_STRIDE = 898, DIR_SLOTS = 128 };
enum { DIR_ENTRY = 64, DIR_NAME = 57, DIR_PARENT = 58, DIR_ID = 62 };
enum { DIR_PRESENT = 256, DIR_ISDIR = 128 };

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

static void save_group(char *sector, int group, int *links)
{
    int offset, slot = group * 8 + 1;
    for (offset = DIR_ENTRY; offset < SECTOR_BYTES; offset += DIR_ENTRY) {
        if (sector[offset]) {
            links[slot * 3] = DIR_PRESENT | (sector[offset + DIR_NAME] & 255);
            links[slot * 3 + 1] = word(sector + offset + DIR_ID);
            links[slot * 3 + 2] = word(sector + offset + DIR_PARENT);
        } else links[slot * 3] = 0;
        slot++;
    }
}

static int bad_parent(int *links, int slot)
{
    int steps, parent, id, flags;
    for (steps = 0; steps < DIR_SLOTS; steps++) {
        parent = links[slot * 3] & 127;
        id = links[slot * 3 + 2];
        if (!parent) return id != 0;
        flags = links[parent * 3];
        if (!(flags & DIR_PRESENT) || !(flags & DIR_ISDIR) || links[parent * 3 + 1] != id)
            return 1;
        slot = parent;
    }
    return 1;
}

static int check_groups(int fd, char *sector, int *links)
{
    int generations[2];
    int group, lba = DIR_FIRST, first, second, failed = 0;
    for (group = 0; group < DIR_GROUPS; group++) {
        first = check_bank(fd, lba, sector, generations);
        if (first > 0) save_group(sector, group, links);
        second = check_bank(fd, lba + 1, sector, generations + 1);
        /* The kernel uses signed 16-bit differences across rollover. */
        if (second > 0 && (first < 1 || (short)(generations[1] - generations[0]) > 0))
            save_group(sector, group, links);
        if (first < 1 && second < 1) {
            printf("Directory group %d: no valid bank\r\n", group + 1);
            failed |= 2;
        } else if (first < 0 || second < 0 || (!first && generations[1] != 1) ||
                   (!second && generations[0] != 1)) {
            printf("Directory group %d: one damaged bank\r\n", group + 1);
            failed |= 1;
        }
        lba += DIR_STRIDE;
    }
    return failed;
}

static int check_image(int fd, int *links)
{
    char sector[SECTOR_BYTES];
    int length[2] = {0, 0};
    int count, slot, failed;
    if (lseek32(fd, length, SEEK_END) || length[1] < WIDE_MIN_HIGH ||
        (length[0] & 511) || seek_sector(fd, 0) || read_sector(fd, sector) ||
        memcmp(sector, "286BSD-SWAP-v1", 15)) {
        fputs("fsck_cf: expected a wide 286BSD CF image\r\n", stderr);
        return 1;
    }
    count = check_boot(fd, sector);
    if (!count) fputs("fsck_cf: invalid kernel header or checksum\r\n", stderr);
    else printf("Kernel: %d sectors verified\r\n", count);
    failed = check_groups(fd, sector, links);
    if (!(failed & 2)) {
        for (slot = 1; slot < DIR_SLOTS; slot++) {
            if (links[slot * 3] && bad_parent(links, slot)) {
                printf("Directory slot %d: invalid parent chain\r\n", slot);
                failed = 1;
            }
        }
    }
    if (!failed) printf("Directory: %d groups verified\r\n", DIR_GROUPS);
    return !count || failed;
}

int main(int argc, char **argv)
{
    int links[DIR_SLOTS * 3];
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
    memset(links, 0, sizeof(links));
    result = check_image(fd, links);
    close(fd);
    return result;
}
