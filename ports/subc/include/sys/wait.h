#ifndef _SYS_WAIT_H_
#define _SYS_WAIT_H_

#define WNOHANG 1

int waitpid(int pid, int *status, int options);

#endif
