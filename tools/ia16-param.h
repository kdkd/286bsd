#ifndef _SYS_PARAM_H_
#define _SYS_PARAM_H_

#include <limits.h>
#include <sys/types.h>
#include <sys/dirent.h>
#include <sys/endian.h>

#define MAXPATHLEN PATH_MAX
#define MAXHOSTNAMELEN 32
#define NBBY CHAR_BIT
#define NBPW sizeof(int)
#define DEV_BSHIFT 9
#define DEV_BSIZE (1 << DEV_BSHIFT)

#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
#ifndef howmany
#define howmany(x, y) (((x) + ((y) - 1)) / (y))
#endif
#define nitems(a) (sizeof(a) / sizeof((a)[0]))
#define roundup(x, y) (howmany((x), (y)) * (y))
#define rounddown(x, y) (((x) / (y)) * (y))
#define roundup2(x, y) (((x) + ((y) - 1)) & ~((y) - 1))
#define rounddown2(x, y) ((x) & ~((y) - 1))
#define powerof2(x) (((x) & ((x) - 1)) == 0)

#define setbit(a, i) (((unsigned char *)(a))[(i) / NBBY] |= 1U << ((i) % NBBY))
#define clrbit(a, i) (((unsigned char *)(a))[(i) / NBBY] &= ~(1U << ((i) % NBBY)))
#define isset(a, i) (((const unsigned char *)(a))[(i) / NBBY] & (1U << ((i) % NBBY)))
#define isclr(a, i) (!isset((a), (i)))

#endif
