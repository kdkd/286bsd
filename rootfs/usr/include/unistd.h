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
#ifdef __ia16__
long lseek(int, long, int);
int gethostname(char *, size_t);
#else
off_t lseek(int, off_t, int);
#endif
int lseek32(int, int [2], int);
int dup(int);
int dup2(int, int);
int pipe(int [2]);
int ftruncate(int, off_t);
int chdir(const char *);
char *getcwd(char *, size_t);
int unlink(const char *);
int rmdir(const char *);
int isatty(int);
pid_t fork(void);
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
/* A boot record returns its byte length, or zero at EOF. ATINFO_SPOOL
 * returns the used slot count in the low byte and free count in the high
 * byte. ATINFO_MEMORY returns 12 bytes of little-endian KiB counts:
 * total, resident, free worker banks, kernel, reserved, and unmanaged.
 * Errors return -1. Boot records include a trailing NUL. */
#define ATINFO_SPOOL 0xffff
#define ATINFO_MEMORY 0xfffd
int atinfo(unsigned int, void *, size_t);
void *sbrk(int);
extern char *optarg;
extern int optind, opterr, optopt, optreset;
#endif
