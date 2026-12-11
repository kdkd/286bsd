#ifndef BSD286_IA16_SETJMP_H
#define BSD286_IA16_SETJMP_H

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned short jmp_buf[7];

int setjmp(jmp_buf env) __attribute__((returns_twice));
void longjmp(jmp_buf env, int value) __attribute__((noreturn));
#define setjmp(env) (setjmp)(env)

#ifdef __cplusplus
}
#endif

#endif
