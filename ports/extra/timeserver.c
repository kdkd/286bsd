#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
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

static int binary_time(char *stamp)
{
    unsigned char now[8], epoch[4] = {0x80, 0x7e, 0xaa, 0x83};
    int i, sum = 0;

    if (gettimeofday(now, 0)) return 0;
    /* Add the 1900 epoch offset and write the low 32 bits in network order. */
    for (i = 0; i < 4; i++) {
        sum = sum + now[i] + epoch[i];
        stamp[3-i] = sum;
        sum = sum >> 8;
    }
    return 4;
}

static int daytime(char *stamp)
{
    unsigned char rtc[7];

    if (rtcget(rtc)) return 0;
    return snprintf(stamp, 32, "%04d-%02d-%02d %02d:%02d:%02d UTC\r\n",
        1900 + rtc[6], rtc[4], rtc[3], rtc[2], rtc[1], rtc[0]);
}

static void reply_time(int fd, int text)
{
    char stamp[32];
    int size, sent = 0, n;

    size = text ? daytime(stamp) : binary_time(stamp);
    while (sent < size) {
        n = write(fd, stamp + sent, size - sent);
        if (n <= 0) return;
        sent += n;
    }
}

int main(int argc, char **argv)
{
    char address[16] = {16, AF_INET};
    int port = 37, listener, client, text = 0, first = 1;

    if (argc > 1 && !strcmp(argv[1], "-d")) {
        text = 1;
        port = 13;
        first = 2;
    }
    if (argc == first + 1) port = port_number(argv[first]);
    if (!port || argc > first + 1) {
        fputs("usage: timeserver [-d] [PORT]\n", stderr);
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
        reply_time(client, text);
        close(client);
    }
    return 1;
}
