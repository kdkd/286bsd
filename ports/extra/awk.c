#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define RECORD_NUMBER -1
#define FIELD_COUNT -2
#define STRING -3
#define RECORD_MAX 4095

static int separator = 32;
static int arguments;

static int error(char *message, int status)
{
    write(2, message, strlen(message));
    write(2, "\r\n", 2);
    return status;
}

static int space(int ch)
{
    return ch == ' ' || ch == '\t';
}

static char *skip(char *text)
{
    while (space(*text)) text++;
    return text;
}

static int emit(char *text, int size)
{
    int pos = 0, sent;
    while (pos < size) {
        sent = write(1, &text[pos], size - pos);
        if (sent <= 0) return -1;
        pos += sent;
    }
    return 0;
}

static int fields(char *record, int selected)
{
    int pos = 0, begin, count = 0, ch;
    if (!selected) return emit(record, strlen(record));
    if (!record[0]) return 0;
    for (;;) {
        if (separator == ' ') {
            while (space(record[pos])) pos++;
            if (!record[pos]) break;
        }
        begin = pos;
        while ((ch = record[pos])) {
            if (separator == ' ' ? space(ch) : ch == separator) break;
            pos++;
        }
        count++;
        if (count == selected) return emit(&record[begin], pos - begin);
        if (!record[pos]) break;
        if (separator != ' ') pos++;
    }
    if (selected == FIELD_COUNT) return count;
    return 0;
}

static char *scan_string(char *text)
{
    char *output = text;

    while (*text != '"') {
        if (!*text) return 0;
        if (*text == '\\') {
            text++;
            if (*text != '\\' && *text != '"') return 0;
        }
        *output++ = *text++;
    }
    *output = 0;
    return text + 1;
}

static int parse(char *text, int *items)
{
    char *program = text;
    int count = 0, value, ch;

    if (*text++ != '{') return -1;
    text = skip(text);
    if (strncmp(text, "print", 5) || !strchr(" \t}$\"", text[5])) return -1;
    text = skip(&text[5]);
    if (*text == '}') {
        items[0] = 0;
        count = 1;
    } else for (;;) {
        if (count == 8) return -1;
        if (*text == '"') {
            text++;
            /* String offsets use the negative range below NR and NF. */
            value = STRING - (text - program);
            text = scan_string(text);
            if (!text) return -1;
        } else if (*text == '$') {
            text++;
            ch = *text - '0';
            if (ch < 0 || ch > 9) return -1;
            value = 0;
            while (ch >= 0 && ch <= 9) {
                /* Bound the value before multiplying on the 16-bit target. */
                if (value > 409) return -1;
                value = value * 10 + ch;
                text++;
                ch = *text - '0';
            }
            if (value > RECORD_MAX + 1) return -1;
        } else if (text[0] == 'N' && (text[1] == 'R' || text[1] == 'F')) {
            value = text[1] == 'R' ? RECORD_NUMBER : FIELD_COUNT;
            text = &text[2];
        } else return -1;
        items[count++] = value;
        text = skip(text);
        if (*text == '}') break;
        if (*text++ != ',') return -1;
        text = skip(text);
    }
    text++;
    text = skip(text);
    return *text ? -1 : count;
}

static int print_count(int value)
{
    char digits[4];
    int pos = 4;
    do {
        digits[--pos] = '0' + value % 10;
        value /= 10;
    } while (value);
    return emit(&digits[pos], 4 - pos);
}

static int print_record(char *line, int *items, char *program, char *pattern, char *nr)
{
    int i = 9, value;
    char *digits;

    while (i >= 0 && nr[i] == '9') nr[i--] = '0';
    if (i >= 0) nr[i] = nr[i] + 1;
    if (pattern && *pattern && !strstr(line, pattern)) return 0;
    for (i = 0; i < arguments; i++) {
        if (i && emit(" ", 1)) return 1;
        value = items[i];
        if (value <= STRING) {
            digits = &program[STRING - value];
            if (emit(digits, strlen(digits))) return 1;
        } else if (value == FIELD_COUNT) {
            if (print_count(fields(line, value))) return 1;
        } else if (value == RECORD_NUMBER) {
            digits = nr;
            while (digits[0] == '0' && digits[1]) digits++;
            if (emit(digits, strlen(digits))) return 1;
        } else if (fields(line, value)) return 1;
    }
    return emit("\r\n", 2) != 0;
}

static int process(int fd, int *items, char *program, char *pattern, char *nr)
{
    char small[512], block[128];
    char *line = small;
    int limit = sizeof(small) - 1, used = 0, size, at, ch, result = 0;

    while ((size = read(fd, block, sizeof(block))) > 0) {
        for (at = 0; at < size; at++) {
            ch = block[at];
            if (ch == '\n') {
                if (used && line[used - 1] == '\r') used--;
                line[used] = 0;
                if (print_record(line, items, program, pattern, nr)) return 1;
                used = 0;
            } else {
                if (!ch || used == RECORD_MAX) return error("awk: invalid or long record", 1);
                if (used == limit) {
                    line = malloc(RECORD_MAX + 1);
                    if (!line) return error("awk: invalid or long record", 1);
                    memcpy(line, small, used);
                    limit = RECORD_MAX;
                }
                line[used++] = ch;
            }
        }
    }
    if (size < 0) return 1;
    if (used) {
        line[used] = 0;
        result = print_record(line, items, program, pattern, nr);
    }
    if (limit == RECORD_MAX) free(line);
    return result;
}

int main(int argc, char **argv)
{
    int items[8];
    char nr[11];
    int fd, result, arg = 1;
    char *program, *pattern = 0, *end;

    if (argc > 1 && !strncmp(argv[1], "-F", 2)) {
        program = argv[arg++];
        end = &program[2];
        if (!*end && arg < argc) end = argv[arg++];
        if (!*end || end[1]) return 2;
        separator = *end;
    }
    if (arg >= argc) return 2;
    program = skip(argv[arg++]);
    if (*program == '/') {
        program++;
        pattern = program;
        end = strchr(pattern, '/');
        if (!end) return 2;
        *end = 0;
        while (*program) {
            if (strchr(".^$[]()|*+?{}\\", *program++))
                return error("awk: use a literal pattern", 2);
        }
        program = skip(&end[1]);
    }
    if (!*program && pattern) {
        arguments = 1;
        items[0] = 0;
    } else arguments = parse(program, items);
    if (arguments < 0) return error("awk: expected { print ... }", 2);
    memset(nr, '0', 10);
    nr[10] = 0;
    if (arg == argc) return process(0, items, program, pattern, nr);
    while (arg < argc) {
        fd = strcmp(argv[arg], "-") ? open(argv[arg], O_RDONLY) : 0;
        if (fd < 0) return error("awk: cannot open input", 1);
        result = process(fd, items, program, pattern, nr);
        if (fd) close(fd);
        if (result) return result;
        arg++;
    }
    return 0;
}
