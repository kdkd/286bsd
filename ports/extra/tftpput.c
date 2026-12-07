#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define BLOCK_BYTES 512

static int usage(void)
{
    char *text = "usage: tftpput HOST LOCAL REMOTE [PORT]\r\n";
    write(2, text, strlen(text));
    return 2;
}

static int failed(void)
{
    char *text = "tftpput: transfer failed or timed out\r\n";
    write(2, text, strlen(text));
    return 1;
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

static int exchange(int fd, char *packet, int length, char *address, int block)
{
    char reply[6];
    char peer[16];
    int ready[3];
    int peer_size[1];
    int attempt, seen, count, opening = packet[1] == 2;

    ready[0] = fd;
    ready[1] = POLLIN;
    for (attempt = 0; attempt < 5; attempt++) {
        if (sendto(fd, packet, length, 0, address, 16) != length) return 1;
        for (seen = 0; seen < 8; seen++) {
            count = poll(ready, 1, 1000);
            if (count < 0) return 1;
            if (!count) break;
            if (!(ready[2] & POLLIN)) return 1;
            peer_size[0] = 16;
            count = recvfrom(fd, reply, 6, MSG_DONTWAIT, peer, peer_size);
            if (count == -2) continue;
            if (count < 0) return 1;
            if (count < 4 || peer_size[0] != 16 || peer[1] != AF_INET ||
                memcmp(&peer[4], &address[4], 4) || !(peer[2] | peer[3])) continue;
            if (!opening && (peer[2] != address[2] || peer[3] != address[3])) continue;
            if (!reply[0] && reply[1] == 5 && count >= 5) return 1;
            if (count != 4 || reply[0] || reply[1] != 4) continue;
            if (((reply[2] << 8) | reply[3]) != block) continue;
            address[2] = peer[2];
            address[3] = peer[3];
            return 0;
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    char address[16];
    char packet[516];
    int file = 0, port = 69, fd, block = 1, bytes, used;

    if (argc < 4 || argc > 5) return usage();
    if (argc == 5) port = port_number(argv[4]);
    used = strlen(argv[3]);
    if (!port || used < 1 || used > 255) return usage();
    if (strcmp(argv[2], "-")) file = open(argv[2], O_RDONLY);
    if (file < 0) return failed();
    memset(address, 0, 16);
    address[0] = 16;
    address[1] = AF_INET;
    address[2] = port >> 8;
    address[3] = port;
    if (resolve(argv[1], &address[4])) return failed();
    fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) return failed();
    packet[0] = 0;
    packet[1] = 2;
    memcpy(&packet[2], argv[3], used + 1);
    memcpy(&packet[used + 3], "octet", 6);
    if (exchange(fd, packet, used + 9, address, 0)) return failed();

    packet[1] = 3;
    for (;;) {
        used = 0;
        while (used < BLOCK_BYTES) {
            bytes = read(file, &packet[4 + used], BLOCK_BYTES - used);
            if (bytes < 0) return failed();
            if (!bytes) break;
            used = used + bytes;
        }
        packet[2] = block >> 8;
        packet[3] = block;
        if (exchange(fd, packet, used + 4, address, block)) return failed();
        if (used < BLOCK_BYTES) return 0;
        block++;
    }
}
