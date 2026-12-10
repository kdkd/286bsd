#include <fcntl.h>
#include <string.h>
#include <unistd.h>

static int byte_mode;
static int suffix_length = 2;
static int numeric_suffix;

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
    if (bytes && (text[index] == 'k' || text[index] == 'K') &&
        !text[index + 1] && value <= 31)
        return value * 1024;
    return 0;
}

static int advance_suffix(char *name, int prefix, int rollover)
{
    int first = 'a', last = 'z', index = prefix + suffix_length;

    if (numeric_suffix) {
        first = '0';
        last = '9';
    }
    while (index > prefix) {
        index--;
        if (name[index] < last) {
            name[index] = name[index] + 1;
            return 0;
        }
        name[index] = first;
    }
    if (!rollover || name[0] == 'z') return 1;
    name[0] = name[0] + 1;
    return 0;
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

static int split_input(int input, char *name, int prefix, int limit, int rollover)
{
    char buffer[512];
    int output = -1, started = 0, used = 0, count, offset, end;

    while ((count = read(input, buffer, sizeof(buffer))) > 0) {
        offset = 0;
        while (offset < count) {
            if (output < 0) {
                if (started && advance_suffix(name, prefix, rollover))
                    return report("split: exhausted output suffixes", 1);
                output = open(name, O_WRONLY | O_CREAT | O_EXCL, 0666);
                if (output < 0) return report("split: cannot create output file", 1);
                started = 1;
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
    return report("usage: split [-a LENGTH] [-d] [-b BYTES[k] | -l LINES] [FILE [PREFIX]]", 2);
}

int main(int argc, char **argv)
{
    char name[64];
    char *output_prefix = "x";
    int option, mode = 0, limit = 1000, input = 0, prefix, status, rollover = 1;

    while ((option = getopt(argc, argv, "a:b:dl:")) != -1) {
        if (option == 'a') {
            suffix_length = parse_count(optarg, 0);
            if (!suffix_length || suffix_length > 63) return usage();
            continue;
        }
        if (option == 'd') {
            numeric_suffix = 1;
            continue;
        }
        if (option != 'b' && option != 'l') return usage();
        if (mode && option != mode) return usage();
        mode = option;
        limit = parse_count(optarg, mode == 'b');
        if (!limit) return usage();
    }
    if (argc - optind > 2) return usage();
    if (argc - optind == 2) {
        output_prefix = argv[optind + 1];
        rollover = 0;
    }
    prefix = strlen(output_prefix);
    if (prefix > 63 - suffix_length) return usage();
    memcpy(name, output_prefix, prefix);
    if (numeric_suffix) rollover = 0;
    memset(name + prefix, numeric_suffix ? '0' : 'a', suffix_length);
    name[prefix + suffix_length] = 0;
    if (optind < argc && strcmp(argv[optind], "-")) {
        input = open(argv[optind], O_RDONLY);
        if (input < 0) return report("split: cannot open input file", 1);
    }
    byte_mode = mode == 'b';
    status = split_input(input, name, prefix, limit, rollover);
    if (input) close(input);
    return status;
}
