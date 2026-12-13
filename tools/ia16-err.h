#ifndef _ERR_H_
#define _ERR_H_

#include <stdarg.h>

void warn(const char *, ...);
void warnx(const char *, ...);
void warnc(int, const char *, ...);
void vwarn(const char *, va_list);
void vwarnx(const char *, va_list);
void vwarnc(int, const char *, va_list);
void err(int, const char *, ...) __attribute__((__noreturn__));
void errx(int, const char *, ...) __attribute__((__noreturn__));
void errc(int, int, const char *, ...) __attribute__((__noreturn__));
void verr(int, const char *, va_list) __attribute__((__noreturn__));
void verrx(int, const char *, va_list) __attribute__((__noreturn__));
void verrc(int, int, const char *, va_list) __attribute__((__noreturn__));

#endif
