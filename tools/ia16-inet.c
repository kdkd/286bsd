#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

unsigned short htons(unsigned short number)
{
    return (unsigned short)((number << 8) | (number >> 8));
}

unsigned short ntohs(unsigned short number)
{
    return htons(number);
}

unsigned long htonl(unsigned long number)
{
    return ((unsigned long)htons((unsigned short)number) << 16) |
        htons((unsigned short)(number >> 16));
}

unsigned long ntohl(unsigned long number)
{
    return htonl(number);
}

int inet_pton(int family, const char *source, void *destination)
{
    unsigned char address[4];
    unsigned int i, part;

    if (family != AF_INET) {
        errno = EAFNOSUPPORT;
        return -1;
    }
    for (i = 0; i < sizeof(address); ++i) {
        if (*source < '0' || *source > '9')
            return 0;
        if (*source == '0' && source[1] >= '0' && source[1] <= '9')
            return 0;
        part = 0;
        do {
            part = part * 10 + (*source++ - '0');
            if (part > 255)
                return 0;
        } while (*source >= '0' && *source <= '9');
        address[i] = part;
        if (i + 1 < sizeof(address) && *source++ != '.')
            return 0;
    }
    if (*source)
        return 0;
    memcpy(destination, address, sizeof(address));
    return 1;
}

const char *inet_ntop(int family, const void *source, char *destination,
    socklen_t size)
{
    const unsigned char *address = source;
    char text[INET_ADDRSTRLEN];
    int length;

    if (family != AF_INET) {
        errno = EAFNOSUPPORT;
        return NULL;
    }
    length = snprintf(text, sizeof(text), "%u.%u.%u.%u",
        (unsigned int)address[0], (unsigned int)address[1],
        (unsigned int)address[2], (unsigned int)address[3]);
    if (length < 0 || length >= size) {
        errno = ENOSPC;
        return NULL;
    }
    memcpy(destination, text, length + 1);
    return destination;
}
