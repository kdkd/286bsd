#include <fcntl.h>
#include <string.h>
#include <unistd.h>

static char row[16], prior[16];
static int used, seen, repeated;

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

static void consume(int *remaining, int low, int high)
{
    remaining[1] = remaining[1] - high - below(remaining[0], low);
    remaining[0] = remaining[0] - low;
}

static void advance(int *position, int low, int high)
{
    int sum = position[0] + low;
    position[1] = position[1] + high + below(sum, position[0]);
    position[0] = sum;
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

static int flush_row(int verbose, int *position)
{
    int same = !verbose && seen && used == 16 && !memcmp(row, prior, 16);
    if (same) {
        if (!repeated && emit("*\r\n", 3)) return 1;
    } else {
        if (show(row, used, position)) return 1;
        if (used == 16) memcpy(prior, row, 16);
    }
    seen = 1;
    repeated = same;
    advance(position, used, 0);
    used = 0;
    return 0;
}

/* A partial row stays live across input files. */
static int dump(int fd, int verbose, int *position, int *remaining)
{
    char input[512];
    int count, limit, next, take;
    while ((limit = limited(remaining, sizeof(input)))) {
        count = read(fd, input, limit);
        if (count < 0) return -1;
        if (!count) break;
        if (remaining[1] >= 0) consume(remaining, count, 0);
        next = 0;
        while (next < count) {
            take = count - next;
            if (take > 16 - used) take = 16 - used;
            memcpy(row + used, input + next, take);
            used += take;
            if (used == 16 && flush_row(verbose, position)) return 1;
            next += take;
        }
    }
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

static int skipbytes(int fd, int *skip, int *position)
{
    char discard[512];
    int size[2];
    int count, limit;
    if (!skip[0] && !skip[1]) return 0;
    memset(size, 0, 4);
    if (fd && !lseek32(fd, size, SEEK_END)) {
        if (below(skip[1], size[1]) ||
            (size[1] == skip[1] && below(skip[0], size[0]))) memcpy(size, skip, 4);
        if (lseek32(fd, size, SEEK_SET)) return -1;
        advance(position, size[0], size[1]);
        consume(skip, size[0], size[1]);
        return 0;
    }
    while ((limit = limited(skip, sizeof(discard)))) {
        count = read(fd, discard, limit);
        if (count < 0) return -1;
        if (!count) break;
        advance(position, count, 0);
        consume(skip, count, 0);
    }
    return 0;
}

static int usage(void)
{
    char *message = "usage: hd [-Cv] [-n COUNT] [-s OFFSET] [FILE ...]\r\n";
    write(2, message, strlen(message));
    return 2;
}

static int output_error(void)
{
    write(2, "hd: cannot write output\r\n", 25);
    return 1;
}

int main(int argc, char **argv)
{
    int option, verbose = 0, fd, named, result, status = 0;
    int position[2] = {0, 0};
    int skip[2] = {0, 0};
    int count[2] = {0, -1};       /* A negative high word means no limit. */
    char *path;
    while ((option = getopt(argc, argv, "Cn:s:v")) != -1) {
        if (option == 'n') {
            if (getoffset(optarg, count)) return usage();
        } else if (option == 's') {
            if (getoffset(optarg, skip)) return usage();
        } else if (option == 'v') verbose = 1;
        else if (option != 'C') return usage();
    }
    if (!limited(count, 16)) return 0;
    do {
        path = optind < argc ? argv[optind] : "-";
        named = strcmp(path, "-");
        fd = named ? open(path, O_RDONLY) : 0;
        result = -1;
        if (fd >= 0) {
            result = skipbytes(fd, skip, position);
            if (!result && !skip[0] && !skip[1]) result = dump(fd, verbose, position, count);
            if (named) close(fd);
        }
        if (result > 0) return output_error();
        if (result < 0) {
            write(2, "hd: cannot read ", 16);
            write(2, path, strlen(path));
            write(2, "\r\n", 2);
            status = 1;
        }
        optind++;
    } while (optind < argc && limited(count, 16));
    if (used && flush_row(verbose, position)) return output_error();
    if ((position[0] || position[1]) && show(row, 0, position)) return output_error();
    return status;
}
