#ifndef _TIME_H_
#define _TIME_H_
#include <sys/time.h>

typedef int clockid_t;
#define CLOCK_MONOTONIC 4

struct timespec {
    time_t tv_sec;
    long tv_nsec;
};

int clock_gettime(clockid_t, struct timespec *);
#endif
