#include <fcntl.h>
#include <string.h>
#include <unistd.h>

static int digit(int value)
{
    value &= 15;
    return value < 10 ? value + '0' : value - 10 + 'a';
}

static int emit(char *line, int size)
{
    int pos = 0, count;
    while (pos < size) {
        count = write(1, &line[pos], size - pos);
        if (count <= 0) return 1;
        pos += count;
    }
    return 0;
}

/* Compare low words as unsigned. */
static int below(int a, int b)
{
    return (a ^ 0x8000) < (b ^ 0x8000);
}

static int limited(int *remaining, int maximum)
{
    if (!remaining[1] && below(remaining[0], maximum))
        return remaining[0];
    return maximum;
}

static void consume(int *remaining, int count)
{
    remaining[1] = remaining[1] - below(remaining[0], count);
    remaining[0] = remaining[0] - count;
}

static int show(char *row, int used, int *position)
{
    char line[80];
    int col, i, byte;
    byte = position[0];
    for (i = 7; i >= 0; i--) {
        line[i] = digit(byte);
        byte = byte >> 4;
        if (i == 4) byte = position[1];
    }
    col = 8;
    if (used) {
        memset(&line[8], ' ', 52);
        line[60] = '|';
        for (i = 0; i < used; i++) {
            byte = row[i] & 255;
            col = 10 + 3 * i + (i >= 8);
            line[col] = digit(byte >> 4);
            line[col + 1] = digit(byte);
            line[61 + i] = byte >= ' ' && byte <= '~' ? byte : '.';
        }
        col = 61 + used;
        line[col++] = '|';
    }
    line[col++] = '\r';
    line[col++] = '\n';
    return emit(line, col);
}

static int dump(int fd, int verbose, int *position, int *remaining)
{
    char input[512];
    char row[16];
    char prior[16];
    int used, count, limit, same, seen = 0, repeated = 0;
    int next = 0, end = 0;
    if (!limited(remaining, 16)) return 0;
    while ((limit = limited(remaining, 16))) {
        used = 0;
        while (used < limit) {
            if (next == end) {
                /* Bytes already in this row still count against -n. */
                count = read(fd, input, limited(remaining, sizeof input + used) - used);
                if (count < 0) return 1;
                if (!count) break;
                next = 0;
                end = count;
            }
            count = end - next;
            if (count > limit - used) count = limit - used;
            memcpy(row + used, input + next, count);
            next += count;
            used += count;
        }
        if (!used) break;
        same = !verbose && seen && used == 16 && !memcmp(row, prior, 16);
        if (same) {
            if (!repeated && emit("*\r\n", 3)) return 1;
        } else {
            if (show(row, used, position)) return 1;
            if (used == 16) memcpy(prior, row, 16);
        }
        seen = 1;
        repeated = same;
        count = position[0] + used;
        if (below(count, used)) position[1]++;
        position[0] = count;
        if (remaining[1] >= 0) consume(remaining, used);
    }
    if (position[0] || position[1]) return show(row, 0, position);
    return 0;
}

static int getoffset(char *text, int *position)
{
    int bytes[4];
    int base = 10, i = 0, j, n, carry;
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        base = 16;
        i = 2;
    }
    if (!text[i]) return 1;
    memset(bytes, 0, 8);
    while (text[i]) {
        n = text[i++];
        if (n >= '0' && n <= '9') carry = n - '0';
        else {
            n |= 32;
            if (n < 'a' || n > 'f') return 1;
            carry = n - 'a' + 10;
        }
        if (carry >= base) return 1;
        for (j = 0; j < 4; j++) {
            n = bytes[j] * base + carry;
            bytes[j] = n & 255;
            carry = n >> 8;
        }
        if (carry || bytes[3] >= 128) return 1;
    }
    position[0] = (bytes[1] << 8) | bytes[0];
    position[1] = (bytes[3] << 8) | bytes[2];
    return 0;
}

static int skipbytes(int fd, int *position)
{
    char discard[512];
    int size[2];
    int count, limit;
    if (!position[0] && !position[1]) return 0;
    memset(size, 0, 4);
    if (!lseek32(fd, size, SEEK_END)) {
        if (size[1] < position[1] ||
            (size[1] == position[1] && below(size[0], position[0]))) memcpy(position, size, 4);
        return lseek32(fd, position, SEEK_SET);
    }
    memcpy(size, position, 4);
    while ((limit = limited(size, sizeof(discard)))) {
        count = read(fd, discard, limit);
        if (count < 0) return 1;
        if (!count) break;
        consume(size, count);
    }
    position[1] = position[1] - size[1] - below(position[0], size[0]);
    position[0] = position[0] - size[0];
    return 0;
}

static int usage(void)
{
    char *message = "usage: hd [-Cv] [-n COUNT] [-s OFFSET] [FILE]\r\n";
    write(2, message, strlen(message));
    return 2;
}

int main(int argc, char **argv)
{
    int option, verbose = 0, fd = 0;
    int position[2];
    int count[2];
    memset(position, 0, 4);
    /* A negative high word marks an uncapped dump. */
    count[0] = 0;
    count[1] = -1;
    while ((option = getopt(argc, argv, "Cn:s:v")) != -1) {
        if (option == 'n') {
            if (getoffset(optarg, count)) return usage();
        } else if (option == 's') {
            if (getoffset(optarg, position)) return usage();
        } else if (option == 'v') verbose = 1;
        else if (option != 'C') return usage();
    }
    if (optind + 1 < argc) return usage();
    if (optind < argc && strcmp(argv[optind], "-")) fd = open(argv[optind], O_RDONLY);
    if (fd < 0 || skipbytes(fd, position) || dump(fd, verbose, position, count)) {
        write(2, "hd: input or output error\r\n", 27);
        return 1;
    }
    return 0;
}
