/* sc.h : l'appel système des programmes d'essai de l'initrd, sans bibliothèque, pour le PC
 * (syscall : rax = numéro, rdi rsi rdx r10 r8 r9) et pour le Pi (svc 0 : x8 = numéro, x0..x5),
 * les mêmes programmes servant aux deux noyaux en C (docs/etude/NOYAU-PI-C.md). */
#ifndef INITRD_SC_H
#define INITRD_SC_H
#include <stdint.h>

static inline int64_t korin_syscall(uint64_t n, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e,
				    uint64_t f)
{
#if defined(__aarch64__)
	register uint64_t x8 __asm__("x8") = n;
	register uint64_t x0 __asm__("x0") = a;
	register uint64_t x1 __asm__("x1") = b;
	register uint64_t x2 __asm__("x2") = c;
	register uint64_t x3 __asm__("x3") = d;
	register uint64_t x4 __asm__("x4") = e;
	register uint64_t x5 __asm__("x5") = f;
	__asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory");
	return (int64_t)x0;
#else
	register uint64_t r10 __asm__("r10") = d;
	register uint64_t r8 __asm__("r8") = e;
	register uint64_t r9 __asm__("r9") = f;
	int64_t ret;
	__asm__ volatile("syscall"
			 : "=a"(ret)
			 : "a"(n), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9)
			 : "rcx", "r11", "memory");
	return ret;
#endif
}

/* le point d'entrée : sur x86-64, la pile n'est pas alignée comme après un call */
#if defined(__x86_64__)
#define ENTRY_ATTR __attribute__((force_align_arg_pointer, noreturn))
#else
#define ENTRY_ATTR __attribute__((noreturn))
#endif

#endif
