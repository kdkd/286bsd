#ifndef _FCNTL_H_
#define _FCNTL_H_
#define O_RDONLY 0
#define O_WRONLY 0x0001
#define O_RDWR   0x0002
#define O_APPEND 0x0008
#define O_CREAT  0x0200
#define O_TRUNC  0x0400
#define O_EXCL   0x0800
int open(const char *, int, ...);
#endif
