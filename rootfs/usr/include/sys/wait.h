#ifndef _SYS_WAIT_H_
#define _SYS_WAIT_H_

#include <sys/types.h>

#define WNOHANG 1

#define WEXITSTATUS(status) (((status) >> 8) & 255)
#define WTERMSIG(status) ((status) & 127)
#define WIFEXITED(status) (((status) & 127) == 0)
/* Signal codes occupy 1 through 126. Keep one evaluation of status. */
#define WIFSIGNALED(status) (((((status) & 127) + 1) & 127) > 1)

pid_t waitpid(pid_t, int *, int);

#endif
