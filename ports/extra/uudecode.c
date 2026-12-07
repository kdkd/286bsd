#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#define TARGET_BYTES 64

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
        if (used == 95 || !ch) return -1;
        line[used++] = ch;
    }
}

static int read_header(int fd, char *input, char *line)
{
    int length, i, digit, mode = 0;
    while ((length = read_line(fd, input, line)) >= 0) {
        if (length >= 6 && !strncmp(line, "begin ", 6)) break;
    }
    if (length < 11 || line[9] != ' ') return -1;
    for (i = 6; i < 9; i++) {
        digit = line[i] - '0';
        if (digit < 0 || digit > 7) return -1;
        mode = (mode << 3) | digit;
    }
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

static int decode_data(int fd, int out, char *input, char *line)
{
    char output[45];
    int length, count, written, chunk;
    for (;;) {
        length = read_line(fd, input, line);
        count = decode_row(line, length, output);
        if (count < 0) return 1;
        if (!count) return read_line(fd, input, line) != 3 || strcmp(line, "end");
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
    char line[96];
    char target[TARGET_BYTES];
    char *leaf;
    int mode, out = 1, length, result;

    mode = read_header(fd, input, line);
    if (mode < 0) return fail("uudecode: missing or invalid header", 1);
    if (!to_stdout) {
        if (!name) {
            leaf = strrchr(&line[10], '/');
            if (leaf) leaf++;
            else leaf = &line[10];
            length = strlen(leaf);
            if (!length || length >= TARGET_BYTES) return fail("uudecode: invalid file name", 1);
            memcpy(target, leaf, length + 1);
            name = target;
        }
        out = open(name, O_WRONLY | O_CREAT | O_EXCL, mode & 0x1b6);
        if (out < 0) return fail("uudecode: cannot create output", 1);
    }
    result = decode_data(fd, out, input, line);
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
