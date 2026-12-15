#ifndef _286BSD_SYS_SYSCTL_H_
#define _286BSD_SYS_SYSCTL_H_

#include <stddef.h>

#define CTL_KERN 1
#define CTL_VM 2
#define CTL_HW 6

#define KERN_OSTYPE 1
#define KERN_OSRELEASE 2
#define KERN_VERSION 4
#define KERN_HOSTNAME 10

#define VM_LOADAVG 2

#define HW_MACHINE 1
#define HW_MODEL 2
#define HW_NCPU 3
#define HW_PHYSMEM 5
#define HW_MACHINE_ARCH 11

int sysctl(const int *, unsigned int, void *, size_t *, const void *, size_t);
int sysctlbyname(const char *, void *, size_t *, const void *, size_t);
int sysctlnametomib(const char *, int *, size_t *);

#endif
