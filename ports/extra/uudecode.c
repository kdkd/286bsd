#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#define TARGET_BYTES 64
#define LINE_BYTES 96
#define UU_BASE64 512
#define CLASSIC_PREFIX 6
#define BASE64_PREFIX 13

static int next_byte;
static int input_size;

static int fail(char *message, int status)
{
    write(2, message, strlen(message));
    write(2, "\r\n", 2);
    return status;
}

static int read_line(int fd, char *input, char *line)
{
    int used = 0, ch;
    for (;;) {
        if (next_byte == input_size) {
            input_size = read(fd, input, 128);
            next_byte = 0;
            if (input_size <= 0) {
                line[used] = 0;
                return input_size == 0 && used ? used : -1;
            }
        }
        ch = input[next_byte++];
        if (ch == '\n') {
            if (used && line[used - 1] == '\r') used--;
            line[used] = 0;
            return used;
        }
        if (used == LINE_BYTES - 1 || !ch) return -1;
        line[used++] = ch;
    }
}

static int read_header(int fd, char *input, char *line)
{
    int length, i, digit, prefix = 0, mode = 0;
    while ((length = read_line(fd, input, line)) >= 0) {
        if (length >= CLASSIC_PREFIX && !strncmp(line, "begin ", CLASSIC_PREFIX)) {
            prefix = CLASSIC_PREFIX;
            break;
        }
        if (length >= BASE64_PREFIX && !strncmp(line, "begin-base64 ", BASE64_PREFIX)) {
            prefix = BASE64_PREFIX;
            break;
        }
    }
    if (length < prefix + 5 || line[prefix + 3] != ' ') return -1;
    for (i = prefix; i < prefix + 3; i++) {
        digit = line[i] - '0';
        if (digit < 0 || digit > 7) return -1;
        mode = (mode << 3) | digit;
    }
    if (prefix == BASE64_PREFIX) mode |= UU_BASE64;
    return mode;
}

static int six_bits(int ch)
{
    if (ch < 32 || ch > 96) return -1;
    return (ch - 32) & 63;
}

static int decode_row(char *line, int length, char *output)
{
    int count, i, j = 0, a, b, c, d;
    if (length < 1) return -1;
    count = six_bits(line[0]);
    if (count < 0 || count > 45 || length != 1 + ((count + 2) / 3) * 4) return -1;
    for (i = 1; i < length; i += 4) {
        a = six_bits(line[i]);
        b = six_bits(line[i + 1]);
        c = six_bits(line[i + 2]);
        d = six_bits(line[i + 3]);
        if ((a | b | c | d) < 0) return -1;
        output[j++] = (a << 2) | (b >> 4);
        output[j++] = (b << 4) | (c >> 2);
        output[j++] = (c << 6) | d;
    }
    return count;
}

static int base64_digit(int ch)
{
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
    if (ch >= '0' && ch <= '9') return ch - '0' + 52;
    if (ch == '+') return 62;
    if (ch == '/') return 63;
    return -1;
}

static int base64_row(char *line, int length, char *output, int *padded)
{
    int i, bytes = 0, a, b, c, d;
    if (*padded || length < 4 || (length & 3)) return -1;
    for (i = 0; i < length; i += 4) {
        a = base64_digit(line[i]);
        b = base64_digit(line[i + 1]);
        if (a < 0 || b < 0) return -1;
        output[bytes++] = (a << 2) | (b >> 4);
        if (line[i + 2] == '=') {
            if (i + 4 != length || line[i + 3] != '=' || (b & 15)) return -1;
            *padded = 1;
            return bytes;
        }
        c = base64_digit(line[i + 2]);
        if (c < 0) return -1;
        output[bytes++] = (b << 4) | (c >> 2);
        if (line[i + 3] == '=') {
            if (i + 4 != length || (c & 3)) return -1;
            *padded = 1;
            return bytes;
        }
        d = base64_digit(line[i + 3]);
        if (d < 0) return -1;
        output[bytes++] = (c << 6) | d;
    }
    return bytes;
}

static int decode_data(int fd, int out, char *input, char *line, int mode)
{
    char output[(LINE_BYTES - 1) / 4 * 3];
    int length, count, written, chunk, padded[1] = {0};
    for (;;) {
        length = read_line(fd, input, line);
        if (mode & UU_BASE64) {
            if (length == 4 && !strcmp(line, "====")) return 0;
            count = base64_row(line, length, output, padded);
        } else {
            count = decode_row(line, length, output);
            if (!count) return read_line(fd, input, line) != 3 || strcmp(line, "end");
        }
        if (count < 0) return 1;
        written = 0;
        while (written < count) {
            chunk = write(out, &output[written], count - written);
            if (chunk <= 0) return 1;
            written += chunk;
        }
    }
}

static int decode_file(int fd, char *name, int to_stdout)
{
    char input[128];
    char line[LINE_BYTES];
    char target[TARGET_BYTES];
    char *leaf;
    int mode, out = 1, length, result, name_offset;

    mode = read_header(fd, input, line);
    if (mode < 0) return fail("uudecode: missing or invalid header", 1);
    if (!to_stdout) {
        if (!name) {
            name_offset = (mode & UU_BASE64) ? BASE64_PREFIX + 4 : CLASSIC_PREFIX + 4;
            leaf = strrchr(&line[name_offset], '/');
            if (leaf) leaf++;
            else leaf = &line[name_offset];
            length = strlen(leaf);
            if (!length || length >= TARGET_BYTES) return fail("uudecode: invalid file name", 1);
            memcpy(target, leaf, length + 1);
            name = target;
        }
        out = open(name, O_WRONLY | O_CREAT | O_EXCL, mode & 0x1b6);
        if (out < 0) return fail("uudecode: cannot create output", 1);
    }
    result = decode_data(fd, out, input, line, mode);
    if (!to_stdout) {
        if (close(out)) result = 1;
        if (result) unlink(name);
    }
    if (result) return fail("uudecode: invalid encoding or output error", 1);
    return 0;
}

static int usage(void)
{
    return fail("usage: uudecode [-p | -o FILE] [INPUT]", 2);
}

int main(int argc, char **argv)
{
    char *output = 0;
    int ch, fd = 0, to_stdout = 0, status;
    while ((ch = getopt(argc, argv, "po:")) != -1) {
        if (ch == 'p') to_stdout = 1;
        else if (ch == 'o') output = optarg;
        else return usage();
    }
    if ((to_stdout && output) || argc - optind > 1) return usage();
    if (output && !strcmp(output, "-")) to_stdout = 1;
    if (optind < argc && strcmp(argv[optind], "-")) {
        fd = open(argv[optind], O_RDONLY);
        if (fd < 0) return fail("uudecode: cannot open input", 1);
    }
    status = decode_file(fd, output, to_stdout);
    if (fd) close(fd);
    return status;
}
