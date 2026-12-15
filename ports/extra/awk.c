#include <ctype.h>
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
#define PROGRAM_BYTES 192

#define RECORD 0
#define BEGIN 1
#define END 2
#define RULE_PATTERN 0
#define RULE_ITEMS 1
enum { RULE_WORDS = 10 };

static int separator = 32;
static int record_limit = RECORD_SMALL - 1;
static int nr_low;
static int nr_high;
static int rules[3 * RULE_WORDS];

static int error(char *message, int status)
{
    fprintf(stderr, "%s\r\n", message);
    return status;
}

static int space(int ch)
{
    return ch == ' ' || ch == '\t';
}

static char *skip(char *text)
{
    while (isspace((unsigned char)*text)) text++;
    return text;
}

static int emit(char *text, int size)
{
    return (int)fwrite(text, 1, size, stdout) != size;
}

static int fields(char *record, int selected)
{
    int count = 0, ch;
    char *begin;
    if (!selected) return emit(record, strlen(record));
    if (!*record) return 0;
    for (;;) {
        if (separator == ' ') {
            while (space(*record)) record++;
            if (!*record) break;
        }
        begin = record;
        while ((ch = *record)) {
            if (separator == ' ' ? space(ch) : ch == separator) break;
            record++;
        }
        count++;
        if (count == selected) return emit(begin, record - begin);
        if (!ch) break;
        record++;
    }
    if (selected == FIELD_COUNT) return count;
    return 0;
}

static char *scan_string(char *text)
{
    char *output = text;
    int ch;

    while ((ch = *text++) != '"') {
        if (!ch) return 0;
        if (ch == '\\') {
            ch = *text++;
            if (ch != '\\' && ch != '"') return 0;
        }
        *output++ = ch;
    }
    *output = 0;
    return text;
}

static char *parse_print(char *text, char *program, int *rule)
{
    int count = 0, value, ch;
    int *item = rule + RULE_ITEMS;

    text = skip(text + 1);
    /* NR and NF need whitespace after the print keyword. */
    if (strncmp(text, "print", 5) || text[5] == 'N') return 0;
    text = skip(&text[5]);
    if (*text == '}') {
        *item = 1;
        return text + 1;
    }
    for (;;) {
        if (count == RULE_WORDS - RULE_ITEMS - 1) return 0;
        if (*text == '"') {
            text++;
            value = STRING - (text - program);
            text = scan_string(text);
            if (!text) return 0;
        } else if (*text == '$') {
            text++;
            ch = *text - '0';
            if (ch < 0 || ch > 9) return 0;
            value = 0;
            while (ch >= 0 && ch <= 9) {
                if (value > 409) return 0;
                value = value * 10 + ch;
                text++;
                ch = *text - '0';
            }
            if (value > RECORD_MAX + 1) return 0;
            value++;
        } else if (text[0] == 'N' && (text[1] == 'R' || text[1] == 'F')) {
            value = text[1] == 'R' ? RECORD_NUMBER : FIELD_COUNT;
            text = &text[2];
        } else return 0;
        *item++ = value;
        count++;
        text = skip(text);
        if (*text == '}') break;
        if (*text++ != ',') return 0;
        text = skip(text);
    }
    return text + 1;
}

static int parse_rules(char *program)
{
    char *text = program, *pattern, *end;
    int *rule, phase, seen = 0, offset;

    for (;;) {
        text = skip(text);
        if (*text == ';') { text++; continue; }
        if (!*text) {
            if (seen) return seen;
            break;
        }
        phase = RECORD;
        offset = 0;
        if (!strncmp(text, "BEGIN", 5)) {
            phase = BEGIN;
            text = skip(text + 5);
        } else if (!strncmp(text, "END", 3)) {
            phase = END;
            text = skip(text + 3);
        } else if (*text == '/') {
            pattern = text + 1;
            end = strchr(pattern, '/');
            if (!end) break;
            *end = 0;
            offset = pattern - program;
            while (*pattern) {
                if (strchr(".^$[]()|*+?{}\\", *pattern++)) {
                    error("awk: use a literal pattern", 2);
                    return 0;
                }
            }
            text = skip(end + 1);
        }
        rule = &rules[phase * RULE_WORDS];
        if (rule[RULE_ITEMS]) break;
        rule[RULE_PATTERN] = offset;
        if (*text == '{') {
            text = parse_print(text, program, rule);
            if (!text) break;
        } else if (offset && (!*text || *text == ';')) {
            rule[RULE_ITEMS] = 1;
        } else break;
        seen |= 1 << phase;
    }
    error("awk: expected { print ... }", 2);
    return 0;
}

static int run_rule(char *line, char *program, int phase)
{
    int value;
    int *rule = &rules[phase * RULE_WORDS];
    char *digits;

    if (phase == RECORD) {
        nr_low++;
        if (nr_low == 10000) { nr_low = 0; nr_high++; }
    }
    value = *rule++;
    if (!*rule || (value && !strstr(line, program + value))) return 0;
    while ((value = *rule++)) {
        if (value <= STRING) {
            digits = &program[STRING - value];
            if (emit(digits, strlen(digits))) return 1;
        } else if (value == FIELD_COUNT) {
            if (printf("%d", fields(line, value)) < 0) return 1;
        } else if (value == RECORD_NUMBER) {
            if (printf("%.0u%0*u", nr_high, nr_high ? 4 : 0, nr_low) < 0) return 1;
        } else if (fields(line, value - 1)) return 1;
        if (*rule && emit(" ", 1)) return 1;
    }
    return emit("\r\n", 2);
}

static int process(int fd, char *line, char *program)
{
    char block[128];
    char *input;
    int used = 0, size, ch;

    while ((size = read(fd, block, sizeof(block))) > 0) {
        input = block;
        do {
            ch = *input++;
            if (ch == '\n') {
                if (used && line[used - 1] == '\r') used--;
                line[used] = 0;
                if (run_rule(line, program, RECORD)) return 1;
                used = 0;
            } else {
                if (!ch || used == record_limit) return error("awk: invalid or long record", 1);
                line[used++] = ch;
            }
        } while (--size);
    }
    if (size < 0) return 1;
    if (used) {
        line[used] = 0;
        return run_rule(line, program, RECORD);
    }
    return 0;
}

static int load_rule(char *path, char *text)
{
    FILE *file = fopen(path, "r");
    int n, failed;

    if (!file) return 1;
    n = fread(text, 1, PROGRAM_BYTES, file);
    failed = ferror(file);
    failed |= fclose(file);
    if (n == PROGRAM_BYTES) return 1;
    text[n] = 0;
    return failed | (strlen(text) != n);
}

int main(int argc, char **argv)
{
    char small[RECORD_SMALL], script[PROGRAM_BYTES];
    int fd, result, form, arg = 1;
    char *program, *end, *line, *file;

    if (argc > 1 && !strncmp(argv[1], "-F", 2)) {
        end = argv[arg++] + 2;
        if (!*end && arg < argc) end = argv[arg++];
        if (!*end || end[1]) return 2;
        separator = *end;
    }
    if (arg >= argc) return 2;
    program = argv[arg++];
    if (!strcmp(program, "-f")) {
        if (arg == argc) return 2;
        if (load_rule(argv[arg++], script)) return error("awk: cannot read program", 1);
        program = script;
    }
    form = parse_rules(program);
    if (!form) return 2;
    result = run_rule("", program, BEGIN);
    if (result || form == (1 << BEGIN)) return result;
    line = malloc(RECORD_MAX + 1);
    if (line) record_limit = RECORD_MAX;
    else line = small;
    line[0] = 0;
    do {
        fd = 0;
        if (arg < argc) {
            file = argv[arg];
            if (file[0] != '-' || file[1]) {
                fd = open(file, O_RDONLY);
                if (fd < 0) return error("awk: cannot open input", 1);
            }
        }
        result = process(fd, line, program);
        if (fd) close(fd);
        if (result) return result;
        arg++;
    } while (arg < argc);
    return run_rule(line, program, END);
}
