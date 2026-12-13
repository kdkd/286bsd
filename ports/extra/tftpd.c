#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define BLOCK_BYTES 512
#define ADDRESS_BYTES 16
#define PACKET_BYTES (BLOCK_BYTES + 4)
#define NAME_BYTES 63
#define READ_REQUEST 1
#define DATA 3
#define ACK 4
#define ERROR 5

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

static int send_packet(int fd, char *packet, int bytes, char *peer)
{
    int attempt, result;

    for (attempt = 0; attempt < 32; attempt++) {
        result = sendto(fd, packet, bytes, 0, peer, ADDRESS_BYTES);
        if (result != -2) return result;
        poll(0, 0, 20);
    }
    return -1;
}

static void reject(int fd, char *peer, int code, char *message)
{
    char packet[32];
    int length = strlen(message);

    packet[0] = 0;
    packet[1] = ERROR;
    packet[2] = 0;
    packet[3] = code;
    if (length > sizeof(packet) - 5) length = sizeof(packet) - 5;
    memcpy(packet + 4, message, length);
    packet[4 + length] = 0;
    send_packet(fd, packet, length + 5, peer);
}

static int exchange(int fd, char *packet, int bytes, char *peer)
{
    char reply[5], other[ADDRESS_BYTES];
    int ready[3], size[1], attempt, observed, count;

    ready[0] = fd;
    ready[1] = POLLIN;
    for (attempt = 0; attempt < 5; attempt++) {
        if (send_packet(fd, packet, bytes, peer) != bytes) return 1;
        for (observed = 0; observed < 8; observed++) {
            count = poll(ready, 1, 1000);
            if (count < 0) return 1;
            if (!count) break;
            size[0] = ADDRESS_BYTES;
            count = recvfrom(fd, reply, sizeof(reply), MSG_DONTWAIT, other, size);
            if (count == -2) continue;
            if (count < 0) return 1;
            if (memcmp(other + 2, peer + 2, 6)) {
                reject(fd, other, 5, "Unknown transfer");
                continue;
            }
            if (count >= 5 && !reply[0] && reply[1] == ERROR) return 1;
            if (count == 4 && !reply[0] && reply[1] == ACK &&
                reply[2] == packet[2] && reply[3] == packet[3]) return 0;
        }
    }
    return 1;
}

static void transfer(int input, int fd, char *packet, char *peer)
{
    int block = 1, count, used;

    packet[0] = 0;
    packet[1] = DATA;
    do {
        used = 0;
        while (used < BLOCK_BYTES) {
            count = read(input, packet + 4 + used, BLOCK_BYTES - used);
            if (count < 0) {
                reject(fd, peer, 0, "Read error");
                return;
            }
            if (!count) break;
            used += count;
        }
        packet[2] = block >> 8;
        packet[3] = block;
        if (exchange(fd, packet, used + 4, peer)) return;
        block++;
    } while (used == BLOCK_BYTES);
}

static int request(int fd, char *packet, int bytes, char *peer)
{
    int pos, ch, mode = 0;

    if (bytes > 2 && !packet[0] && packet[1] == READ_REQUEST && packet[2] != '.') {
        for (pos = 2; pos < bytes && pos < NAME_BYTES + 3; pos++) {
            ch = packet[pos];
            if (!ch) {
                mode = pos + 1;
                break;
            }
            if (ch != '-' && ch != '_' && ch != '.' &&
                (ch < '0' || ch > '9') && (ch < 'A' || ch > 'Z') &&
                (ch < 'a' || ch > 'z')) break;
        }
        if (mode > 3 && bytes - mode >= 6 && !packet[mode + 5]) {
            for (pos = mode; pos < mode + 5; pos++) packet[pos] = packet[pos] | 32;
            if (!memcmp(packet + mode, "octet", 6)) return 0;
        }
    }
    reject(fd, peer, 4, "Invalid octet request");
    return 1;
}

int main(int argc, char **argv)
{
    char addr[ADDRESS_BYTES], peer[ADDRESS_BYTES], packet[PACKET_BYTES];
    int info[3], listenfd, fd, input, count, port = 6969;

    if (argc == 3) port = port_number(argv[2]);
    if (argc < 2 || argc > 3 || !port || chdir(argv[1])) {
        write(2, "usage: tftpd directory [port]\r\n", 31);
        return 2;
    }
    listenfd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    memset(addr, 0, sizeof(addr));
    addr[0] = ADDRESS_BYTES;
    addr[1] = AF_INET;
    addr[2] = port >> 8;
    addr[3] = port;
    if (listenfd < 0 || bind(listenfd, addr, ADDRESS_BYTES)) {
        write(2, "tftpd: cannot bind socket\r\n", 27);
        return 1;
    }

    for (;;) {
        /* Reuse the receive address length word for stat after opening. */
        info[0] = ADDRESS_BYTES;
        count = recvfrom(listenfd, packet, sizeof(packet), 0, peer, info);
        if (count < 0) return 1;
        if (request(listenfd, packet, count, peer)) continue;
        input = open(packet + 2, O_RDONLY);
        if (input < 0 || fstat(input, info) || (info[0] & S_IFMT) != S_IFREG) {
            if (input >= 0) close(input);
            reject(listenfd, peer, 1, "File not found");
            continue;
        }
        fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (fd >= 0) {
            transfer(input, fd, packet, peer);
            close(fd);
        } else reject(listenfd, peer, 0, "Server busy");
        close(input);
    }
}
