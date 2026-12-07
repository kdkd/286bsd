#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#define STREAMS 7
#define CHUNK 64
#define OUTPUT 128
#define DELIMITERS 32
#define OUT_START 448
#define DELIM_START 576

int used;
int delim_count;
int delim_index;

int flush(unsigned char *data)
{
    int at = 0, n;

    while (at < used) {
        n = write(1, &data[OUT_START + at], used - at);
        if (n < 1) return -1;
        at += n;
    }
    used = 0;
    return 0;
}

int emit(unsigned char *data, int byte)
{
    data[OUT_START + used] = byte;
    used++;
    if (used == OUTPUT) return flush(data);
    return 0;
}

int newline(unsigned char *data)
{
    if (emit(data, 13)) return -1;
    return emit(data, 10);
}

int next_byte(unsigned char *data, unsigned char *state, int fd)
{
    int base = fd * CHUNK, slot = fd * 2, n;

    /* Each descriptor has a cursor and a byte count. 254 and 255 mark errors and EOF. */
    n = state[slot + 1];
    if (n == 255) return -1;
    if (n == 254) return -2;
    if (state[slot] >= n) {
        n = read(fd, &data[base], CHUNK);
        state[slot] = 0;
        if (!n) {
            state[slot + 1] = 255;
            return -1;
        }
        if (n < 0) {
            state[slot + 1] = 254;
            return -2;
        }
        state[slot + 1] = n;
    }
    n = data[base + state[slot]];
    state[slot] = state[slot] + 1;
    return n;
}

int copy_line(unsigned char *data, unsigned char *state, int fd, int byte)
{
    int cr = 0;

    while (byte >= 0) {
        if (byte == 10) return 0;
        if (cr && emit(data, 13)) return -1;
        cr = byte == 13;
        if (!cr && emit(data, byte)) return -1;
        byte = next_byte(data, state, fd);
    }
    if (byte == -2) return -1;
    if (cr) return emit(data, 13);
    return 0;
}

int delimiters(unsigned char *data, char *list)
{
    int at = 0, byte;

    delim_count = 0;
    while (list[at]) {
        if (delim_count == DELIMITERS) return -1;
        byte = list[at];
        at++;
        if (byte == 92) {
            if (!list[at]) return -1;
            byte = list[at];
            at++;
            if (byte == '0') byte = 0;
            else if (byte == 't') byte = 9;
            else if (byte == 'n') byte = 10;
        }
        data[DELIM_START + delim_count] = byte;
        delim_count++;
    }
    if (!delim_count) {
        data[DELIM_START] = 0;
        delim_count = 1;
    }
    return 0;
}

int separator(unsigned char *data)
{
    int byte = data[DELIM_START + delim_index];

    delim_index++;
    if (delim_index == delim_count) delim_index = 0;
    if (byte == 10) return newline(data);
    if (byte) return emit(data, byte);
    return 0;
}

int parallel(unsigned char *data, unsigned char *state, unsigned char *fds, int files)
{
    int col, byte, active, skipped;

    for (;;) {
        active = 0;
        delim_index = 0;
        for (col = 0; col < files; col++) {
            byte = next_byte(data, state, fds[col]);
            if (byte == -2) return -1;
            if (!active) {
                if (byte < 0) continue;
                for (skipped = 0; skipped < col; skipped++) {
                    if (separator(data)) return -1;
                }
                active = 1;
            } else if (separator(data)) return -1;
            if (byte >= 0 && copy_line(data, state, fds[col], byte)) return -1;
        }
        if (!active) return 0;
        if (newline(data)) return -1;
    }
}

int serial_input(unsigned char *data, unsigned char *state, int fd)
{
    int byte = next_byte(data, state, fd);

    if (byte == -1) return 0;
    delim_index = 0;
    while (byte >= 0) {
        if (copy_line(data, state, fd, byte)) return -1;
        byte = next_byte(data, state, fd);
        if (byte >= 0 && separator(data)) return -1;
    }
    if (byte == -2) return -1;
    return newline(data);
}

int open_input(unsigned char *state, char *path)
{
    int fd;

    if (!strcmp(path, "-")) return 0;
    fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    if (fd >= STREAMS) {
        close(fd);
        return -1;
    }
    state[fd * 2] = 0;
    state[fd * 2 + 1] = 0;
    return fd;
}

int usage(void)
{
    write(2, "usage: paste [-s] [-d LIST] [FILE ...]\r\n", 40);
    return 2;
}

int failure(void)
{
    write(2, "paste: input or output error\r\n", 30);
    return 1;
}

int main(int argc, char **argv)
{
    /* The input blocks are followed by the output buffer and the delimiter list. */
    unsigned char data[608];
    unsigned char state[14];
    unsigned char fds[STREAMS];
    int files = 0, fd, serial = 0, option;

    state[0] = 0;
    state[1] = 0;
    data[DELIM_START] = 9;
    delim_count = 1;
    while ((option = getopt(argc, argv, "sd:")) != -1) {
        if (option == 's') serial = 1;
        else if (option != 'd' || delimiters(data, optarg)) return usage();
    }
    if (optind == argc) {
        fds[0] = 0;
        files = 1;
        if (serial && serial_input(data, state, 0)) return failure();
    }
    while (optind < argc) {
        if (!serial && files == STREAMS) return usage();
        fd = open_input(state, argv[optind]);
        optind++;
        if (fd < 0) return failure();
        if (serial) {
            if (serial_input(data, state, fd)) return failure();
            if (fd && close(fd)) return failure();
        } else {
            fds[files] = fd;
            files++;
        }
    }
    if (!serial && parallel(data, state, fds, files)) return failure();
    if (flush(data)) return failure();
    return 0;
}
