/* mediakit : les appels systeme d'ARMPI et AppKit (docs/ABI.md, src/inc/syscalls.inc) */
#ifndef MK_SYS_H
#define MK_SYS_H
#include <stddef.h>
#include <stdint.h>

#define MK_SYS_EXIT		0x10
#define MK_SYS_VM_MAP		0x06
#define MK_SYS_VM_UNMAP		0x07
#define MK_SYS_SLEEP		0x17
#define MK_SYS_YIELD		0x18
#define MK_SYS_LIB_OPEN		0x64
#define MK_SYS_PRINT		0x60
/* fichiers : servis par AppKit (file_sys, rang 13 de sa table) */
#define MK_SYS_OPEN		0x80
#define MK_SYS_READ		0x81
#define MK_SYS_SEEK		0x83
#define MK_SYS_CLOSE		0x84
#define MK_O_READ		1

#if defined(__aarch64__)
static inline long mk_svc(long n, long a, long b, long c, long d)
{
	register long x0 __asm__("x0") = a;
	register long x1 __asm__("x1") = b;
	register long x2 __asm__("x2") = c;
	register long x3 __asm__("x3") = d;
	register long x8 __asm__("x8") = n;
	__asm__ volatile("svc 0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) : "r"(x8) : "memory", "cc");
	return x0;
}
/* (six arguments : THREAD_CREATE_EX, mk_thread.c) */
static inline long mk_svc6(long n, long a, long b, long c, long d, long e, long f)
{
	register long x0 __asm__("x0") = a;
	register long x1 __asm__("x1") = b;
	register long x2 __asm__("x2") = c;
	register long x3 __asm__("x3") = d;
	register long x4 __asm__("x4") = e;
	register long x5 __asm__("x5") = f;
	register long x8 __asm__("x8") = n;
	__asm__ volatile("svc 0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3), "+r"(x4), "+r"(x5) : "r"(x8) : "memory", "cc");
	return x0;
}
#elif defined(__x86_64__)
/* Korin PC : syscall, numero dans rax, arguments rdi rsi rdx r10 (src/kits/common/korin_kit.h) */
static inline long mk_svc(long n, long a, long b, long c, long d)
{
	register long r10 __asm__("r10") = d;
	long r;
	__asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c), "r"(r10) : "rcx", "r11", "memory", "cc");
	return r;
}
/* (six arguments : THREAD_CREATE_EX, mk_thread.c) */
static inline long mk_svc6(long n, long a, long b, long c, long d, long e, long f)
{
	register long r10 __asm__("r10") = d;
	register long r8 __asm__("r8") = e;
	register long r9 __asm__("r9") = f;
	long r;
	__asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9)
			 : "rcx", "r11", "memory", "cc");
	return r;
}
#else
#error "mediakit : architecture non prise en charge"
#endif
#define MK_SYS_CLOCK_GET	0x1B		/* (3 : frequence du compteur lisible en mode utilisateur, PC) */
#define MK_SYS_TIME_MS		0x19

static inline long mk_vm_map(size_t n) { return mk_svc(MK_SYS_VM_MAP, 0, (long)n, 3, 0); }
static inline void mk_vm_unmap(void *p, size_t n) { mk_svc(MK_SYS_VM_UNMAP, (long)p, (long)n, 0, 0); }
static inline void mk_yield(void) { mk_svc(MK_SYS_YIELD, 0, 0, 0, 0); }
static inline void mk_exit(int c) { for (;;) mk_svc(MK_SYS_EXIT, c, 0, 0, 0); }

long mk_fsys(long n, long a, long b, long c);	/* file_sys d'AppKit */
void mk_log(const char *s);			/* une ligne sur la sortie standard */
#endif
