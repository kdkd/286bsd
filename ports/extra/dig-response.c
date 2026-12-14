#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "dig-wire.inc"

static int error(char *message)
{
    fprintf(stderr, "dig: %s\n", message);
    return 1;
}

static char *type_name(int type)
{
    switch (type) {
    case A: return "A";
    case NS: return "NS";
    case CNAME: return "CNAME";
    case PTR: return "PTR";
    case MX: return "MX";
    case TXT: return "TXT";
    case AAAA: return "AAAA";
    }
    return 0;
}

static int word(char *bytes)
{
    return ((bytes[0] & 255) << 8) | (bytes[1] & 255);
}

/* Return the end of the encoded field, including a terminating pointer. */
static int name_at(char *packet, int size, int at, int limit, char *name)
{
    int end = 0, used = 0, jumps = 0, n, offset, byte;

    while (at < limit) {
        n = packet[at++] & 255;
        if (!n) {
            if (!used) name[used++] = '.';
            name[used] = 0;
            return end ? end : at;
        }
        if (n >= 192) {
            if (at == limit || ++jumps > 16) return -1;
            offset = ((n & 63) << 8) | (packet[at++] & 255);
            if (offset < HEADER || offset >= at - 2) return -1;
            if (!end) end = at;
            at = offset;
            limit = size;
        } else {
            if (n > 63 || n > limit - at || used + n >= 255) return -1;
            while (n--) {
                byte = packet[at++] & 255;
                name[used++] = byte > 32 && byte < 127 && byte != '.' ? byte : '?';
            }
            name[used++] = '.';
        }
    }
    return -1;
}

static int print_data(int type, char *packet, int size, int at, int end)
{
    char target[256];
    int i, n, byte, preference = 0;

    if (type == A) {
        if (end - at != 4) return 1;
        printf("%u.%u.%u.%u\n", packet[at] & 255, packet[at+1] & 255,
            packet[at+2] & 255, packet[at+3] & 255);
    } else if (type == AAAA) {
        if (end - at != 16) return 1;
        for (i = at; i < end; i += 2) {
            if (i != at) putchar(':');
            printf("%x", word(packet + i));
        }
        putchar('\n');
    } else if (type == TXT) {
        if (at == end) return 1;
        while (at < end) {
            n = packet[at++] & 255;
            if (n > end - at) return 1;
            putchar('"');
            while (n--) {
                byte = packet[at++] & 255;
                if (byte == '"' || byte == '\\') putchar('\\');
                if (byte < 32 || byte > 126) printf("\\%03u", byte);
                else putchar(byte);
            }
            putchar('"');
            putchar(at < end ? ' ' : '\n');
        }
    } else {
        if (type == MX) {
            if (end - at < 3) return 1;
            preference = word(packet + at);
            at += 2;
        }
        if (name_at(packet, size, at, end, target) != end) return 1;
        if (type == MX) printf("%u ", preference);
        puts(target);
    }
    return 0;
}

static int answers(char *packet, int size, int at, int brief)
{
    char owner[256], *kind;
    int remaining = word(packet + 6), type, bytes, seen = 0;

    if (remaining < 0) return error("invalid answer count");
    while (remaining--) {
        at = name_at(packet, size, at, size, owner);
        if (at < 0 || size - at < 10) return error("invalid response");
        type = word(packet + at);
        kind = type_name(type);
        bytes = word(packet + at + 8);
        if (bytes < 0 || bytes > size - at - 10) return error("invalid record length");
        if (kind && word(packet + at + 2) == 1) {
            if (!brief) printf("%s\tIN\t%s\t", owner, kind);
            if (print_data(type, packet, size, at + 10, at + 10 + bytes)) return error("invalid record data");
            seen++;
        }
        at += 10 + bytes;
    }
    if (!seen) return error("no answers");
    return 0;
}

int main(int argc, char **argv)
{
    char packet[REPLY];
    int at, count, size = 0;

    if (argc != 3) return error("invalid response arguments");
    at = atoi(argv[1]);
    while (size < REPLY) {
        count = read(0, packet + size, REPLY - size);
        if (count < 0) return error("cannot read response");
        if (!count) break;
        size += count;
    }
    if (at < HEADER + 5 || at > size) return error("invalid response");
    return answers(packet, size, at, !strcmp(argv[2], "short"));
}
