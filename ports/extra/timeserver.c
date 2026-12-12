#include <netinet/in.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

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

static void reply_time(int fd)
{
    unsigned char now[8], stamp[4], epoch[4] = {0x80, 0x7e, 0xaa, 0x83};
    int i, sent, n, sum = 0;

    if (gettimeofday(now, 0)) return;
    /* Add the 1900 epoch offset and write the low 32 bits in network order. */
    for (i = 0; i < 4; i++) {
        sum = sum + now[i] + epoch[i];
        stamp[3-i] = sum;
        sum = sum >> 8;
    }
    sent = 0;
    while (sent < 4) {
        n = write(fd, stamp + sent, 4 - sent);
        if (n <= 0) return;
        sent += n;
    }
}

int main(int argc, char **argv)
{
    char address[16] = {16, AF_INET};
    int port = 37, listener, client;

    if (argc == 2) port = port_number(argv[1]);
    if (!port || argc > 2) {
        fputs("usage: timeserver [PORT]\n", stderr);
        return 2;
    }
    address[2] = port >> 8;
    address[3] = port;
    listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener < 0 || bind(listener, address, 16) || listen(listener, 2)) {
        fputs("timeserver: cannot listen on TCP port\n", stderr);
        return 1;
    }
    while ((client = accept(listener, 0, 0)) >= 0) {
        reply_time(client);
        close(client);
    }
    return 1;
}
