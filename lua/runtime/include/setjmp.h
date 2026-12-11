#ifndef VELDA_SETJMP_H
#define VELDA_SETJMP_H

typedef int jmp_buf[1];
static inline int setjmp(jmp_buf env) { (void)env; return 0; }
static inline _Noreturn void longjmp(jmp_buf env, int val) { (void)env; (void)val; __builtin_trap(); }

#endif
