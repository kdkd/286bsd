#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define NTP_BYTES 48
#define NTP_ORIGIN 24
#define NTP_TRANSMIT 40

static int error(char *message)
{
    write(2, message, strlen(message));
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

/* Add or subtract the 1900 to 1970 offset modulo one NTP era. */
static void shift_epoch(char *stamp, int direction)
{
    char epoch[4];
    int i, sum, carry = 0;

    epoch[0] = 0x83;
    epoch[1] = 0xaa;
    epoch[2] = 0x7e;
    epoch[3] = 0x80;
    for (i = 3; i >= 0; i--) {
        sum = (stamp[i] & 255) + direction * (epoch[i] & 255) + carry;
        stamp[i] = sum;
        if (sum < 0) carry = -1;
        else carry = sum >> 8;
    }
}

/* Divide a big-endian 32-bit value in place using only 16-bit arithmetic. */
static int divide_stamp(char *stamp, int divisor)
{
    int i, digits, remainder = 0;

    for (i = 0; i < 4; i++) {
        digits = remainder * 256 + (stamp[i] & 255);
        stamp[i] = digits / divisor;
        remainder = digits % divisor;
    }
    return remainder;
}

static void pair(char *output, int number)
{
    output[0] = '0' + number / 10;
    output[1] = '0' + number % 10;
}

static int utc_operand(char *stamp, char *operand, char *display)
{
    int days, month = 1, year = 1970, month_days, year_days;
    int second, minute, hour;

    shift_epoch(stamp, -1);
    second = divide_stamp(stamp, 60);
    minute = divide_stamp(stamp, 60);
    hour = divide_stamp(stamp, 24);
    days = ((stamp[2] & 255) << 8) | (stamp[3] & 255);
    /* A signed-negative day count here represents more than 32767 days. */
    while (year < 2080) {
        year_days = 365 + ((year & 3) == 0);
        if (days >= 0 && days < year_days) break;
        days = days - year_days;
        year++;
    }
    if (year < 1980 || year == 2080) return 1;
    for (;;) {
        month_days = 31;
        if (month == 2) month_days = 28 + ((year & 3) == 0);
        if (month == 4 || month == 6 || month == 9 || month == 11) month_days = 30;
        if (days < month_days) break;
        days = days - month_days;
        month++;
    }
    pair(operand, year % 100);
    pair(&operand[2], month);
    pair(&operand[4], days + 1);
    pair(&operand[6], hour);
    pair(&operand[8], minute);
    operand[10] = '.';
    pair(&operand[11], second);
    operand[13] = 0;
    memcpy(display, "0000-00-00 00:00:00 UTC\r\n", 26);
    pair(display, year / 100);
    pair(&display[2], year % 100);
    pair(&display[5], month);
    pair(&display[8], days + 1);
    pair(&display[11], hour);
    pair(&display[14], minute);
    pair(&display[17], second);
    return 0;
}

#ifdef RDATE
static int exchange(int fd, char *address, char *stamp)
{
    int waitfd[3], used = 0, n;

    if (connect(fd, address, 16)) return 1;
    waitfd[0] = fd;
    waitfd[1] = POLLIN;
    while (used < 4) {
        if (poll(waitfd, 1, 3000) != 1) return 1;
        n = read(fd, stamp + used, 4 - used);
        if (n <= 0) return 1;
        used = used + n;
    }
    return 0;
}
#else
static void request_stamp(char *packet)
{
    char now[8];
    int i;

    if (gettimeofday(now, 0)) memset(now, 0, 8);
    for (i = 0; i < 4; i++) packet[NTP_TRANSMIT + i] = now[3 - i];
    shift_epoch(&packet[NTP_TRANSMIT], 1);
    packet[NTP_TRANSMIT + 7] = 1;
}

static int exchange(int fd, char *address, char *reply)
{
    char request[NTP_BYTES], peer[16];
    int ready[3], peer_size[1];
    int attempt, count, header, stratum, i, timeout = 16000;

    memset(request, 0, NTP_BYTES);
    request[0] = 0x23;
    request_stamp(request);
    if (sendto(fd, request, NTP_BYTES, 0, address, 16) != NTP_BYTES) return 1;
    ready[0] = fd;
    ready[1] = POLLIN;
    for (attempt = 0; attempt < 6; attempt++) {
        count = poll(ready, 1, timeout);
        if (count < 0) return 1;
        /* A late reply to the first request can carry a stale clock value. */
        if (!attempt && !count) {
            request_stamp(request);
            request[NTP_TRANSMIT + 7] = 2;
            if (sendto(fd, request, NTP_BYTES, 0, address, 16) != NTP_BYTES) return 1;
        }
        timeout = 1000;
        if (!count || !(ready[2] & POLLIN)) continue;
        peer_size[0] = 16;
        count = recvfrom(fd, reply, NTP_BYTES, MSG_DONTWAIT, peer, peer_size);
        if (count < NTP_BYTES || peer_size[0] != 16 || memcmp(&peer[1], &address[1], 7)) continue;
        header = reply[0] & 255;
        stratum = reply[1] & 255;
        if ((header & 0xc0) == 0xc0 || (header & 0x3f) != 0x24 || stratum < 1 || stratum > 15) continue;
        if (memcmp(&reply[NTP_ORIGIN], &request[NTP_TRANSMIT], 8)) continue;
        for (i = NTP_TRANSMIT; i < NTP_BYTES; i++) {
            if (reply[i]) return 0;
        }
    }
    return 1;
}

#endif

int main(int argc, char **argv)
{
    char address[16], reply[NTP_BYTES], operand[14], display[26];
    int index = 1, fd, status;
#ifdef RDATE
    int query = 1, port = 37;

    if (argc > 1 && !strcmp(argv[1], "-s")) {
        query = 0;
        index++;
    } else if (argc > 1 && !strcmp(argv[1], "-p")) index++;
#else
    int query = 0, port = 123;

    if (argc > 1 && !strcmp(argv[1], "-q")) {
        query = 1;
        index++;
    }
#endif
    if (argc == index + 2) port = port_number(argv[index + 1]);
    if (!port || argc < index + 1 || argc > index + 2) {
#ifdef RDATE
        error("usage: rdate [-ps] HOST [PORT]\r\n");
#else
        error("usage: ntpdate [-q] HOST [PORT]\r\n");
#endif
        return 2;
    }
    memset(address, 0, 16);
    address[0] = 16;
    address[1] = AF_INET;
    address[2] = port >> 8;
    address[3] = port;
#ifdef RDATE
    if (resolve(argv[index], &address[4])) return error("rdate: cannot resolve host\r\n");
    fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) return error("rdate: cannot open TCP socket\r\n");
#else
    if (resolve(argv[index], &address[4])) return error("ntpdate: cannot resolve host\r\n");
    fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) return error("ntpdate: cannot open UDP socket\r\n");
#endif
    status = exchange(fd, address, reply);
    close(fd);
#ifdef RDATE
    if (status) return error("rdate: unable to read the time\r\n");
    if (utc_operand(reply, operand, display)) return error("rdate: time outside the RTC range\r\n");
#else
    if (status) return error("ntpdate: no valid reply\r\n");
    if (utc_operand(&reply[NTP_TRANSMIT], operand, display)) return error("ntpdate: time outside the RTC range\r\n");
#endif
    if (!query) {
        status = rtcset(operand);
        if (status == -2) {
            sleep(1);
            status = rtcset(operand);
        }
#ifdef RDATE
        if (status) return error("rdate: cannot set the clock\r\n");
#else
        if (status) return error("ntpdate: cannot set the clock\r\n");
#endif
    }
    write(1, display, strlen(display));
    return 0;
}
