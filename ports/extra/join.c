#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define LINE_BYTES 240
#define JOIN_LEFT 1
#define JOIN_RIGHT 2
#define JOIN_UNPAIRED 4
#define JOIN_REVERSED 8
#define CHUNK_BYTES 128
#define BUFFER_NEXT 0
#define BUFFER_END 1
#define BUFFER_DATA 2
#define RIGHT_BUFFER (CHUNK_BYTES + BUFFER_DATA)

static int delimiter, left_key = 1, right_key = 1;
static int flags;
static int right_fd;
static int group_pos[2];
static unsigned char input_buffer[2 * RIGHT_BUFFER];

static void usage(void)
{
    fputs("usage: join [-a FILE | -v FILE] [-1 FIELD] [-2 FIELD] [-t CHAR] FILE1 FILE2\n", stderr);
    exit(2);
}

static void failed(void)
{
    fputs("join: I/O error or input line too long\n", stderr);
    exit(1);
}

static int field_number(char *text)
{
    int value = 0;

    while (*text >= '0' && *text <= '9') {
        value = value * 10 + *text++ - '0';
        if (value > LINE_BYTES) return 0;
    }
    return *text ? 0 : value;
}

/* Return one plus the raw length, zero at EOF, or -1 on error. */
static int next_line(int fd, char *line)
{
    unsigned char *buffer = input_buffer;
    int count = 0, got = 1, byte;

    if (fd == right_fd) buffer = input_buffer + RIGHT_BUFFER;
    for (;;) {
        if (buffer[BUFFER_NEXT] == buffer[BUFFER_END]) {
            got = read(fd, buffer + BUFFER_DATA, CHUNK_BYTES);
            if (got <= 0) break;
            buffer[BUFFER_NEXT] = 0;
            buffer[BUFFER_END] = got;
        }
        byte = buffer[BUFFER_DATA + buffer[BUFFER_NEXT]];
        buffer[BUFFER_NEXT]++;
        if (byte == '\n') break;
        if (!byte || count == LINE_BYTES - 1) return -1;
        line[count++] = byte;
    }
    if (got < 0) return -1;
    if (!got && !count) return 0;
    got = count + (got > 0) + 1;
    if (count && line[count - 1] == '\r') count--;
    line[count] = 0;
    return got;
}

static int remember_group(int line_bytes)
{
    int replay = line_bytes + input_buffer[RIGHT_BUFFER + BUFFER_END] -
        input_buffer[RIGHT_BUFFER + BUFFER_NEXT];
    int low;

    group_pos[0] = 0;
    group_pos[1] = 0;
    if (lseek32(right_fd, group_pos, SEEK_CUR)) return 1;
    /* Include the current line and the read-ahead in the rewind. */
    low = group_pos[0];
    if (low >= 0 && low < replay) group_pos[1]--;
    group_pos[0] = low - replay;
    return 0;
}

/* Return the next cursor, -1 after the last field, or -2 for no field. */
static int field(char *line, int cursor, int *span)
{
    int start = cursor;
    int byte, separator = delimiter;

    if (!delimiter) {
        separator = ' ';
        while (line[start] == ' ' || line[start] == '\t') start++;
        if (!line[start]) return -2;
    }
    cursor = start;
    while ((byte = line[cursor])) {
        if (byte == separator) break;
        if (!delimiter && byte == '\t') break;
        cursor++;
    }
    span[0] = start;
    span[1] = cursor - start;
    return byte ? cursor + 1 : -1;
}

static void key_field(char *line, int wanted, int *span)
{
    int cursor = 0;

    while (cursor >= 0) {
        cursor = field(line, cursor, span);
        if (cursor == -2) break;
        if (!--wanted) return;
    }
    span[0] = 0;
    span[1] = 0;
}

static int compare_key(char *left, int left_size, char *right, int right_size)
{
    int difference = memcmp(left, right, left_size < right_size ? left_size : right_size);
    return difference ? difference : left_size - right_size;
}

static int emit(char *text, int size)
{
    return fwrite(text, 1, size, stdout) != size;
}

static int emit_fields(char *line, int skip)
{
    int cursor = 0;
    int span[2];

    if (!line) return 0;
    while (cursor >= 0) {
        cursor = field(line, cursor, span);
        if (cursor == -2) break;
        if (!--skip) continue;
        if (putchar(delimiter ? delimiter : ' ') < 0 ||
            emit(line + span[0], span[1])) return 1;
    }
    return 0;
}

static int print_row(char *key, int length, char *left, char *right)
{
    char *swap;
    int first = left_key, second = right_key;

    if (emit(key, length)) return 1;
    if (flags & JOIN_REVERSED) {
        swap = left;
        left = right;
        right = swap;
        first = right_key;
        second = left_key;
    }
    if (emit_fields(left, first) || emit_fields(right, second)) return 1;
    return putchar('\n') < 0;
}

int main(int argc, char **argv)
{
    char left[LINE_BYTES];
    char right[LINE_BYTES];
    char key[LINE_BYTES];
    char *name, *left_field, *right_field;
    int spans[4];
    int *a = spans;
    int *b = &spans[2];
    int l, r, compare, saved, number, opt, input = 0;

    while ((opt = getopt(argc, argv, "1:2:a:t:v:")) != -1) {
        if (opt == '?') usage();
        if (opt == 't') {
            if (!optarg[0] || optarg[1]) usage();
            delimiter = optarg[0];
            continue;
        }
        number = field_number(optarg);
        if (!number) usage();
        if (opt == '1') left_key = number;
        else if (opt == '2') right_key = number;
        else {
            if (number > 2) usage();
            flags |= number;
            if (opt == 'v') flags |= JOIN_UNPAIRED;
        }
    }
    if (argc - optind != 2) usage();
    name = argv[optind + 1];
    if (!strcmp(name, "-")) {
        if (!strcmp(argv[optind], "-")) usage();
        flags |= JOIN_REVERSED;
        name = argv[optind];
        saved = left_key;
        left_key = right_key;
        right_key = saved;
        saved = flags & (JOIN_LEFT | JOIN_RIGHT);
        flags &= ~(JOIN_LEFT | JOIN_RIGHT);
        flags |= ((saved & JOIN_LEFT) << 1) | (saved >> 1);
    } else if (strcmp(argv[optind], "-")) {
        input = open(argv[optind], O_RDONLY);
    }
    right_fd = open(name, O_RDONLY);
    if (input < 0 || right_fd < 0) failed();
    l = next_line(input, left);
    r = next_line(right_fd, right);
    for (;;) {
        if (l < 0 || r < 0) failed();
        if (!l && !r) return 0;
        if (l) {
            key_field(left, left_key, a);
            left_field = left + a[0];
        }
        if (r) {
            key_field(right, right_key, b);
            right_field = right + b[0];
        }
        if (!l) compare = 1;
        else if (!r) compare = -1;
        else compare = compare_key(left_field, a[1], right_field, b[1]);
        if (compare < 0) {
            if ((flags & JOIN_LEFT) && print_row(left_field, a[1], left, 0)) failed();
            l = next_line(input, left);
            continue;
        }
        if (compare > 0) {
            if ((flags & JOIN_RIGHT) && print_row(right_field, b[1], 0, right)) failed();
            r = next_line(right_fd, right);
            continue;
        }
        saved = a[1];
        memcpy(key, left_field, saved);
        if (remember_group(r - 1)) failed();
        for (;;) {
            if (!(flags & JOIN_UNPAIRED) && print_row(key, saved, left, right)) failed();
            r = next_line(right_fd, right);
            if (r < 0) failed();
            if (r) {
                key_field(right, right_key, b);
                if (!compare_key(key, saved, right + b[0], b[1])) continue;
            }
            l = next_line(input, left);
            if (l <= 0) break;
            key_field(left, left_key, a);
            if (compare_key(key, saved, left + a[0], a[1])) break;
            if (lseek32(right_fd, group_pos, SEEK_SET)) failed();
            input_buffer[RIGHT_BUFFER + BUFFER_END] = input_buffer[RIGHT_BUFFER + BUFFER_NEXT];
            r = next_line(right_fd, right);
            if (r <= 0) failed();
        }
    }
}
