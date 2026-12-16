#ifndef _SIGNAL_H_
#define _SIGNAL_H_

#define SIGINT 2
#define SIGKILL 9
#define SIGTERM 15
#define SIGSTOP 17
#define SIGCONT 19

#ifdef __ia16__
#include <sys/types.h>
int kill(pid_t, int);
#endif

#endif
