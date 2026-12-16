#ifndef _UNISTD_H
#define _UNISTD_H

#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

int read(int fd, void *buffer, int count);
int write(int fd, void *buffer, int count);
int close(int fd);
int lseek(int fd, int offset, int origin);
int lseek32(int fd, int *offset, int origin);
int isatty(int fd);
int chdir(char *path);
char *getcwd(char *buffer, int size);
int unlink(char *path);
int fork(void);

extern char *optarg;
extern int opterr;
extern int optind;
extern int optopt;
extern int optreset;

int getopt(int argc, char **argv, char *options);

#endif
