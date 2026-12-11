#ifndef _ARPA_INET_H_
#define _ARPA_INET_H_

#include <sys/socket.h>
#include <netinet/in.h>

#define INET_ADDRSTRLEN 16

unsigned short htons(unsigned short);
unsigned short ntohs(unsigned short);
unsigned long htonl(unsigned long);
unsigned long ntohl(unsigned long);
int inet_pton(int, const char *, void *);
const char *inet_ntop(int, const void *, char *, socklen_t);

#endif
