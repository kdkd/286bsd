#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define ARG_BYTES 160
#define ARG_COUNT 8

static int count_limit = ARG_COUNT;
static int zero;

static int fail(char *message, int status)
{
    write(2, message, strlen(message));
    write(2, "\r\n", 2);
    return status;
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

static int space(int ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

/* Return the size including NUL, zero at EOF, or a negative error. */
static int next_argument(char *text)
{
    int ch = getchar(), quote = 0, used = 0;

    if (!zero) while (space(ch)) ch = getchar();
    if (ch < 0) return 0;
    while (ch >= 0) {
        if (zero) {
            if (!ch) break;
        } else {
            if (!ch) return -1;
            if (quote) {
                if (ch == '\r' || ch == '\n') return -1;
                if (ch == quote) {
                    quote = 0;
                    ch = getchar();
                    continue;
                }
            } else {
                if (space(ch)) break;
                if (ch == 39 || ch == 34) {
                    quote = ch;
                    ch = getchar();
                    continue;
                }
                if (ch == 92) {
                    ch = getchar();
                    if (ch <= 0) return -1;
                }
            }
        }
        if (used == ARG_BYTES - 1) return -2;
        text[used++] = ch;
        ch = getchar();
    }
    if (quote) return -1;
    text[used] = 0;
    return used + 1;
}

static int path_entry(char *path, char *name, char *search, int left)
{
    int len = strlen(name), at = left, width;

    path[0] = 0;
    while (search[at] && search[at] != ':') at++;
    width = at - left;
    if (width + len < 63) {
        if (width) {
            memcpy(path, &search[left], width);
            path[width++] = '/';
        }
        memcpy(&path[width], name, len + 1);
    }
    return search[at] ? at + 1 : -1;
}

int main(int argc, char **argv)
{
    char text[320];
    char path[64];
    char *args[9];
    int result[1];
    char *word, *search;
    int opt, i, fixed = 1, bytes, builtin, n, used, count, pid, status = 0;

    while ((opt = getopt(argc, argv, "0n:")) != -1) {
        if (opt == '0') zero = 1;
        else if (opt == 'n') count_limit = number(optarg, ARG_COUNT);
        else count_limit = 0;
        if (!count_limit)
            return fail("usage: xargs [-0] [-n COUNT] [COMMAND [ARG ...]]", 2);
    }
    word = "echo";
    if (optind < argc) word = argv[optind++];
    args[0] = word;
    bytes = strlen(word) + 1;
    builtin = !strcmp(word, "echo");
    while (optind < argc) {
        word = argv[optind++];
        args[fixed++] = word;
        bytes += strlen(word) + 1;
    }
    if (fixed >= ARG_COUNT || bytes >= ARG_BYTES)
        return fail("xargs: fixed arguments use the available space", 1);
    n = next_argument(&text[ARG_BYTES]);
    while (n > 0) {
        used = 0;
        count = fixed;
        while (n > 0 && bytes + used + n <= ARG_BYTES && count < ARG_COUNT && count - fixed < count_limit) {
            memcpy(&text[used], &text[ARG_BYTES], n);
            args[count++] = &text[used];
            used += n;
            n = next_argument(&text[ARG_BYTES]);
        }
        if (count == fixed)
            return fail("xargs: arguments exceed the batch limit", 1);
        if (n < 0) break;
        if (builtin) {
            i = 1;
            while (i < count) {
                if (i > 1) putchar(' ');
                word = args[i++];
                write(1, word, strlen(word));
            }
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
                word = args[0];
                if (strchr(word, '/')) execv(word, args);
                else {
                    search = getenv("PATH");
                    if (!search) search = "/spool/bin";
                    for (i = 0; i >= 0;) {
                        i = path_entry(path, word, search, i);
                        if (path[0]) execv(path, args);
                    }
                }
                return 127;
            }
            if (waitpid(pid, result, 0) < 0 || (result[0] & 255) || result[0] == 0xff00)
                return fail("xargs: command interrupted", 1);
            if (result[0] == 0x7f00) return fail("xargs: cannot execute command", 127);
            if (result[0]) status = 1;
        }
    }
    if (n < 0) return fail("xargs: invalid input or argument too long", 1);
    return status;
}
