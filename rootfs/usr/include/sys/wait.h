#ifndef _SYS_WAIT_H_
#define _SYS_WAIT_H_

#include <sys/types.h>

#define WNOHANG 1

pid_t waitpid(pid_t, int *, int);

#endif
