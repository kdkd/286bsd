#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

enum { LINE = 511, INPUT = 96, TARGET = 32, BLOCK = 64 };

static int send_text(int fd, char *text)
{
    int left = strlen(text), n;

    while (left) {
        n = write(fd, text, left);
        if (n <= 0) return -1;
        text += n;
        left -= n;
    }
    return 0;
}

static int send_line(int fd, char *command, char *target, char *separator, char *text)
{
    return send_text(fd, command) || send_text(fd, target) ||
        send_text(fd, separator) || send_text(fd, text) || send_text(fd, "\r\n");
}

static int token(char *value, int maximum)
{
    int c, count = 0;

    if (*value == ':') return 0;
    while ((c = *value++)) {
        if (c <= 32 || c >= 127 || ++count > maximum) return 0;
    }
    return count;
}

static int channel_token(char *name)
{
    return (*name == '#' || *name == '&') && token(name, TARGET) > 1;
}

static int server_line(int fd, char *line, char *channel, int *registered)
{
    char *command = line, *p;

    for (p = line; *p; p++)
        if (*p < 32 || *p > 126) *p = '?';
    if (*line == ':') {
        p = strchr(line, ' ');
        if (p) command = p + 1;
    }
    if (!strncmp(command, "PING ", 5))
        return send_line(fd, "PONG ", command + 5, "", "");
    puts(line);
    if (!*registered && !strncmp(command, "001 ", 4)) {
        *registered = 1;
        if (*channel) return send_line(fd, "JOIN ", channel, "", "");
    }
    return 0;
}

static int user_line(int fd, char *line, char *channel)
{
    char *end;

    if (!*line) return 0;
    if (!strcmp(line, "/quit")) {
        return send_line(fd, "QUIT", "", "", "") ? -1 : 1;
    }
    if (!strncmp(line, "/join ", 6)) {
        if (!channel_token(line + 6)) {
            puts("Use /join #channel");
            return 0;
        }
        strcpy(channel, line + 6);
        return -send_line(fd, "JOIN ", channel, "", "");
    }
    if (!strncmp(line, "/msg ", 5)) {
        end = strchr(line + 5, ' ');
        if (end && end[1]) {
            *end = 0;
            if (token(line + 5, TARGET)) return -send_line(fd, "PRIVMSG ", line + 5, " :", end + 1);
        }
        puts("Use /msg nick text");
        return 0;
    }
    if (!strncmp(line, "/raw ", 5))
        return -send_line(fd, line + 5, "", "", "");
    if (*line == '/' || !*channel) {
        puts("Use /join, /msg, /raw, or /quit.");
        return 0;
    }
    return -send_line(fd, "PRIVMSG ", channel, " :", line);
}

static int port_number(char *text)
{
    int value = 0, digit;

    while (*text) {
        digit = *text++ - '0';
        if (digit < 0 || digit > 9 || value < 0 || value > 6553 ||
            (value == 6553 && digit > 5)) return 0;
        value = value * 10 + digit;
    }
    return value;
}

static int open_server(char *host, int port)
{
    char addr[16];
    int fd;

    memset(addr, 0, 16);
    addr[0] = 16;
    addr[1] = AF_INET;
    addr[2] = port >> 8;
    addr[3] = port;
    if (resolve(host, addr + 4)) return -1;
    fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0 || connect(fd, addr, 16)) return -1;
    return fd;
}

static int usage(void)
{
    fputs("usage: irc [-p port] host nick [channel]\n", stderr);
    return 2;
}

int main(int argc, char **argv)
{
    char server[LINE+1], input[INPUT+TARGET+1], chunk[BLOCK];
    char *channel = input + INPUT;
    int pollset[6];
    int arg = 1, port = 6667, fd, at, n, c, code;
    int received = 0, typed = 0, carriage = 0, registered = 0;

    if (argc >= 4 && !strcmp(argv[1], "-p")) {
        port = port_number(argv[2]);
        if (!port) return usage();
        arg = 3;
    }
    if (argc < arg+2 || argc > arg+3 || !token(argv[arg+1], 24)) return usage();
    *channel = 0;
    if (argc == arg+3) {
        if (!channel_token(argv[arg+2])) return usage();
        strcpy(channel, argv[arg+2]);
    }
    fd = open_server(argv[arg], port);
    if (fd < 0) {
        fputs("irc: connection failed\n", stderr);
        return 1;
    }
    if (send_line(fd, "NICK ", argv[arg+1], "", "") ||
        send_line(fd, "USER ", argv[arg+1], " 0 * :", argv[arg+1])) return 1;

    pollset[0] = 0; pollset[1] = POLLIN; pollset[3] = fd; pollset[4] = POLLIN;
    for (;;) {
        if (poll(pollset, 2, -1) < 1 ||
            ((pollset[2] | pollset[5]) & (POLLERR | POLLNVAL))) return 1;
        if (pollset[5] & (POLLIN | POLLHUP)) {
            n = read(fd, chunk, BLOCK);
            if (n < 0) return 1;
            if (!n) break;
            for (at = 0; at < n; at++) {
                c = chunk[at] & 255;
                if (c == 10) {
                    if (received >= 0) {
                        if (received && server[received-1] == 13) received--;
                        server[received] = 0;
                        if (received && server_line(fd, server, channel, &registered)) return 1;
                    }
                    received = 0;
                } else if (received == LINE || !c) received = -1;
                else if (received >= 0) server[received++] = c;
            }
        }
        if (pollset[2] & (POLLIN | POLLHUP)) {
            n = read(0, chunk, 1);
            if (n < 0) return 1;
            c = chunk[0];
            if (!n || c == 4) {
                code = user_line(fd, "/quit", channel);
                if (code < 0) return 1;
                break;
            }
            if (c == 10 && carriage) {
                carriage = 0;
                continue;
            }
            carriage = c == 13;
            if (c == 10 || c == 13) {
                puts("");
                input[typed] = 0;
                code = user_line(fd, input, channel);
                typed = 0;
                if (code < 0) return 1;
                if (code) break;
            } else if (c == 8 || c == 127) {
                if (typed) {
                    typed--;
                    write(1, "\b \b", 3);
                }
            } else if (c >= 32 && c <= 126 && typed < INPUT-1) {
                input[typed++] = c;
                putchar(c);
            }
        }
    }
    return close(fd);
}
