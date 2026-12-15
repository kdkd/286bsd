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
void _exit(int) __attribute__((__noreturn__));
int gethostname(char *, size_t);
char *getlogin(void);
int getlogin_r(char *, size_t);
char *ttyname(int);
int ttyname_r(int, char *, size_t);
#define _SC_ARG_MAX 1
#define _SC_CLK_TCK 3
#define _SC_NGROUPS_MAX 4
#define _SC_OPEN_MAX 5
#define _SC_VERSION 8
#define _SC_STREAM_MAX 26
#define _SC_PAGESIZE 47
#define _SC_PAGE_SIZE _SC_PAGESIZE
#define _SC_NPROCESSORS_CONF 57
#define _SC_NPROCESSORS_ONLN 58
long sysconf(int);
int getdtablesize(void);
#endif
off_t lseek(int, off_t, int);
int lseek32(int, int [2], int);
int dup(int);
int dup2(int, int);
int pipe(int [2]);
int ftruncate(int, off_t);
#ifdef __ia16__
int truncate(const char *, off_t);
#else
int ftruncate32(int, const int [2]);
#endif
int chdir(const char *);
char *getcwd(char *, size_t);
int unlink(const char *);
int rmdir(const char *);
int isatty(int);
pid_t fork(void);
int execl(const char *, const char *, ...);
int execv(const char *, char * const []);
#ifdef __ia16__
int execve(const char *, char * const [], char * const []);
#endif
int execvp(const char *, char * const []);
unsigned int sleep(unsigned int);
#ifdef __ia16__
int usleep(useconds_t);
#endif
pid_t getpid(void);
pid_t getppid(void);
uid_t getuid(void);
gid_t getgid(void);
uid_t geteuid(void);
gid_t getegid(void);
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
