#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

static int random_state;
static int choices;
static int selected;
static int selected_size;

/* Keep one random matching entry, regardless of the size of the file. */
static int consider(int start, int end, int mode)
{
    int size = end - start, sample;

    if (!size || (mode == 's' && size > 160) ||
        (mode == 'l' && size <= 160)) return 0;
    choices++;
    for (;;) {
        random_state = (random_state * 25173 + 13849) & 32767;
        sample = random_state ^ (random_state >> 7);
        if (sample < 32767 - 32767 % choices) break;
    }
    if (sample % choices == 0) {
        selected = start;
        selected_size = size;
    }
    return 0;
}

static int scan(int fd, int mode)
{
    char buf[128];
    int start = 0, line = 0, pos = 0, state = 0, got, i, ch;

    while ((got = read(fd, buf, sizeof(buf))) > 0) {
        if (got > 32767 - pos) return 1;
        for (i = 0; i < got; i++) {
            ch = buf[i];
            pos++;
            if (ch == '\n') {
                if (state == 1 || state == 2) {
                    consider(start, line, mode);
                    start = pos;
                }
                line = pos;
                state = 0;
            } else if (!state && ch == '%') state = 1;
            else if (state == 1 && ch == '\r') state = 2;
            else state = 3;
        }
    }
    if (got < 0) return 1;
    if (state == 1 || state == 2) pos = line;
    return consider(start, pos, mode);
}

static int print_pick(int fd)
{
    char buf[128];
    int left = selected_size, count, sent, wrote, last = '\n';

    if (lseek(fd, selected, SEEK_SET) < 0) return 1;
    while (left) {
        count = sizeof(buf);
        if (count > left) count = left;
        count = read(fd, buf, count);
        if (count < 1) return 1;
        for (sent = 0; sent < count; sent += wrote) {
            wrote = write(1, &buf[sent], count - sent);
            if (wrote < 1) return 1;
        }
        last = buf[count - 1];
        left -= count;
    }
    if (last != '\n') putchar('\n');
    return 0;
}

static int report(char *message, int status)
{
    write(2, message, strlen(message));
    write(2, "\r\n", 2);
    return status;
}

int main(int argc, char **argv)
{
    char *path = "/usr/share/games/fortune/286bsd";
    int mode = 0, ch, fd, stamp[4];

    while ((ch = getopt(argc, argv, "sl")) != -1) {
        if (ch == '?' || (mode && mode != ch))
            return report("usage: fortune [-s | -l] [FILE]", 2);
        mode = ch;
    }
    if (argc - optind > 1) return report("usage: fortune [-s | -l] [FILE]", 2);
    if (optind < argc) path = argv[optind];
    fd = open(path, O_RDONLY);
    if (fd < 0) return report("fortune: cannot open file", 1);
    random_state = getpid();
    if (gettimeofday(stamp, 0) == 0)
        random_state = (random_state ^ stamp[0] ^ stamp[1]) & 32767;
    if (scan(fd, mode)) return report("fortune: read error or file too large", 1);
    if (!choices) return report("fortune: no matching entries", 1);
    if (print_pick(fd)) return report("fortune: input or output error", 1);
    return close(fd);
}
