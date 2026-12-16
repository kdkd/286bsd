#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct input {
    const char *name;
    int fd;
    size_t next, length;
    unsigned char buffer[256];
};

static int
fill(struct input *input, size_t length)
{
    ssize_t count = read(input->fd, input->buffer, length);

    if (count < 0) return 2;
    input->next = 0;
    input->length = count;
    return count == 0;
}

static int
skip_bytes(struct input *input, unsigned long count)
{
    while (count) {
        size_t size = count < sizeof(input->buffer) ? (size_t)count : sizeof(input->buffer);
        int status = fill(input, size);

        if (status) return status;
        count -= input->length;
        input->next = input->length;
    }
    return 0;
}

static int
compare(struct input *inputs, int mode)
{
    unsigned long byte = 1, line = 1;
    int different = 0;

    for (;;) {
        int index, first, second;

        for (index = 0; index < 2; ++index) {
            struct input *input = &inputs[index];
            if (input->next == input->length) {
                if (fill(input, sizeof(input->buffer)) == 2) {
                    if (mode != 's') perror(input->name);
                    return 2;
                }
            }
        }
        if (!inputs[0].length || !inputs[1].length) {
            if (!inputs[0].length && !inputs[1].length) return different;
            if (mode != 's')
                fprintf(stderr, "cmp: EOF on %s\n",
                    inputs[0].length ? inputs[1].name : inputs[0].name);
            return 1;
        }
        first = inputs[0].buffer[inputs[0].next++];
        second = inputs[1].buffer[inputs[1].next++];
        if (first != second) {
            different = 1;
            if (mode == 'l') {
                if (printf("%lu %03o %03o\n", byte, (unsigned)first, (unsigned)second) < 0)
                    return 2;
            } else {
                if (mode != 's')
                    printf("%s %s differ: byte %lu, line %lu\n",
                        inputs[0].name, inputs[1].name, byte, line);
                return 1;
            }
        }
        ++byte;
        if (first == '\n') ++line;
    }
}

int
main(int argc, char **argv)
{
    struct input inputs[2];
    unsigned long skip[2] = { 0, 0 };
    int index, option, mode = 0, status = 2;

    while ((option = getopt(argc, argv, "ls")) != -1) {
        if (option == '?' || (mode && mode != option)) goto usage;
        mode = option;
    }
    argc -= optind;
    argv += optind;
    if (argc < 2 || argc > 4 || (!strcmp(argv[0], "-") && !strcmp(argv[1], "-")))
        goto usage;
    for (index = 0; index < 2; ++index) {
        inputs[index].name = argv[index];
        inputs[index].fd = -1;
        inputs[index].next = inputs[index].length = 0;
    }
    for (index = 0; index < argc - 2; ++index) {
        const char *start = argv[index + 2];
        char *end;

        if (*start < '0' || *start > '9') goto usage;
        errno = 0;
        skip[index] = strtoul(start, &end, 0);
        if (*end || errno) goto usage;
    }
    for (index = 0; index < 2; ++index) {
        struct input *input = &inputs[index];

        input->fd = !strcmp(input->name, "-") ? STDIN_FILENO : open(input->name, O_RDONLY);
        if (input->fd < 0) {
            if (mode != 's') perror(input->name);
            goto done;
        }
    }
    for (index = 0; index < 2; ++index) {
        status = skip_bytes(&inputs[index], skip[index]);
        if (status) {
            if (mode != 's') {
                if (status == 2) perror(inputs[index].name);
                else fprintf(stderr, "cmp: EOF on %s\n", inputs[index].name);
            }
            goto done;
        }
    }
    status = compare(inputs, mode);
done:
    for (index = 0; index < 2; ++index) {
        if (inputs[index].fd > STDIN_FILENO) close(inputs[index].fd);
    }
    if (fflush(stdout) == EOF) status = 2;
    return status;

usage:
    fputs("usage: cmp [-l | -s] file1 file2 [skip1 [skip2]]\n", stderr);
    return 2;
}
