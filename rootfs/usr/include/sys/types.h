#ifndef _SYS_TYPES_H_
#define _SYS_TYPES_H_
typedef unsigned int size_t;
typedef int ssize_t;
typedef int off_t;
typedef int pid_t;
typedef unsigned int uid_t;
typedef unsigned int gid_t;
#ifdef __ia16__
typedef unsigned char u_char;
typedef unsigned short u_short;
typedef unsigned int u_int;
typedef unsigned long u_long;
#endif
#endif
