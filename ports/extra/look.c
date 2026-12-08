#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#define BLOCK 512
#define LINE 224

static int input, index, count, dictionary, fold;

static int next_byte(unsigned char *buffer)
{
    if (index == count) {
        count = read(input, buffer, BLOCK);
        index = 0;
        if (count <= 0) return count < 0 ? -2 : -1;
    }
    return buffer[index++];
}

static int next_line(unsigned char *buffer, char *line)
{
    int ch, length = 0;

    while ((ch = next_byte(buffer)) >= 0 && ch != '\n') {
        if (length == LINE - 1 || !ch) return -1;
        line[length++] = ch;
    }
    if (ch == -2) return -1;
    if (ch < 0 && !length) return 0;
    if (length && line[length - 1] == '\r') length--;
    line[length] = 0;
    return 1;
}

static int canonical(int ch)
{
    if (ch >= 'A' && ch <= 'Z') return fold ? ch + 32 : ch;
    if (dictionary && (ch < 'a' || ch > 'z') && (ch < '0' || ch > '9')) return 0;
    return ch;
}

static int compare(char *line, char *prefix)
{
    int ch;

    while (*prefix) {
        do {
            ch = *line++ & 255;
            if (!ch) return -1;
            ch = canonical(ch);
        } while (!ch);
        if (ch != (*prefix & 255)) return ch - (*prefix & 255);
        prefix++;
    }
    return 0;
}

/* Skip the line that began in an earlier block. Starting one byte early
 * keeps the first line when a block begins at a line boundary. */
static int seek_block(int block, unsigned char *buffer)
{
    int position[2], ch;

    position[0] = 0;
    position[1] = 0;
    if (block) {
        position[0] = (block << 9) - 1;
        position[1] = (block - 1) >> 7;
    }
    if (lseek32(input, position, SEEK_SET)) return -1;
    index = 0;
    count = 0;
    if (!block) return 0;
    do {
        ch = next_byte(buffer);
    } while (ch >= 0 && ch != '\n');
    return ch == -2 ? -1 : 0;
}

static int seek_prefix(char *prefix, unsigned char *buffer, char *line)
{
    int end[2], low = 0, high = 0, mid, result;

    end[0] = 0;
    end[1] = 0;
    if (lseek32(input, end, SEEK_END)) return -1;
    if (end[1] >= 0 && end[1] < 256) high = (end[1] << 7) | ((end[0] >> 9) & 127);
    while (high - low > 1) {
        mid = low + (high - low) / 2;
        if (seek_block(mid, buffer)) return -1;
        result = next_line(buffer, line);
        if (result < 0) return -1;
        if (result && compare(line, prefix) < 0) low = mid;
        else high = mid;
    }
    return seek_block(low, buffer);
}

static void normalize(char *prefix, int end)
{
    char *out = prefix;
    int ch, byte;

    while ((byte = *prefix++ & 255)) {
        ch = canonical(byte);
        if (ch) *out++ = ch;
        if (byte == end) break;
    }
    *out = 0;
}

int main(int argc, char **argv)
{
    unsigned char buffer[BLOCK];
    char line[LINE], *prefix, *path = "/usr/share/dict/words", *arg;
    int flag, end = 0, result, status = 1;

    opterr = 0;
    while ((flag = getopt(argc, argv, "dft:")) != -1) {
        if (flag == 'd') dictionary = 1;
        else if (flag == 'f') fold = 1;
        else if (flag == 't') {
            arg = optarg;
            if (!arg[0] || arg[1]) break;
            end = arg[0];
        } else break;
    }
    if (flag != -1 || optind >= argc || optind + 2 < argc) {
        fputs("usage: look [-df] [-t char] prefix [file]\n", stderr);
        return 2;
    }
    prefix = argv[optind];
    if (optind + 1 < argc) path = argv[optind + 1];
    else { dictionary = 1; fold = 1; }
    normalize(prefix, end);
    input = open(path, O_RDONLY);
    if (input >= 0) {
        result = seek_prefix(prefix, buffer, line);
        if (!result) {
            while ((result = next_line(buffer, line)) > 0) {
                flag = compare(line, prefix);
                if (flag > 0) break;
                if (!flag) {
                    puts(line);
                    status = 0;
                }
            }
        }
        close(input);
        if (result >= 0) return status;
    }
    fputs("look: cannot read file or invalid dictionary line\n", stderr);
    return 2;
}
