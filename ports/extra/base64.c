#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define INPUT_BYTES 192

static const char alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static int base64_digit(int ch)
{
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
    if (ch >= '0' && ch <= '9') return ch - '0' + 52;
    if (ch == '+') return 62;
    if (ch == '/') return 63;
    return -1;
}

/* Decode one quartet, checking that unused padding bits are zero. */
static int base64_quartet(const char *input, char *output)
{
    int a = base64_digit(input[0]), b = base64_digit(input[1]);
    int c, d;

    if (a < 0 || b < 0) return -1;
    output[0] = (a << 2) | (b >> 4);
    if (input[2] == '=') return input[3] == '=' && !(b & 15) ? 1 : -1;
    c = base64_digit(input[2]);
    if (c < 0) return -1;
    output[1] = (b << 4) | (c >> 2);
    if (input[3] == '=') return !(c & 3) ? 2 : -1;
    d = base64_digit(input[3]);
    if (d < 0) return -1;
    output[2] = (c << 6) | d;
    return 3;
}

static int emit(const char *output, int count)
{
    int written;

    while (count) {
        written = write(STDOUT_FILENO, output, count);
        if (written <= 0) return 1;
        output += written;
        count -= written;
    }
    return 0;
}

static int read_input(int fd, unsigned char *input)
{
    int bytes = 0, count;

    while (bytes < INPUT_BYTES) {
        count = read(fd, input + bytes, INPUT_BYTES - bytes);
        if (count <= 0) return count == 0 ? bytes : -1;
        bytes += count;
    }
    return bytes;
}

static int encode(int fd, int width)
{
    unsigned char input[INPUT_BYTES];
    /* At width one, every encoded character needs its own newline. */
    char output[INPUT_BYTES / 3 * 8], group[4];
    int length, i, j, used, column = 0, a, b, c;

    while ((length = read_input(fd, input)) > 0) {
        used = 0;
        for (i = 0; i < length; i += 3) {
            a = input[i];
            b = i + 1 < length ? input[i + 1] : 0;
            c = i + 2 < length ? input[i + 2] : 0;
            group[0] = alphabet[a >> 2];
            group[1] = alphabet[((a & 3) << 4) | (b >> 4)];
            group[2] = i + 1 < length ? alphabet[((b & 15) << 2) | (c >> 6)] : '=';
            group[3] = i + 2 < length ? alphabet[c & 63] : '=';
            for (j = 0; j < 4; j++) {
                output[used++] = group[j];
                if (width && ++column == width) {
                    output[used++] = '\n';
                    column = 0;
                }
            }
        }
        if (emit(output, used)) return 1;
    }
    if (length < 0) return 1;
    return column ? emit("\n", 1) : 0;
}

static int decode(int fd)
{
    char input[INPUT_BYTES], output[INPUT_BYTES], group[4];
    int length, i, used, count, ch, pending = 0, padded = 0;

    while ((length = read(fd, input, sizeof(input))) > 0) {
        used = 0;
        for (i = 0; i < length; i++) {
            ch = input[i];
            if (ch == '\n' || ch == '\r' || ch == ' ' || ch == '\t') continue;
            if (padded) return 2;
            group[pending++] = ch;
            if (pending < 4) continue;
            count = base64_quartet(group, output + used);
            if (count < 0) return 2;
            used += count;
            pending = 0;
            padded = count < 3;
        }
        if (emit(output, used)) return 1;
    }
    if (length < 0) return 1;
    return pending ? 2 : 0;
}

static int parse_width(const char *number)
{
    int width = 0, digit;

    if (!*number) return -1;
    while (*number) {
        digit = *number++ - '0';
        if (digit < 0 || digit > 9 || width > (32767 - digit) / 10) return -1;
        width = width * 10 + digit;
    }
    return width;
}

static int usage(void)
{
    fputs("usage: base64 [-d] [-w columns] [file]\n", stderr);
    return 2;
}

int main(int argc, char **argv)
{
    int option, decoding = 0, width = 76, fd = STDIN_FILENO, result;

    opterr = 0;
    while ((option = getopt(argc, argv, "dw:")) != -1) {
        if (option == 'd') decoding = 1;
        else if (option == 'w') width = parse_width(optarg);
        else return usage();
    }
    if (width < 0 || argc - optind > 1) return usage();
    if (optind < argc && strcmp(argv[optind], "-")) {
        fd = open(argv[optind], O_RDONLY);
        if (fd < 0) {
            fputs("base64: cannot open input\n", stderr);
            return 1;
        }
    }
    result = decoding ? decode(fd) : encode(fd, width);
    if (fd != STDIN_FILENO && close(fd) && !result) result = 1;
    if (result == 1) fputs("base64: input or output error\n", stderr);
    if (result == 2) fputs("base64: invalid encoding\n", stderr);
    return result != 0;
}
