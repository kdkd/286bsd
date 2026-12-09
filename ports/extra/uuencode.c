#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static int fail(char *message, int status)
{
    fputs(message, stderr);
    return status;
}

static int write_row(char *row, int length)
{
    int written = 0, count;
    while (written < length) {
        count = write(1, row + written, length - written);
        if (count <= 0) return 1;
        written += count;
    }
    return 0;
}

static int fill(int fd, char *input, int limit)
{
    int used = 0, count;
    while (used < limit) {
        count = read(fd, input + used, limit - used);
        if (count < 0) return -1;
        if (!count) break;
        used += count;
    }
    return used;
}

static int digit(int value, int mime)
{
    if (mime) return alphabet[value];
    return value ? value + 32 : 96;
}

static int encode_row(char *input, int length, int mime)
{
    char row[77];
    int i, out = 0, a, b, c;
    if (!mime) row[out++] = digit(length, 0);
    for (i = 0; i < length; i += 3) {
        a = input[i];
        b = i + 1 < length ? input[i + 1] : 0;
        c = i + 2 < length ? input[i + 2] : 0;
        row[out++] = digit(a >> 2, mime);
        row[out++] = digit(((a & 3) << 4) | (b >> 4), mime);
        if (mime && i + 1 >= length) row[out++] = '=';
        else row[out++] = digit(((b & 15) << 2) | (c >> 6), mime);
        if (mime && i + 2 >= length) row[out++] = '=';
        else row[out++] = digit(c & 63, mime);
    }
    row[out++] = '\n';
    return write_row(row, out);
}

static int encode(int fd, char *name, int mime)
{
    char input[57];
    int limit = mime ? 57 : 45, length;
    char *header = mime ? "begin-base64 644 " : "begin 644 ";
    char *footer = mime ? "====\n" : "`\nend\n";
    if (write_row(header, strlen(header)) || write_row(name, strlen(name)) ||
        write_row("\n", 1)) return 1;
    while ((length = fill(fd, input, limit)) > 0) {
        if (encode_row(input, length, mime)) return 1;
        if (length < limit) break;
    }
    if (length < 0) return 1;
    return write_row(footer, strlen(footer));
}

int main(int argc, char **argv)
{
    int ch, fd = 0, mime = 0, status;
    char *name;
    while ((ch = getopt(argc, argv, "m")) != -1) {
        if (ch != 'm') return fail("usage: uuencode [-m] [FILE] NAME\n", 2);
        mime = 1;
    }
    if (argc - optind < 1 || argc - optind > 2)
        return fail("usage: uuencode [-m] [FILE] NAME\n", 2);
    name = argv[argc - 1];
    if (!*name || strchr(name, '\n') || strchr(name, '\r'))
        return fail("uuencode: invalid destination name\n", 2);
    if (argc - optind == 2 && strcmp(argv[optind], "-")) {
        fd = open(argv[optind], O_RDONLY);
        if (fd < 0) return fail("uuencode: cannot open input\n", 1);
    }
    status = encode(fd, name, mime);
    if (fd && close(fd)) status = 1;
    if (status) return fail("uuencode: input or output error\n", 1);
    return 0;
}
