#include <ctype.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "dig-wire.inc"

#define REQUEST 176

static int error(char *message)
{
    fprintf(stderr, "dig: %s\n", message);
    return 1;
}

static int query_type(char *name)
{
    if (!strcmp(name, "A")) return A;
    if (!strcmp(name, "NS")) return NS;
    if (!strcmp(name, "CNAME")) return CNAME;
    if (!strcmp(name, "PTR")) return PTR;
    if (!strcmp(name, "MX")) return MX;
    if (!strcmp(name, "TXT")) return TXT;
    if (!strcmp(name, "AAAA")) return AAAA;
    return -1;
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

static int query(char *name, int type, char *packet)
{
    char now[8], *mark;
    int end = HEADER, n;

    memset(packet, 0, REQUEST);
    if (gettimeofday(now, 0)) memset(now, 0, 8);
    packet[0] = now[4] ^ getpid();
    packet[1] = now[0] ^ now[5];
    packet[2] = 1;
    packet[5] = 1;
    if (!strcmp(name, ".")) name++;
    while (*name) {
        mark = strchr(name, '.');
        n = mark ? mark - name : strlen(name);
        if (!n || n > 63 || end + n + 6 > REQUEST) return 0;
        packet[end++] = n;
        memcpy(packet + end, name, n);
        end += n;
        if (!mark) break;
        name = mark + 1;
    }
    packet[end + 2] = type;
    packet[end + 4] = 1;
    return end + 5;
}

static int exchange(char *packet, char *address, char *reply, int length)
{
    char peer[16];
    int events[3], peerlen[1];
    int fd, attempt, size = -1;

    fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) return -1;
    events[0] = fd;
    events[1] = POLLIN;
    if (sendto(fd, packet, length, 0, address, 16) == length) {
        for (attempt = 0; attempt < 4; attempt++) {
            if (poll(events, 1, 2000) != 1) break;
            peerlen[0] = 16;
            size = recvfrom(fd, reply, REPLY, MSG_DONTWAIT, peer, peerlen);
            if (size >= HEADER && peerlen[0] == 16 && !memcmp(peer + 1, address + 1, 7) &&
                !memcmp(packet, reply, 2) && (reply[2] & 0xf8) == 0x80) break;
            size = -1;
        }
    }
    close(fd);
    return size;
}

static int same_question(char *query, char *reply, int length)
{
    int i;

    if (reply[4] || reply[5] != 1) return 0;
    for (i = HEADER; i < length - 4; i++) {
        if (tolower(query[i] & 255) != tolower(reply[i] & 255)) return 0;
    }
    return !memcmp(query + i, reply + i, 4);
}

/* A DNS datagram fits in one native pipe slot. */
static int print_reply(char *reply, int size, int offset, int brief)
{
    char start[5];
    char *args[4];
    int channel[2];

    if (pipe(channel)) return error("cannot open response pipe");
    if (write(channel[1], reply, size) != size) return error("cannot queue response");
    close(channel[1]);
    if (channel[0]) {
        if (dup2(channel[0], 0) != 0) return error("cannot redirect response");
        close(channel[0]);
    }
    snprintf(start, sizeof start, "%d", offset);
    args[0] = "dig-response";
    args[1] = start;
    args[2] = brief ? "short" : "full";
    args[3] = 0;
    execv("/usr/local/bin/dig-response", args);
    execv("/spool/bin/dig-response", args);
    execvp(args[0], args);
    return error("cannot start dig-response");
}

int main(int argc, char **argv)
{
    char packet[REQUEST], reply[REPLY], address[16];
    char *server = getenv("DNS_SERVER"), *name = 0;
    int arg, port = 53, type = 0, brief = 0, length, size;

    for (arg = 1; arg < argc; arg++) {
        if (argv[arg][0] == '@') server = argv[arg] + 1;
        else if (!strcmp(argv[arg], "+short")) brief = 1;
        else if (!strcmp(argv[arg], "-p")) {
            if (++arg == argc) port = 0;
            else port = port_number(argv[arg]);
        }
        else if (!name) name = argv[arg];
        else if (!type) type = query_type(argv[arg]);
        else type = -1;
    }
    if (!server || !*server || !name || !*name || type < 0 || !port) {
        error("usage: dig [@SERVER] [-p PORT] [+short] NAME [A|AAAA|CNAME|MX|NS|PTR|TXT]");
        return 2;
    }
    length = query(name, type ? type : A, packet);
    if (!length) return error("invalid query name");
    memset(address, 0, 16);
    address[0] = 16;
    address[1] = AF_INET;
    address[2] = port >> 8;
    address[3] = port;
    if (resolve(server, address + 4)) return error("cannot resolve server");
    size = exchange(packet, address, reply, length);
    if (size < HEADER) return error("no reply");
    if (reply[2] & 2) return error("truncated UDP response");
    if (size < length || !same_question(packet, reply, length)) return error("question mismatch");
    if ((reply[3] & 15) == 3) return error("NXDOMAIN");
    if (reply[3] & 15) return error("server returned an error");
    return print_reply(reply, size, length, brief);
}
