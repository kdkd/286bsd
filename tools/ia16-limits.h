#ifndef _LIMITS_H_
#define _LIMITS_H_

#include <sys/syslimits.h>

#define CHAR_BIT __CHAR_BIT__
#define SCHAR_MIN (-SCHAR_MAX - 1)
#define SCHAR_MAX __SCHAR_MAX__
#define UCHAR_MAX (2 * SCHAR_MAX + 1)
#ifdef __CHAR_UNSIGNED__
#define CHAR_MIN 0
#define CHAR_MAX UCHAR_MAX
#else
#define CHAR_MIN SCHAR_MIN
#define CHAR_MAX SCHAR_MAX
#endif
#define MB_LEN_MAX 1
#define SHRT_MIN (-SHRT_MAX - 1)
#define SHRT_MAX __SHRT_MAX__
#define USHRT_MAX (2U * SHRT_MAX + 1U)
#define INT_MIN (-INT_MAX - 1)
#define INT_MAX __INT_MAX__
#define SSIZE_MAX INT_MAX
#define IOV_MAX 1024
#define UINT_MAX (2U * INT_MAX + 1U)
#define LONG_MIN (-LONG_MAX - 1L)
#define LONG_MAX __LONG_MAX__
#define ULONG_MAX (2UL * LONG_MAX + 1UL)
#if !defined(__STRICT_ANSI__) || __STDC_VERSION__ >= 199901L
#define LLONG_MIN (-LLONG_MAX - 1LL)
#define LLONG_MAX __LONG_LONG_MAX__
#define ULLONG_MAX (2ULL * LLONG_MAX + 1ULL)
#endif

#endif
