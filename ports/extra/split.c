#include <fcntl.h>
#include <string.h>
#include <unistd.h>

static int byte_mode;

static int report(char *message, int status)
{
    write(2, message, strlen(message));
    write(2, "\r\n", 2);
    return status;
}

static int parse_count(char *text, int bytes)
{
    int index = 0, value = 0, digit;

    while (text[index] >= '0' && text[index] <= '9') {
        digit = text[index++] - '0';
        if (value > 3276 || (value == 3276 && digit > 7)) return 0;
        value = value * 10 + digit;
    }
    if (!text[index]) return value;
    if (bytes && text[index] == 'k' && !text[index + 1] && value <= 31)
        return value * 1024;
    return 0;
}

static int create_piece(char *name, int prefix, int part, int rollover)
{
    if (rollover) {
        if (part >= 2028) return -1;
        name[0] = 'x' + part / 676;
        part = part % 676;
    } else if (part >= 676) return -1;
    name[prefix] = 'a' + part / 26;
    name[prefix + 1] = 'a' + part % 26;
    name[prefix + 2] = 0;
    return open(name, O_WRONLY | O_CREAT | O_EXCL, 0666);
}

static int write_piece(int fd, char *buffer, int offset, int end)
{
    int count;

    while (offset < end) {
        count = write(fd, &buffer[offset], end - offset);
        if (count <= 0) return -1;
        offset += count;
    }
    return 0;
}

static int failed_piece(int fd, char *name)
{
    if (fd >= 0) {
        close(fd);
        unlink(name);
    }
    return report("split: input or output error", 1);
}

static int split_input(int input, char *name, int prefix, int limit)
{
    char buffer[512];
    int output = -1, part = 0, used = 0, count, offset, end;
    int rollover = prefix < 0;

    if (rollover) prefix = 1;
    while ((count = read(input, buffer, sizeof(buffer))) > 0) {
        offset = 0;
        while (offset < count) {
            if (output < 0) {
                output = create_piece(name, prefix, part++, rollover);
                if (output < 0) return report("split: cannot create output file", 1);
            }
            if (byte_mode) {
                end = limit - used;
                if (end > count - offset) end = count - offset;
                used += end;
                end += offset;
            } else {
                end = offset;
                while (end < count && used < limit) {
                    if (buffer[end] == '\n') used++;
                    end++;
                }
            }
            if (write_piece(output, buffer, offset, end)) return failed_piece(output, name);
            offset = end;
            if (used == limit) {
                if (close(output) < 0) return failed_piece(-1, name);
                output = -1;
                used = 0;
            }
        }
    }
    if (count < 0) return failed_piece(output, name);
    if (output >= 0 && close(output) < 0) return failed_piece(-1, name);
    return 0;
}

static int usage(void)
{
    return report("usage: split [-b BYTES[k] | -l LINES] [FILE [PREFIX]]", 2);
}

int main(int argc, char **argv)
{
    char name[64];
    int option, mode = 0, limit = 1000, input = 0, prefix = -1, status;

    while ((option = getopt(argc, argv, "b:l:")) != -1) {
        if (option != 'b' && option != 'l') return usage();
        if (mode && option != mode) return usage();
        mode = option;
        limit = parse_count(optarg, mode == 'b');
        if (!limit) return usage();
    }
    if (argc - optind > 2) return usage();
    if (argc - optind == 2) {
        prefix = strlen(argv[optind + 1]);
        if (prefix > 61) return usage();
        memcpy(name, argv[optind + 1], prefix);
    }
    if (optind < argc && strcmp(argv[optind], "-")) {
        input = open(argv[optind], O_RDONLY);
        if (input < 0) return report("split: cannot open input file", 1);
    }
    byte_mode = mode == 'b';
    status = split_input(input, name, prefix, limit);
    if (input) close(input);
    return status;
}
