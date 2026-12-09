#ifndef _UNISTD_H_
#define _UNISTD_H_
#include <sys/types.h>
#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
ssize_t read(int, void *, size_t);
ssize_t write(int, const void *, size_t);
int close(int);
off_t lseek(int, off_t, int);
int lseek32(int, int [2], int);
int ftruncate(int, off_t);
int chdir(const char *);
char *getcwd(char *, size_t);
int unlink(const char *);
int rmdir(const char *);
int isatty(int);
int execl(const char *, const char *, ...);
int execv(const char *, char * const []);
int execvp(const char *, char * const []);
unsigned int sleep(unsigned int);
pid_t getpid(void);
pid_t getppid(void);
uid_t getuid(void);
gid_t getgid(void);
void sync(void);
int getopt(int, char * const [], const char *);
/* Copy a NUL-terminated boot message. Return its length, zero at EOF,
 * or -1 if the buffer is invalid or too small. */
int bootlog(unsigned int, char *, size_t);
extern char *optarg;
extern int optind, opterr, optopt, optreset;
#endif
