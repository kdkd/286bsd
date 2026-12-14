#ifndef _ASSERT_H_
#define _ASSERT_H_

#ifdef __cplusplus
extern "C" {
#endif
void __ia16_assert(const char *, const char *, const char *, unsigned)
    __attribute__((__noreturn__));
#ifdef __cplusplus
}
#endif

#endif

#undef assert
#ifdef NDEBUG
#define assert(expression) ((void)0)
#else
#define assert(expression) ((expression) ? (void)0 : \
    __ia16_assert(#expression, __func__, __FILE__, __LINE__))
#endif
