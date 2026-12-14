#include <ctype.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define ARG_BYTES 160
#define ARG_COUNT 16
#define INPUT_BYTES 128

static int count_limit;
static int zero;
static int size_limit = ARG_BYTES;
static int exact, trace;
static int input_next, input_count;

static int fail(char *message, int status)
{
    write(2, message, strlen(message));
    write(2, "\r\n", 2);
    return status;
}

static int usage(void)
{
    return fail("usage: xargs [-0t] [-s SIZE] [[-x] -n COUNT | -I TOKEN] [COMMAND [ARG ...]]", 2);
}

static int number(char *text, int max)
{
    int n = 0, i = 0;
    while (text[i] >= '0' && text[i] <= '9') {
        n = n * 10 + text[i++] - '0';
        if (n > max) return 0;
    }
    if (text[i]) return 0;
    return n;
}

static int read_byte(char *input)
{
    if (input_next == input_count) {
        input_count = read(0, input, INPUT_BYTES);
        /* Keep EOF recorded after an unterminated final argument. */
        input_next = input_count == 0 ? -1 : 0;
    }
    if (input_count <= 0) return -1;
    return input[input_next++] & 255;
}

/* Return the size including NUL, zero at EOF, or a negative error. */
static int next_argument(char *text, int line, char *input)
{
    int ch = read_byte(input), quote = 0, used = 0;

    if (!zero) while (isspace(ch)) ch = read_byte(input);
    if (ch < 0) return input_count < 0 ? -1 : 0;
    while (ch >= 0) {
        if (zero) {
            if (!ch) break;
        } else {
            if (!ch) return -1;
            if (quote) {
                if (ch == '\r' || ch == '\n') return -1;
                if (ch == quote) {
                    quote = 0;
                    ch = read_byte(input);
                    continue;
                }
            } else {
                if (isspace(ch) && (!line || ch == '\r' || ch == '\n')) break;
                if (ch == 39 || ch == 34) {
                    quote = ch;
                    ch = read_byte(input);
                    continue;
                }
                if (ch == 92) {
                    ch = read_byte(input);
                    if (ch <= 0) return -1;
                }
            }
        }
        if (used == ARG_BYTES - 1) return -2;
        text[used++] = ch;
        ch = read_byte(input);
    }
    if (quote || input_count < 0) return -1;
    text[used] = 0;
    return used + 1;
}

static int replace_arg(char *dest, int room, char *pattern, char *marker, char *argument)
{
    int size = strlen(marker), length = strlen(argument), used = 0;

    while (*pattern) {
        if (!strncmp(pattern, marker, size)) {
            if (used + length >= room) return 0;
            memcpy(&dest[used], argument, length);
            used += length;
            pattern += size;
        } else {
            if (used + 1 >= room) return 0;
            dest[used++] = *pattern++;
        }
    }
    if (room <= 0) return 0;
    dest[used] = 0;
    return used + 1;
}

static void print_arg(int fd, char *word, int index)
{
    if (index) write(fd, " ", 1);
    write(fd, word, strlen(word));
}

int main(int argc, char **argv)
{
    char text[320];
    char input[INPUT_BYTES];
    char *args[ARG_COUNT + 1];
    int result[1];
    char *word, *marker = 0;
    int opt, i, first, fixed = 1, bytes, builtin, n, used, count, pid, status = 0;
    while ((opt = getopt(argc, argv, "0I:n:s:tx")) != -1) {
        if (opt == '0') zero = 1;
        else if (opt == 'I' && *optarg) marker = optarg;
        else if (opt == 'n') {
            count_limit = number(optarg, ARG_COUNT);
            if (!count_limit) return usage();
        } else if (opt == 's') {
            size_limit = number(optarg, ARG_BYTES);
            if (!size_limit) return usage();
        } else if (opt == 't') trace = 1;
        else if (opt == 'x') exact = 1;
        else return usage();
    }
    if ((marker && count_limit) || (exact && !count_limit)) return usage();
    if (!count_limit) count_limit = ARG_COUNT;
    word = "echo";
    if (optind < argc) word = argv[optind++];
    args[0] = word;
    bytes = strlen(word) + 1;
    builtin = !strcmp(word, "echo");
    first = optind - 1;
    while (optind < argc) {
        if (fixed == ARG_COUNT) return fail("xargs: fixed arguments use the available space", 1);
        word = argv[optind++];
        args[fixed++] = word;
        if (!marker) bytes += strlen(word) + 1;
    }
    if (bytes > size_limit || (!marker && (fixed == ARG_COUNT || bytes == size_limit)))
        return fail("xargs: fixed arguments use the available space", 1);
    n = next_argument(&text[ARG_BYTES], marker != 0, input);
    while (n > 0) {
        used = 0;
        count = fixed;
        if (marker) {
            for (i = 1; i < fixed; i++) {
                word = argv[first + i];
                n = replace_arg(&text[used], size_limit - bytes - used, word, marker, &text[ARG_BYTES]);
                if (!n) return fail("xargs: replaced arguments exceed the batch limit", 1);
                args[i] = &text[used];
                used += n;
            }
        } else {
            while (n > 0 && bytes + used + n <= size_limit && count < ARG_COUNT && count - fixed < count_limit) {
                memcpy(&text[used], &text[ARG_BYTES], n);
                args[count++] = &text[used];
                used += n;
                n = next_argument(&text[ARG_BYTES], 0, input);
            }
            if (count == fixed)
                return fail("xargs: arguments exceed the batch limit", 1);
            if (n < 0) break;
            if (exact && n > 0 && count - fixed < count_limit)
                return fail("xargs: batch does not fit", 1);
        }
        if (trace) {
            for (i = 0; i < count; i++) print_arg(2, args[i], i);
            write(2, "\r\n", 2);
        }
        if (builtin) {
            for (i = 1; i < count; i++) print_arg(1, args[i], i - 1);
            write(1, "\r\n", 2);
        } else {
            args[count] = 0;
            pid = fork();
            if (pid < 0) return fail("xargs: cannot fork", 1);
            if (!pid) {
                close(0);
                i = open("/dev/null", O_RDONLY);
                if (i < 0 || dup2(i, 0) < 0) return 127;
                close(i);
                execvp(args[0], args);
                return 127;
            }
            if (waitpid(pid, result, 0) < 0 || (result[0] & 255) || result[0] == 0xff00)
                return fail("xargs: command interrupted", 1);
            if (result[0] == 0x7f00) return fail("xargs: cannot execute command", 127);
            if (result[0]) status = 1;
        }
        if (marker) n = next_argument(&text[ARG_BYTES], 1, input);
    }
    if (n < 0) return fail("xargs: invalid input or argument too long", 1);
    return status;
}
