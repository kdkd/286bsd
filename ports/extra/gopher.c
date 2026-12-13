#include <netdb.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define LINE_DATA 0
#define LINE_START 1
#define LINE_DOT 2
#define LINE_CR 3
#define LINE_DOT_CR 4

static int report(char *message, int status)
{
    write(2, message, strlen(message));
    return status;
}

static int usage(void)
{
    return report("usage: gopher [-b] [-p PORT] HOST [SELECTOR]\n", 2);
}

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

static int write_all(int fd, char *bytes, int count)
{
    int at = 0, sent;

    while (at < count) {
        sent = write(fd, bytes + at, count - at);
        if (sent < 1) return 1;
        at += sent;
    }
    return 0;
}

/* Retain the line prefix across reads and compact text in place. */
static int receive(int fd, int binary)
{
    char buffer[256];
    int count, at, used, byte, state = LINE_START;

    while ((count = read(fd, buffer, sizeof(buffer))) > 0) {
        if (!binary) {
            used = 0;
            for (at = 0; at < count; at++) {
                byte = buffer[at] & 255;
                if (state >= LINE_CR) {
                    if (byte != '\n') return 1;
                    if (state == LINE_DOT_CR) return write_all(1, buffer, used);
                    buffer[used++] = '\n';
                    state = LINE_START;
                } else if (byte == '\r') {
                    state = state == LINE_DOT ? LINE_DOT_CR : LINE_CR;
                } else if (state == LINE_START && byte == '.') {
                    state = LINE_DOT;
                } else {
                    if (state == LINE_DOT && byte != '.') return 1;
                    if ((byte < 32 && byte != '\t') || byte == 127) byte = '?';
                    buffer[used++] = byte;
                    state = LINE_DATA;
                }
            }
            count = used;
        }
        if (write_all(1, buffer, count)) return 1;
    }
    return count < 0 || !binary;
}

int main(int argc, char **argv)
{
    char address[16] = {16, AF_INET};
    char *selector = "";
    int port = 70, binary = 0, option, fd, length, i, byte, result;

    while ((option = getopt(argc, argv, "bp:")) != -1) {
        if (option == 'b') binary = 1;
        else if (option == 'p') port = port_number(optarg);
        else return usage();
    }
    if (!port || optind >= argc || argc - optind > 2) return usage();
    if (argc - optind == 2) selector = argv[optind + 1];
    length = strlen(selector);
    if (length > 255) return usage();
    for (i = 0; i < length; i++) {
        byte = selector[i] & 255;
        if (byte < 32 || byte == 127) return usage();
    }
    address[2] = port >> 8;
    address[3] = port;
    if (resolve(argv[optind], &address[4])) return report("gopher: unknown host\n", 1);
    fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) return report("gopher: cannot open socket\n", 1);
    if (connect(fd, address, sizeof(address))) {
        close(fd);
        return report("gopher: connection failed\n", 1);
    }
    result = write_all(fd, selector, length) || write_all(fd, "\r\n", 2) || receive(fd, binary);
    if (close(fd) || result) return report("gopher: incomplete response or I/O error\n", 1);
    return 0;
}
