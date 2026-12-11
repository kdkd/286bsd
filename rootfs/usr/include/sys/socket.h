#ifndef _SYS_SOCKET_H_
#define _SYS_SOCKET_H_

#define AF_UNSPEC 0
#define AF_INET 2
#define AF_INET6 28
#define SOCK_STREAM 1
#define SOCK_DGRAM 2
#define MSG_DONTWAIT 0x80
#define SHUT_RD 0
#define SHUT_WR 1
#define SHUT_RDWR 2

struct sockaddr {
    unsigned char sa_len;
    unsigned char sa_family;
    char sa_data[14];
};

typedef int socklen_t;

int socket(int, int, int);
int bind(int, const struct sockaddr *, int);
int connect(int, const struct sockaddr *, int);
int shutdown(int, int);
int listen(int, int);
int accept(int, struct sockaddr *, int *);
int sendto(int, const void *, unsigned int, int, const struct sockaddr *, int);
int recvfrom(int, void *, unsigned int, int, struct sockaddr *, int *);

#endif
