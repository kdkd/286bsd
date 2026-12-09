#ifndef _SYS_TIME_H_
#define _SYS_TIME_H_

typedef unsigned long time_t;

struct timeval {
    time_t tv_sec;
    long tv_usec;
};

int gettimeofday(struct timeval *, void *);

struct rtc_time {
    unsigned char second, minute, hour, mday, month, wday, year;
};

/* UTC, with months 1 through 12, Sunday 0, and year relative to 1900. */
int rtcget(struct rtc_time *);
/* Set UTC from YYMMDDHHMM.SS. A clock update in progress returns -2. */
int rtcset(const char *);

#endif
