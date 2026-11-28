/* ucontext.h -- voir sys/ucontext.h. getcontext, setcontext, makecontext et swapcontext : le PC
 * seulement (x86-64, ucontext.c, depuis le 28/11/2026 : les coroutines de QEMU) ; pas encore sur le Pi. */
#ifndef _UCONTEXT_H
#define _UCONTEXT_H
#include <sys/ucontext.h>

#if defined(__x86_64__)
#ifdef __cplusplus
extern "C" {
#endif
int getcontext (ucontext_t *ucp);
int setcontext (const ucontext_t *ucp);
void makecontext (ucontext_t *ucp, void (*fn) (void), int argc, ...);
int swapcontext (ucontext_t *oucp, const ucontext_t *ucp);
#ifdef __cplusplus
}
#endif
#endif

#endif
