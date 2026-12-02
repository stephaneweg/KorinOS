/* essai A : le verrou de malloc tourne un moment avant de ceder le processeur */
#include <sched.h>
#include <stddef.h>
struct _reent;
static int word; static __thread char me; static void *owner; static int depth;
void __malloc_lock(struct _reent *r) {
	(void)r;
	if (__atomic_load_n(&owner, __ATOMIC_RELAXED) == &me) { depth++; return; }
	unsigned n = 0;
	while (__atomic_load_n(&word, __ATOMIC_RELAXED) || __atomic_exchange_n(&word, 1, __ATOMIC_ACQUIRE))
		if (++n < 2000) __builtin_ia32_pause(); else sched_yield();
	__atomic_store_n(&owner, &me, __ATOMIC_RELAXED); depth = 1;
}
void __malloc_unlock(struct _reent *r) {
	(void)r;
	if (--depth == 0) { __atomic_store_n(&owner, NULL, __ATOMIC_RELAXED); __atomic_store_n(&word, 0, __ATOMIC_RELEASE); }
}
