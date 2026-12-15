#ifndef _SYS_RESOURCE_H_
#define _SYS_RESOURCE_H_

typedef unsigned long fixpt_t;

struct loadavg {
    fixpt_t ldavg[3];
    long fscale;
};

#endif
