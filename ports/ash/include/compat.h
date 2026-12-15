#ifndef ASH_286BSD_COMPAT_H
#define ASH_286BSD_COMPAT_H

#include <sys/types.h>

#define EINTR 4
#define ENXIO 6
#define ECHILD 10
#define EISDIR 21
#define ENFILE 23
#define EMFILE 24
#define ETXTBSY 26
#define EROFS 30
#define PIPE_BUF 512

int kill(pid_t, int);
ssize_t ash_read_command(char *, size_t);

#endif
