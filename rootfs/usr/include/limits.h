#ifndef _LIMITS_H_
#define _LIMITS_H_

#define CHAR_BIT 8
#define UCHAR_MAX 255
#define SHRT_MIN (-32767 - 1)
#define SHRT_MAX 32767
#define INT_MIN (-32767 - 1)
#define INT_MAX 32767
#define MB_LEN_MAX 1

#ifdef __ia16__
#define SCHAR_MIN (-128)
#define SCHAR_MAX 127
#define USHRT_MAX 65535U
#define UINT_MAX 65535U
#define LONG_MIN (-__LONG_MAX__ - 1L)
#define LONG_MAX __LONG_MAX__
#define ULONG_MAX (__LONG_MAX__ * 2UL + 1UL)
#define LLONG_MIN (-__LONG_LONG_MAX__ - 1LL)
#define LLONG_MAX __LONG_LONG_MAX__
#define ULLONG_MAX (__LONG_LONG_MAX__ * 2ULL + 1ULL)
#if defined(__CHAR_UNSIGNED__)
#define CHAR_MIN 0
#define CHAR_MAX UCHAR_MAX
#else
#define CHAR_MIN SCHAR_MIN
#define CHAR_MAX SCHAR_MAX
#endif
#else
#define USHRT_MAX 65535
#define UINT_MAX 65535
#define CHAR_MIN 0
#define CHAR_MAX UCHAR_MAX
#endif

#endif
