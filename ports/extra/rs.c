#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOCAL_BYTES 512
#define LOCAL_FIELDS 128
#define MAX_BYTES 8192
#define MAX_DIMENSION 2048

enum { LINE = 1, TRANSPOSE = 2, PURE = 4, SHAPE = 8, AUTO = 16,
       EXACT_INPUT = 32, EXACT_OUTPUT = 64 };
enum { BYTES_USED, FIELD_COUNT, ROW_COUNT, FIRST_COLS, WIDEST };

static int mode;
static int input_sep = 32, output_sep = 32;
static int width = 80, gutter = 2;
static int capacity = LOCAL_BYTES, fields = LOCAL_FIELDS;
static int input[5];

static int add_field(int *entries, int first, int last)
{
    if (input[FIELD_COUNT] == fields) return 1;
    entries[input[FIELD_COUNT]++] = first;
    if (last - first > input[WIDEST]) input[WIDEST] = last - first;
    return 0;
}

static int finish_row(char *text, int *entries, int start)
{
    int first, end = input[BYTES_USED], old_count = input[FIELD_COUNT];

    if (end > start && text[end - 1] == '\r') end--;
    if (end == capacity) return 1;
    text[end] = 0;
    input[BYTES_USED] = end + 1;
    if (!input[ROW_COUNT] && (mode & AUTO) && end - start < width) mode |= LINE;

    if (mode & LINE) {
        if (add_field(entries, start, end)) return 1;
    } else {
        while (start < end) {
            if (!(mode & EXACT_INPUT) && text[start] == input_sep) {
                start++;
                continue;
            }
            first = start;
            while (start < end && text[start] != input_sep) start++;
            text[start] = 0;
            if (add_field(entries, first, start)) return 1;
            start++;
        }
    }
    if (!input[ROW_COUNT]) input[FIRST_COLS] = input[FIELD_COUNT] - old_count;
    input[ROW_COUNT]++;
    return 0;
}

static int collect(char *text, int *entries)
{
    int byte, start = 0;

    while ((byte = getchar()) != EOF) {
        if (!byte || input[BYTES_USED] == capacity) return 1;
        if (byte == '\n') {
            if (finish_row(text, entries, start)) return 1;
            start = input[BYTES_USED];
        } else text[input[BYTES_USED]++] = byte;
    }
    if (ferror(stdin)) return 1;
    if (input[BYTES_USED] > start) return finish_row(text, entries, start);
    return 0;
}

static int reshape(char *text, int *entries, int rows, int cols)
{
    char *entry;
    int row, col, start = 0, advance, step, index, padding, stride;
    int count = input[FIELD_COUNT], widest = input[WIDEST];

    if (!count) return 0;
    if (mode & PURE) {
        rows = input[FIRST_COLS];
        cols = input[ROW_COUNT];
    }
    if (!rows && !cols) {
        stride = widest + gutter;
        if (!stride) stride = 1;
        cols = width / stride;
        if (!cols) cols = 1;
        if (cols > count) cols = count;
    }
    if (!rows) rows = (count + cols - 1) / cols;
    if (!cols) cols = (count + rows - 1) / rows;
    advance = mode & TRANSPOSE ? 1 : cols;
    step = mode & TRANSPOSE ? rows : 1;

    for (row = 0; row < rows; row++) {
        index = start;
        for (col = 0; col < cols && index < count; col++) {
            entry = text + entries[index];
            if (fputs(entry, stdout) < 0) return 1;
            index += step;
            if (mode & EXACT_OUTPUT) padding = 1;
            else if (index < count && col + 1 < cols)
                padding = widest + gutter - strlen(entry);
            else padding = 0;
            while (padding-- > 0)
                if (putchar(output_sep) == EOF) return 1;
        }
        if (putchar('\n') == EOF) return 1;
        if (start < count) start += advance;
    }
    return 0;
}

static int amount(char *arg)
{
    int value = 0, digit;
    while (*arg) {
        digit = *arg++ - '0';
        if (digit < 0 || digit > 9 || value > 204) return -1;
        value = value * 10 + digit;
    }
    return value > MAX_DIMENSION ? -1 : value;
}

static int options(char *arg)
{
    int flag, n;
    while (*arg) {
        flag = *arg++;
        if (flag == 'e') mode |= LINE;
        else if (flag == 'h') mode |= SHAPE;
        else if (flag == 't') mode |= TRANSPOSE;
        else if (flag == 'T') mode |= TRANSPOSE | PURE;
        else if (flag == 'g' || flag == 'w') {
            n = amount(arg);
            if (n < 0) return 1;
            if (flag == 'g') gutter = n;
            else if (n) width = n;
            else return 1;
            return 0;
        } else if (strchr("csCS", flag)) {
            if (*arg && arg[1]) return 1;
            n = *arg ? *arg : '\t';
            if (flag >= 'a') {
                input_sep = n;
                mode = (mode & ~EXACT_INPUT) | (flag == 'c' ? EXACT_INPUT : 0);
            } else {
                output_sep = n;
                mode = (mode & ~EXACT_OUTPUT) | (flag == 'C' ? EXACT_OUTPUT : 0);
            }
            return 0;
        } else return 1;
    }
    return 0;
}

static int usage(void)
{
    fputs("usage: rs [-ehtT] [-cX|-sX] [-CX|-SX] [-gN] [-wN] [rows [cols]]\n", stderr);
    return 1;
}

int main(int argc, char **argv)
{
    char local[LOCAL_BYTES];
    int local_fields[LOCAL_FIELDS];
    char *text = local, *buffer;
    int *entries = local_fields;
    int arg = 1, rows = 0, cols = 0;

    if (argc == 1) mode = AUTO | TRANSPOSE;
    while (arg < argc && argv[arg][0] == '-') {
        if (options(argv[arg++] + 1)) return usage();
    }
    if (argc - arg > 2) return usage();
    if (arg < argc) rows = amount(argv[arg++]);
    if (arg < argc) cols = amount(argv[arg]);
    if (rows < 0 || cols < 0) return usage();

    buffer = malloc(MAX_BYTES + MAX_BYTES / 4 * sizeof(int));
    if (buffer) {
        capacity = MAX_BYTES;
        fields = MAX_BYTES / 4;
        text = buffer;
        entries = (int *)(buffer + MAX_BYTES);
    }
    if (collect(text, entries)) {
        fputs("rs: cannot read input, input too large or contains NUL\n", stderr);
        return 1;
    }
    if (mode & SHAPE) {
        printf("%d %d\n", input[ROW_COUNT], input[FIRST_COLS]);
        return 0;
    }
    return reshape(text, entries, rows, cols);
}
