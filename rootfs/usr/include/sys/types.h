#ifndef _SYS_TYPES_H_
#define _SYS_TYPES_H_
typedef unsigned int size_t;
typedef int ssize_t;
#ifdef __ia16__
typedef long off_t;
#else
typedef int off_t;
#endif
typedef int pid_t;
typedef unsigned int uid_t;
typedef unsigned int gid_t;
typedef unsigned int mode_t;
#ifdef __ia16__
typedef unsigned char u_char;
typedef unsigned short u_short;
typedef unsigned int u_int;
typedef unsigned long u_long;
typedef unsigned long useconds_t;
#endif
#endif
