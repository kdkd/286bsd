#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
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

static int join_template(char *path, char *base, char *name, char *suffix)
{
    int length = strlen(base), size;
    char *separator = "/";

    if (length && base[length - 1] == '/') separator = "";
    size = snprintf(path, 64, "%s%s%s%s", base, separator, name, suffix);
    return size < 0 || size >= 64;
}

int main(int argc, char **argv)
{
    char generated[64];
    char *prefix = 0, *base = 0, *temporary, *format;
    int directory = 0, ch, status, stamp[4], info[3];

    while ((ch = getopt(argc, argv, "dp:qt:")) != -1) {
        if (ch == 'd') directory = 1;
        else if (ch == 'p') base = optarg;
        else if (ch == 'q') quiet = 1;
        else if (ch == 't') prefix = optarg;
        else return fail("usage: mktemp [-dq] [-p DIR] [-t PREFIX] [TEMPLATE ...]", 2);
    }

    random_state = getpid();
    if (gettimeofday(stamp, 0) == 0)
        random_state = (random_state ^ stamp[0] ^ stamp[1]) & 32767;
    if (base && !*base) base = 0;
    if (prefix || optind == argc) {
        temporary = base;
        if (!temporary) temporary = getenv("TMPDIR");
        if (!temporary && !stat("/usr/tmp", info) && (info[0] & S_IFMT) == S_IFDIR)
            temporary = "/usr/tmp";
        if (!temporary || !*temporary) temporary = "/tmp";
        if (!prefix) prefix = "tmp";
        if (!*prefix || strchr(prefix, '/'))
            return fail("mktemp: invalid prefix", 1);
        if (join_template(generated, temporary, prefix, ".XXXXXX"))
            return fail("mktemp: template too long", 1);
        status = create_temp(generated, directory);
        if (status) return status;
    }

    while (optind < argc) {
        format = argv[optind];
        if (base && *format != '/') {
            if (join_template(generated, base, format, ""))
                return fail("mktemp: template too long", 1);
            format = generated;
        }
        status = create_temp(format, directory);
        if (status) return status;
        optind++;
    }
    return 0;
}
