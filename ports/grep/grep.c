#include <ctype.h>
#include <errno.h>
#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct pattern {
    struct pattern *next;
    char *text;
    regex_t expression;
};

struct input {
    char block[512];
    size_t next, bytes, capacity;
    char *partial;
};

#define MAX_LINE 32767U

static struct pattern *patterns;
static int whole_line, whole_word, invert, number, count_only;
static int quiet, list_files, silent, show_name = -1;
static unsigned long limit = (unsigned long)-1;

static void input_error(const char *name)
{
    if (!silent) fprintf(stderr, "grep: %s: %s\n", name, strerror(errno));
}

static void regex_error(int code, const regex_t *expression)
{
    char message[96];

    regerror(code, expression, message, sizeof message);
    fprintf(stderr, "grep: %s\n", message);
    exit(2);
}

static void add_pattern(const char *text, size_t length)
{
    struct pattern *entry = malloc(sizeof *entry);

    if (!entry || !(entry->text = strndup(text, length))) {
        fputs("grep: out of memory\n", stderr);
        exit(2);
    }
    entry->next = patterns;
    patterns = entry;
}

static void add_patterns(const char *text)
{
    const char *end;

    while ((end = strchr(text, '\n')) != NULL) {
        add_pattern(text, (size_t)(end - text));
        text = end + 1;
    }
    add_pattern(text, strlen(text));
}

static size_t trim_ending(const char *line, size_t length)
{
    if (length && line[length - 1] == '\n') {
        --length;
        if (length && line[length - 1] == '\r') --length;
    }
    return length;
}

static void read_patterns(const char *name)
{
    FILE *file = !strcmp(name, "-") ? stdin : fopen(name, "r");
    char *line = NULL;
    size_t capacity = 0;
    ssize_t length;

    if (!file) {
        fprintf(stderr, "grep: %s: %s\n", name, strerror(errno));
        exit(2);
    }
    while ((length = getline(&line, &capacity, file)) >= 0)
        add_pattern(line, trim_ending(line, (size_t)length));
    if (ferror(file)) {
        fprintf(stderr, "grep: %s: %s\n", name, strerror(errno));
        exit(2);
    }
    if (file != stdin) fclose(file);
    free(line);
}

static int word_byte(char ch)
{
    return isalnum((unsigned char)ch) || ch == '_';
}

static int matches(const char *line, size_t length)
{
    const struct pattern *entry;

    for (entry = patterns; entry; entry = entry->next) {
        regoff_t start = 0;
        while (start <= (regoff_t)length) {
            regmatch_t match;
            int status = 0;

            match.rm_so = start;
            match.rm_eo = start;
            if (*entry->text) {
                match.rm_eo = (regoff_t)length;
                status = regexec(&entry->expression, line, 1, &match,
                    REG_STARTEND | (start ? REG_NOTBOL : 0));
            }
            if (status == REG_NOMATCH) break;
            if (status) regex_error(status, &entry->expression);
            if (whole_line) {
                if (!match.rm_so && match.rm_eo == (regoff_t)length) return 1;
                break;
            }
            if (!whole_word ||
                ((!match.rm_so || !word_byte(line[match.rm_so - 1])) &&
                (match.rm_eo == (regoff_t)length || !word_byte(line[match.rm_eo]))))
                return 1;
            start = match.rm_so + 1;
        }
    }
    return 0;
}

/* Scan intact lines in the read block and assemble lines that cross it. */
static int read_line(int fd, struct input *input, const char **line, size_t *length)
{
    size_t used = 0;

    for (;;) {
        const char *start, *end;
        size_t available, take;

        if (input->next == input->bytes) {
            ssize_t bytes = read(fd, input->block, sizeof input->block);

            if (bytes < 0) return -1;
            if (!bytes) break;
            input->next = 0;
            input->bytes = (size_t)bytes;
        }
        start = input->block + input->next;
        available = input->bytes - input->next;
        end = memchr(start, '\n', available);
        take = end ? (size_t)(end - start) + 1 : available;
        input->next += take;
        if (end && !used) {
            *line = start;
            *length = take;
            return 1;
        }
        if (take > MAX_LINE - used) {
            errno = EOVERFLOW;
            return -1;
        }
        if (used + take > input->capacity) {
            size_t capacity = input->capacity + input->capacity / 2;
            char *data;

            if (capacity < used + take) capacity = used + take;
            if (capacity > MAX_LINE) capacity = MAX_LINE;
            data = realloc(input->partial, capacity);
            if (!data && capacity > used + take) {
                capacity = used + take;
                data = realloc(input->partial, capacity);
            }
            if (!data) {
                errno = ENOMEM;
                return -1;
            }
            input->partial = data;
            input->capacity = capacity;
        }
        memcpy(input->partial + used, start, take);
        used += take;
        if (end) break;
    }
    *line = input->partial;
    *length = used;
    return used != 0;
}

/* Return the usual grep status for one stream. */
static int scan(FILE *file, const char *name)
{
    struct input input = {0};
    const char *line;
    size_t length;
    int fd = fileno(file), status = 0;
    unsigned long lines = 0, selected = 0;

    while (selected < limit && (status = read_line(fd, &input, &line, &length)) > 0) {
        size_t bytes = trim_ending(line, length);

        ++lines;
        if (matches(line, bytes) == invert) continue;
        ++selected;
        if (quiet || list_files) break;
        if (count_only) continue;
        if (show_name) printf("%s:", name);
        if (number) printf("%lu:", lines);
        fwrite(line, 1, bytes, stdout);
        putchar('\n');
    }
    free(input.partial);
    if (status < 0) {
        input_error(name);
        return 2;
    }
    if (file == stdin && selected == limit && input.next < input.bytes)
        (void)lseek(fd, (off_t)input.next - (off_t)input.bytes, SEEK_CUR);
    if (!quiet) {
        if (list_files) {
            if ((selected != 0) == (list_files > 0)) puts(name);
        } else if (count_only) {
            if (show_name) printf("%s:", name);
            printf("%lu\n", selected);
        }
    }
    return selected ? 0 : 1;
}

int main(int argc, char **argv)
{
    int ch, explicit_patterns = 0, flags = REG_BASIC, ignore_case = 0;
    int result = 1;
    struct pattern *entry;

    while ((ch = getopt(argc, argv, "EFGHLce:f:hilm:nqsvwx")) != -1) {
        switch (ch) {
        case 'E': flags = REG_EXTENDED; break;
        case 'F': flags = REG_NOSPEC; break;
        case 'G': flags = REG_BASIC; break;
        case 'H': show_name = 1; break;
        case 'L': list_files = -1; break;
        case 'c': count_only = 1; break;
        case 'e': add_patterns(optarg); explicit_patterns = 1; break;
        case 'f': read_patterns(optarg); explicit_patterns = 1; break;
        case 'h': show_name = 0; break;
        case 'i': ignore_case = REG_ICASE; break;
        case 'l': list_files = 1; break;
        case 'm': {
            char *end;

            errno = 0;
            limit = strtoul(optarg, &end, 10);
            if (!isdigit((unsigned char)*optarg) || *end || errno) goto usage;
            break;
        }
        case 'n': number = 1; break;
        case 'q': quiet = 1; break;
        case 's': silent = 1; break;
        case 'v': invert = 1; break;
        case 'w': whole_word = 1; break;
        case 'x': whole_line = 1; break;
        default: goto usage;
        }
    }
    if (!explicit_patterns) {
        if (optind == argc) goto usage;
        add_patterns(argv[optind++]);
    }
    for (entry = patterns; entry; entry = entry->next) {
        if (*entry->text) {
            int status = regcomp(&entry->expression, entry->text, flags | ignore_case);
            if (status) regex_error(status, &entry->expression);
        }
    }
    if (show_name < 0) show_name = argc - optind > 1;
    do {
        const char *name = optind < argc ? argv[optind] : "-";
        FILE *file = !strcmp(name, "-") ? stdin : fopen(name, "r");
        int status = 2;

        if (file) {
            status = scan(file, file == stdin ? "(standard input)" : name);
            if (file != stdin) fclose(file);
        } else {
            input_error(name);
        }
        if (status == 0 && quiet) return 0;
        if (status == 2 || result == 1) result = status;
    } while (++optind < argc);
    return ferror(stdout) ? 2 : result;

usage:
    fputs("usage: grep [-EFGHLchilnqsvwx] [-m count] pattern [file ...]\n"
        "       grep [options] -e pattern [-e pattern ...] [file ...]\n"
        "       grep [options] -f pattern_file [file ...]\n", stderr);
    return 2;
}
