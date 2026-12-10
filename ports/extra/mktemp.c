#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

static int random_state;
static int quiet;

static int fail(char *message, int status)
{
    if (!quiet) {
        write(2, message, strlen(message));
        write(2, "\r\n", 2);
    }
    return status;
}

static int create_temp(char *format, int directory)
{
    char name[64];
    char *alphabet = "0123456789abcdefghijklmnopqrstuv";
    int end = strlen(format), first = end, attempt, i, fd;

    if (end >= sizeof(name)) return fail("mktemp: template too long", 1);
    while (first && format[first - 1] == 'X') first--;
    if (end - first < 3) return fail("mktemp: template needs three trailing Xs", 1);
    memcpy(name, format, end + 1);

    for (attempt = 0; attempt < 64; attempt++) {
        for (i = first; i < end; i++) {
            random_state = (random_state * 25173 + 13849) & 32767;
            name[i] = alphabet[random_state >> 10];
        }
        if (directory) {
            if (mkdir(name, 0700)) continue;
        } else {
            fd = open(name, O_WRONLY | O_CREAT | O_EXCL, 0600);
            if (fd < 0) continue;
            close(fd);
        }
        puts(name);
        return 0;
    }
    return fail("mktemp: cannot create temporary entry", 1);
}

int main(int argc, char **argv)
{
    char generated[64];
    char *prefix = 0;
    int directory = 0, ch, size, status, stamp[4];

    while ((ch = getopt(argc, argv, "dqt:")) != -1) {
        if (ch == 'd') directory = 1;
        else if (ch == 'q') quiet = 1;
        else if (ch == 't') prefix = optarg;
        else return fail("usage: mktemp [-dq] [-t PREFIX] [TEMPLATE ...]", 2);
    }

    random_state = getpid();
    if (gettimeofday(stamp, 0) == 0)
        random_state = (random_state ^ stamp[0] ^ stamp[1]) & 32767;
    if (prefix) {
        if (!*prefix || strchr(prefix, '/'))
            return fail("mktemp: invalid prefix", 1);
        size = snprintf(generated, sizeof generated, "/tmp/%s.XXXXXX", prefix);
        if (size < 0 || size >= sizeof generated)
            return fail("mktemp: invalid prefix", 1);
        status = create_temp(generated, directory);
        if (status) return status;
    } else if (optind == argc) return create_temp("/tmp/tmp.XXXXXX", directory);

    while (optind < argc) {
        status = create_temp(argv[optind], directory);
        if (status) return status;
        optind++;
    }
    return 0;
}
