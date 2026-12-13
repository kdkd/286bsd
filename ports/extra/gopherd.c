#include <ctype.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#define NAME_BYTES 63
#define CHUNK_BYTES 128

static int port_number(char *text)
{
    int port = 0, digit;

    while (*text) {
        digit = *text++ - '0';
        if (digit < 0 || digit > 9 || port < 0 || port > 6553 ||
            (port == 6553 && digit > 5)) return 0;
        port = port * 10 + digit;
    }
    return port;
}

static int send_all(int fd, char *bytes, int count)
{
    int at = 0, sent;

    while (at < count) {
        sent = write(fd, bytes + at, count - at);
        if (sent < 1) return 1;
        at += sent;
    }
    return 0;
}

static int selector(int fd, char *name)
{
    int now[4], ready[3], start, elapsed, used = 0, count, i, byte;

    if (gettimeofday(now, 0)) return -1;
    /* Use the low 15 seconds bits so the subtraction fits a signed word. */
    start = now[0] & 32767;
    ready[0] = fd;
    ready[1] = POLLIN;
    while (used < NAME_BYTES + 2) {
        if (poll(ready, 1, 1000) != 1 || !(ready[2] & POLLIN)) return -1;
        count = read(fd, name + used, NAME_BYTES + 2 - used);
        if (count < 1 || gettimeofday(now, 0)) return -1;
        elapsed = (now[0] & 32767) - start;
        if (elapsed < 0) elapsed += 32768;
        if (elapsed >= 5) return -1;
        for (i = used; i < used + count; i++) {
            byte = name[i];
            if (byte == '\n') {
                if (!i || i != used + count - 1 || name[i - 1] != '\r') return -1;
                name[i - 1] = 0;
                return i - 1;
            }
            if (byte != '.' && byte != '-' && byte != '_' && byte != '\r' && !isalnum(byte))
                return -1;
            if (i && name[i - 1] == '\r') return -1;
        }
        used += count;
    }
    return -1;
}

static void transfer(int fd, int file, int text)
{
    char input[CHUNK_BYTES], output[CHUNK_BYTES * 2];
    int count, i, used, byte, prior = '\n';

    while ((count = read(file, input, sizeof(input))) > 0) {
        if (text) {
            used = 0;
            for (i = 0; i < count; i++) {
                byte = input[i];
                if (byte == '.' && prior == '\n') output[used++] = '.';
                if (byte == '\n' && prior != '\r') output[used++] = '\r';
                output[used++] = byte;
                prior = byte;
            }
            if (send_all(fd, output, used)) return;
        } else if (send_all(fd, input, count)) return;
    }
    if (count || !text) return;
    if (prior == '\r') {
        if (send_all(fd, "\n", 1)) return;
    } else if (prior != '\n' && send_all(fd, "\r\n", 2)) return;
    send_all(fd, ".\r\n", 3);
}

static void serve(int fd)
{
    char request[NAME_BYTES + 2], *name;
    int size, file, info[3], text;
    char *error = "3File unavailable\t\tlocalhost\t1\r\n.\r\n";

    size = selector(fd, request);
    if (size >= 0 && request[0] != '.') {
        name = size ? request : "gophermap";
        text = !size || (size >= 4 && !strcmp(name + size - 4, ".txt"));
        file = open(name, O_RDONLY);
        if (file >= 0) {
            if (!fstat(file, info) && (info[0] & S_IFMT) == S_IFREG) {
                transfer(fd, file, text);
                close(file);
                return;
            }
            close(file);
        }
    }
    send_all(fd, error, strlen(error));
}

int main(int argc, char **argv)
{
    char address[16] = {16, AF_INET};
    int port = 7070, listener, client;

    if (argc == 3) port = port_number(argv[2]);
    if (argc < 2 || argc > 3 || !port || chdir(argv[1])) {
        write(2, "usage: gopherd DIRECTORY [PORT]\n", 32);
        return 2;
    }
    address[2] = port >> 8;
    address[3] = port;
    listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener < 0 || bind(listener, address, 16) || listen(listener, 1)) {
        write(2, "gopherd: cannot listen on TCP port\n", 35);
        return 1;
    }
    while ((client = accept(listener, 0, 0)) >= 0) {
        serve(client);
        close(client);
    }
    return 1;
}
