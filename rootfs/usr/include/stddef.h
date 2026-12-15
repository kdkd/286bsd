#ifdef __ia16__
#include_next <stddef.h>
#else
#ifndef _STDDEF_H_
#define _STDDEF_H_

/* The native compiler already recognizes size_t as a 16-bit word. */
typedef int ptrdiff_t;
typedef int wchar_t;

#ifndef NULL
#define NULL 0
#endif

#endif
#endif
