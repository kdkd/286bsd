#ifndef _SYS_SELECT_H_
#define _SYS_SELECT_H_

#include <sys/time.h>

#define FD_SETSIZE 16
typedef unsigned int fd_set;

#define FD_ZERO(set) (*(set) = 0)
#define FD_SET(fd, set) (*(set) |= 1U << (fd))
#define FD_CLR(fd, set) (*(set) &= ~(1U << (fd)))
#define FD_ISSET(fd, set) ((*(set) & (1U << (fd))) != 0)

int select(int, fd_set *, fd_set *, fd_set *, struct timeval *);

#endif
