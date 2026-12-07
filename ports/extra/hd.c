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

/* Keep the offset in hexadecimal so its full width fits the native int. */
static int advance(char *offset, int count)
{
    int i = 7, value;
    while (count && i >= 0) {
        value = offset[i];
        value = value <= '9' ? value - '0' : value - 'a' + 10;
        count += value;
        offset[i--] = digit(count);
        count = count >> 4;
    }
    return 0;
}

static int show(char *row, int used, char *offset)
{
    char line[80];
    int col, i, byte;
    memcpy(line, offset, 8);
    col = 8;
    if (used) {
        line[col++] = ' ';
        for (i = 0; i < 16; i++) {
            if (i == 8) line[col++] = ' ';
            line[col++] = ' ';
            if (i < used) {
                byte = row[i] & 255;
                line[col++] = digit(byte >> 4);
                line[col++] = digit(byte);
            } else {
                line[col++] = ' ';
                line[col++] = ' ';
            }
        }
        line[col++] = ' ';
        line[col++] = ' ';
        line[col++] = '|';
        for (i = 0; i < used; i++) {
            byte = row[i] & 255;
            line[col++] = byte >= ' ' && byte <= '~' ? byte : '.';
        }
        line[col++] = '|';
    }
    line[col++] = '\r';
    line[col++] = '\n';
    return emit(line, col);
}

static int dump(int fd, int left, int verbose)
{
    char row[16];
    char prior[16];
    char offset[8];
    int used, count, limit, same, i, seen = 0, repeated = 0;
    memset(offset, '0', 8);
    while (left) {
        limit = 16;
        if (left > 0 && left < 16) limit = left;
        used = 0;
        while (used < limit) {
            count = read(fd, &row[used], limit - used);
            if (count < 0) return 1;
            if (!count) break;
            used += count;
        }
        if (!used) break;
        same = !verbose && seen && used == 16;
        for (i = 0; same && i < 16; i++) {
            if (row[i] != prior[i]) same = 0;
        }
        if (same) {
            if (!repeated && emit("*\r\n", 3)) return 1;
        } else {
            if (show(row, used, offset)) return 1;
            if (used == 16) memcpy(prior, row, 16);
        }
        seen = 1;
        repeated = same;
        advance(offset, used);
        if (left > 0) left -= used;
    }
    if (seen) return show(row, 0, offset);
    return 0;
}

static int length(char *text)
{
    int value = 0, ch, i = 0;
    if (!text[0]) return -1;
    while (text[i]) {
        ch = text[i++] - '0';
        if (ch < 0 || ch > 9 || value > 3276 || (value == 3276 && ch > 7)) return -1;
        value = value * 10 + ch;
    }
    return value;
}

static int usage(void)
{
    write(2, "usage: hd [-v] [-n COUNT] [FILE]\r\n", 34);
    return 2;
}

int main(int argc, char **argv)
{
    int option, verbose = 0, left = -1, fd = 0, result;
    while ((option = getopt(argc, argv, "n:v")) != -1) {
        if (option == 'n') {
            left = length(optarg);
            if (left < 0) return usage();
        } else if (option == 'v') verbose = 1;
        else return usage();
    }
    if (optind + 1 < argc) return usage();
    if (optind < argc && strcmp(argv[optind], "-")) fd = open(argv[optind], O_RDONLY);
    result = 1;
    if (fd >= 0) {
        result = dump(fd, left, verbose);
        if (fd) close(fd);
    }
    if (result) write(2, "hd: input or output error\r\n", 27);
    return result;
}
