#ifndef _ERR_H_
#define _ERR_H_

void warn(const char *, ...);
void warnx(const char *, ...);
void err(int, const char *, ...) __attribute__((__noreturn__));
void errx(int, const char *, ...) __attribute__((__noreturn__));

#endif
