#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define RECORD_NUMBER -1
#define FIELD_COUNT -2
#define STRING -3
#define RECORD_SMALL 512
#define RECORD_MAX 4095

static int separator = 32;
static int arguments;
static int record_limit = RECORD_SMALL - 1;
static int final_rule;
static char nr[11];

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
    return (int)fwrite(text, 1, size, stdout) != size;
}

static char *find_char(char *text, int ch)
{
    return strchr(text, ch);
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
        pos++;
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
    if (strncmp(text, "print", 5) || !find_char(" \t}$\"", text[5])) return -1;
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

static int print_record(char *line, int *items, char *program, char *pattern, int input)
{
    int i = 9, value;
    char *digits;

    if (input) {
        while (i >= 0 && nr[i] == '9') nr[i--] = '0';
        if (i >= 0) nr[i] = nr[i] + 1;
        if (final_rule || (pattern && *pattern && !strstr(line, pattern))) return 0;
    }
    for (i = 0; i < arguments; i++) {
        if (i && emit(" ", 1)) return 1;
        value = items[i];
        if (value <= STRING) {
            digits = &program[STRING - value];
            if (emit(digits, strlen(digits))) return 1;
        } else if (value == FIELD_COUNT) {
            if (printf("%d", fields(line, value)) < 0) return 1;
        } else if (value == RECORD_NUMBER) {
            digits = nr;
            while (digits[0] == '0' && digits[1]) digits++;
            if (emit(digits, strlen(digits))) return 1;
        } else if (fields(line, value)) return 1;
    }
    return emit("\r\n", 2) != 0;
}

static int process(int fd, int *items, char *program, char *pattern, char *line)
{
    char block[128];
    int used = 0, size, at, ch;

    while ((size = read(fd, block, sizeof(block))) > 0) {
        for (at = 0; at < size; at++) {
            ch = block[at];
            if (ch == '\n') {
                if (used && line[used - 1] == '\r') used--;
                line[used] = 0;
                if (print_record(line, items, program, pattern, 1)) return 1;
                used = 0;
            } else {
                if (!ch || used == record_limit) return error("awk: invalid or long record", 1);
                line[used++] = ch;
            }
        }
    }
    if (size < 0) return 1;
    if (used) {
        line[used] = 0;
        return print_record(line, items, program, pattern, 1);
    }
    return 0;
}

int main(int argc, char **argv)
{
    int items[8];
    char small[RECORD_SMALL];
    int fd, result, arg = 1, special = 0;
    char *program, *pattern = 0, *end, *line;

    if (argc > 1 && !strncmp(argv[1], "-F", 2)) {
        program = argv[arg++];
        end = &program[2];
        if (!*end && arg < argc) end = argv[arg++];
        if (!*end || end[1]) return 2;
        separator = *end;
    }
    if (arg >= argc) return 2;
    program = skip(argv[arg++]);
    if (!strncmp(program, "BEGIN", 5)) special = 5;
    else if (!strncmp(program, "END", 3)) special = 3;
    if (special && (space(program[special]) || program[special] == '{')) {
        final_rule = special == 3;
        program = skip(&program[special]);
    } else if (*program == '/') {
        program++;
        pattern = program;
        end = find_char(pattern, '/');
        if (!end) return 2;
        *end = 0;
        while (*program) {
            if (find_char(".^$[]()|*+?{}\\", *program++))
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
    if (special == 5) return print_record("", items, program, 0, 0);
    line = malloc(RECORD_MAX + 1);
    if (line) record_limit = RECORD_MAX;
    else line = small;
    line[0] = 0;
    do {
        fd = 0;
        if (arg < argc && strcmp(argv[arg], "-")) {
            fd = open(argv[arg], O_RDONLY);
            if (fd < 0) return error("awk: cannot open input", 1);
        }
        result = process(fd, items, program, pattern, line);
        if (fd) close(fd);
        if (result) return result;
        arg++;
    } while (arg < argc);
    if (final_rule) result = print_record(line, items, program, 0, 0);
    if (record_limit == RECORD_MAX) free(line);
    return result;
}
