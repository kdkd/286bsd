#include <fcntl.h>
#include <stdio.h>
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

static int delimiter, left_key = 1, right_key = 1;
static int flags;
static int right_fd;
static int right_pos[2];
static int group_pos[2];
static unsigned char input_buffer[CHUNK_BYTES + BUFFER_DATA];

static int usage(void)
{
    fputs("usage: join [-a FILE | -v FILE] [-1 FIELD] [-2 FIELD] [-t CHAR] FILE1 FILE2\n", stderr);
    return 2;
}

static int failed(void)
{
    fputs("join: I/O error or input line too long\n", stderr);
    return 1;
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

static int next_line(int fd, char *line)
{
    unsigned char single[1];
    int count = 0, got = 1, byte;

    for (;;) {
        if (fd == right_fd) {
            /* Group replay seeks to positions already saved on this file. */
            got = read(fd, single, 1);
            if (got <= 0) break;
            byte = single[0];
        } else {
            if (input_buffer[BUFFER_NEXT] == input_buffer[BUFFER_END]) {
                got = read(fd, input_buffer + BUFFER_DATA, CHUNK_BYTES);
                if (got <= 0) break;
                input_buffer[BUFFER_NEXT] = 0;
                input_buffer[BUFFER_END] = got;
            }
            byte = input_buffer[BUFFER_DATA + input_buffer[BUFFER_NEXT]];
            input_buffer[BUFFER_NEXT]++;
        }
        if (byte == '\n') break;
        if (!byte || count == LINE_BYTES - 1) return -1;
        line[count++] = byte;
    }
    if (got < 0) return -1;
    if (!got && !count) return 0;
    if (count && line[count - 1] == '\r') count--;
    line[count] = 0;
    return 1;
}

static int next_right(char *line)
{
    right_pos[0] = 0;
    right_pos[1] = 0;
    if (lseek32(right_fd, right_pos, SEEK_CUR)) return -1;
    return next_line(right_fd, line);
}

/* Return the next cursor, -1 after the last field, or -2 for no field. */
static int field(char *line, int cursor, int *span)
{
    int start = cursor;

    if (!delimiter) {
        while (line[start] == ' ' || line[start] == '\t') start++;
        if (!line[start]) return -2;
    }
    cursor = start;
    while (line[cursor]) {
        if (delimiter ? line[cursor] == delimiter :
            line[cursor] == ' ' || line[cursor] == '\t') break;
        cursor++;
    }
    span[0] = start;
    span[1] = cursor - start;
    return line[cursor] ? cursor + 1 : -1;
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
    int cursor = 0, number = 0;
    int span[2];

    if (!line) return 0;
    while (cursor >= 0) {
        cursor = field(line, cursor, span);
        if (cursor == -2) break;
        if (++number == skip) continue;
        if (putchar(delimiter ? delimiter : ' ') < 0 ||
            emit(line + span[0], span[1])) return 1;
    }
    return 0;
}

static int print_row(char *key, int length, char *left, char *right)
{
    if (emit(key, length)) return 1;
    if (flags & JOIN_REVERSED) {
        if (emit_fields(right, right_key) || emit_fields(left, left_key)) return 1;
    } else if (emit_fields(left, left_key) || emit_fields(right, right_key)) {
        return 1;
    }
    return putchar('\n') < 0;
}

int main(int argc, char **argv)
{
    char left[LINE_BYTES];
    char right[LINE_BYTES];
    char key[LINE_BYTES];
    char *name;
    int spans[4];
    int *a = spans;
    int *b = &spans[2];
    int l, r, compare, saved, number, opt, input = 0;

    while ((opt = getopt(argc, argv, "1:2:a:t:v:")) != -1) {
        if (opt == '?') return usage();
        if (opt == 't') {
            if (!optarg[0] || optarg[1]) return usage();
            delimiter = optarg[0];
            continue;
        }
        number = field_number(optarg);
        if (!number) return usage();
        if (opt == '1') left_key = number;
        else if (opt == '2') right_key = number;
        else {
            if (number > 2) return usage();
            flags |= number;
            if (opt == 'v') flags |= JOIN_UNPAIRED;
        }
    }
    if (argc - optind != 2) return usage();
    name = argv[optind + 1];
    if (!strcmp(name, "-")) {
        if (!strcmp(argv[optind], "-")) return usage();
        flags |= JOIN_REVERSED;
        name = argv[optind];
        saved = left_key;
        left_key = right_key;
        right_key = saved;
        saved = flags & (JOIN_LEFT | JOIN_RIGHT);
        if (saved == JOIN_LEFT || saved == JOIN_RIGHT)
            flags ^= JOIN_LEFT | JOIN_RIGHT;
    } else if (strcmp(argv[optind], "-")) {
        input = open(argv[optind], O_RDONLY);
    }
    right_fd = open(name, O_RDONLY);
    if (input < 0 || right_fd < 0) return failed();
    l = next_line(input, left);
    r = next_right(right);
    for (;;) {
        if (l < 0 || r < 0) return failed();
        if (!l && !r) return 0;
        if (l) key_field(left, left_key, a);
        if (r) key_field(right, right_key, b);
        if (!l) compare = 1;
        else if (!r) compare = -1;
        else compare = compare_key(left + a[0], a[1], right + b[0], b[1]);
        if (compare < 0) {
            if ((flags & JOIN_LEFT) && print_row(left + a[0], a[1], left, 0)) return failed();
            l = next_line(input, left);
            continue;
        }
        if (compare > 0) {
            if ((flags & JOIN_RIGHT) && print_row(right + b[0], b[1], 0, right)) return failed();
            r = next_right(right);
            continue;
        }
        saved = a[1];
        memcpy(key, left + a[0], saved);
        memcpy(group_pos, right_pos, 4);
        for (;;) {
            if (!(flags & JOIN_UNPAIRED) && print_row(key, saved, left, right)) return failed();
            r = next_right(right);
            if (r < 0) return failed();
            if (r) key_field(right, right_key, b);
            if (r && !compare_key(key, saved, right + b[0], b[1])) continue;
            l = next_line(input, left);
            if (l <= 0) break;
            key_field(left, left_key, a);
            if (compare_key(key, saved, left + a[0], a[1])) break;
            if (lseek32(right_fd, group_pos, SEEK_SET)) return failed();
            r = next_line(right_fd, right);
            if (r <= 0) return failed();
        }
    }
}
