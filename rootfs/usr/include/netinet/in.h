#ifndef _NETINET_IN_H_
#define _NETINET_IN_H_

#define IPPROTO_TCP 6
#define IPPROTO_UDP 17
#define INADDR_ANY 0UL
#define INADDR_LOOPBACK 0x7f000001UL
#define INADDR_BROADCAST 0xffffffffUL

typedef unsigned long in_addr_t;
typedef unsigned short in_port_t;

struct in_addr {
    in_addr_t s_addr;
};

struct sockaddr_in {
    unsigned char sin_len;
    unsigned char sin_family;
    in_port_t sin_port;
    struct in_addr sin_addr;
    char sin_zero[8];
};

#endif
