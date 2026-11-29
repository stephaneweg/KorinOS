/* mediakit : les threads du kit (pthread), sur les threads et les futex du noyau (src/inc/syscalls.inc)
 *
 * Ce que FFmpeg demande pour décoder sur plusieurs cœurs (images en parallèle pour H.264, HEVC, VP9 ;
 * tranches ; swscale par bandes) : create, join, self, setname_np, once, mutex (normal), conditions,
 * sysconf (_SC_NPROCESSORS_ONLN). Le kit n'a pas de libc (mk_libc.c) : rien de libposix, les types
 * sont ceux des en-têtes de la chaîne (sys/_pthreadtypes.h, les mêmes que libposix), leur sens est
 * le nôtre :
 *   mutex : __lock 0 libre, 1 pris, 2 pris et attendu (le mot du futex) ;
 *   condition : __seq, compteur de signaux (le mot du futex) ; réveils parasites permis ;
 *   once : __state 0 pas fait, 1 en cours, 2 fait.
 * Un thread du kit a sa pile (VM_MAP, peuplée à la demande) et garde le registre de thread de
 * l'appelant (Pi : TPIDR_EL0 ; PC : -1, la base de FS que le noyau recopie) : il ne touche qu'au kit.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <unistd.h>
#include "mk_sys.h"

#define SYS_THREAD_EXIT		0x21
#define SYS_FUTEX_WAIT		0x22
#define SYS_FUTEX_WAKE		0x23
#define SYS_THREAD_CREATE_EX	0x24
#define SYS_THREAD_JOIN		0x25
#define SYS_THREAD_SELF		0x26
#define SYS_THREAD_SET_NAME	0x28
#define SYS_SYSINFO		0x62
#define THREAD_PRIO_NORMAL	0

#define MK_TSTACK	(2u << 20)		/* pile d'un thread (FFmpeg, comme les décodeurs) */

struct mk_thread {
	void *(*fn)(void *);
	void *arg, *ret;
	long tid;
	void *stack;
	size_t size;
	char name[16];
};

static __attribute__((noreturn, used)) void mk_thread_entry(struct mk_thread *t)
{
	t->ret = t->fn(t->arg);
	for (;;)
		mk_svc6(SYS_THREAD_EXIT, 0, 0, 0, 0, 0, 0);
}

int pthread_create(pthread_t *out, const pthread_attr_t *attr, void *(*fn)(void *), void *arg)
{
	if (!fn || !out) return EINVAL;
	struct mk_thread *t = calloc(1, sizeof *t);
	if (!t) return EAGAIN;
	t->fn = fn;
	t->arg = arg;
	t->size = attr && attr->__stacksize > MK_TSTACK ? (attr->__stacksize + 4095) & ~(size_t)4095 : MK_TSTACK;
	long p = mk_vm_map(t->size);
	if (p < 0) { free(t); return EAGAIN; }
	t->stack = (void *)p;
	strcpy(t->name, "mediakit");
	long tls;
#if defined(__aarch64__)
	__asm__ volatile("mrs %0, tpidr_el0" : "=r"(tls));
#else
	tls = -1;				/* (PC : la base de FS de l'appelant, par le noyau) */
#endif
	long top = (p + (long)t->size - 64) & ~15L;
	long tid = mk_svc6(SYS_THREAD_CREATE_EX, (long)mk_thread_entry, top, (long)t, tls, THREAD_PRIO_NORMAL,
			   (long)t->name);
	if (tid < 0) {
		mk_vm_unmap(t->stack, t->size);
		free(t);
		return EAGAIN;
	}
	t->tid = tid;
	*out = (pthread_t)t;
	return 0;
}

int pthread_join(pthread_t th, void **ret)
{
	struct mk_thread *t = (struct mk_thread *)th;
	if (!t) return ESRCH;
	mk_svc6(SYS_THREAD_JOIN, t->tid, 0, 0, 0, 0, 0);
	if (ret) *ret = t->ret;
	mk_vm_unmap(t->stack, t->size);
	free(t);
	return 0;
}

/* (le tid du noyau : pthread_self ne sert à FFmpeg qu'à nommer le thread) */
pthread_t pthread_self(void) { return (pthread_t)mk_svc6(SYS_THREAD_SELF, 0, 0, 0, 0, 0, 0); }
int pthread_equal(pthread_t a, pthread_t b) { return a == b; }

int pthread_setname_np(pthread_t th, const char *name)
{
	(void)th;				/* (toujours soi : ff_thread_setname) */
	char n[16];
	size_t i;
	for (i = 0; i < sizeof n - 1 && name && name[i]; i++) n[i] = name[i];
	n[i] = 0;
	mk_svc6(SYS_THREAD_SET_NAME, 0, (long)n, 0, 0, 0, 0);
	return 0;
}

int pthread_attr_init(pthread_attr_t *a) { memset(a, 0, sizeof *a); a->__flags = 1; return 0; }
int pthread_attr_destroy(pthread_attr_t *a) { (void)a; return 0; }
int pthread_attr_setstacksize(pthread_attr_t *a, size_t n) { a->__stacksize = n; return 0; }

/* ---- verrous ---------------------------------------------------------------------------- */

static void futex_wait(volatile unsigned *w, unsigned v) { mk_svc6(SYS_FUTEX_WAIT, (long)w, v, 0, 0, 0, 0); }
static void futex_wake(volatile unsigned *w, long n) { mk_svc6(SYS_FUTEX_WAKE, (long)w, n, 0, 0, 0, 0); }

int pthread_mutex_init(pthread_mutex_t *m, const pthread_mutexattr_t *a)
{
	(void)a;
	memset(m, 0, sizeof *m);
	return 0;
}
int pthread_mutex_destroy(pthread_mutex_t *m) { (void)m; return 0; }

int pthread_mutex_lock(pthread_mutex_t *m)
{
	unsigned z = 0;
	if (__atomic_compare_exchange_n(&m->__lock, &z, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
		return 0;
	/* (quelques tours avant de dormir : les sections de FFmpeg sont courtes) */
	for (int i = 0; i < 64; i++) {
		z = 0;
		if (__atomic_load_n(&m->__lock, __ATOMIC_RELAXED) == 0 &&
		    __atomic_compare_exchange_n(&m->__lock, &z, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
			return 0;
#if defined(__x86_64__)
		__asm__ volatile("pause");
#else
		__asm__ volatile("yield");
#endif
	}
	while (__atomic_exchange_n(&m->__lock, 2, __ATOMIC_ACQUIRE))
		futex_wait(&m->__lock, 2);
	return 0;
}

int pthread_mutex_trylock(pthread_mutex_t *m)
{
	unsigned z = 0;
	return __atomic_compare_exchange_n(&m->__lock, &z, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED) ? 0 : EBUSY;
}

int pthread_mutex_unlock(pthread_mutex_t *m)
{
	if (__atomic_exchange_n(&m->__lock, 0, __ATOMIC_RELEASE) == 2)
		futex_wake(&m->__lock, 1);
	return 0;
}

int pthread_mutexattr_init(pthread_mutexattr_t *a) { memset(a, 0, sizeof *a); return 0; }
int pthread_mutexattr_destroy(pthread_mutexattr_t *a) { (void)a; return 0; }
int pthread_mutexattr_settype(pthread_mutexattr_t *a, int t) { a->__type = t; return 0; }

/* ---- conditions --------------------------------------------------------------------------- */

int pthread_cond_init(pthread_cond_t *c, const pthread_condattr_t *a)
{
	(void)a;
	memset(c, 0, sizeof *c);
	return 0;
}
int pthread_cond_destroy(pthread_cond_t *c) { (void)c; return 0; }

int pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m)
{
	unsigned v = __atomic_load_n(&c->__seq, __ATOMIC_ACQUIRE);	/* avant de rendre le mutex */
	__atomic_add_fetch(&c->__waiters, 1, __ATOMIC_ACQ_REL);
	pthread_mutex_unlock(m);
	futex_wait(&c->__seq, v);
	__atomic_sub_fetch(&c->__waiters, 1, __ATOMIC_ACQ_REL);
	/* repris en « attendu » : celui qui le rendra réveillera les autres dormeurs */
	while (__atomic_exchange_n(&m->__lock, 2, __ATOMIC_ACQUIRE))
		futex_wait(&m->__lock, 2);
	return 0;
}

int pthread_cond_signal(pthread_cond_t *c)
{
	__atomic_add_fetch(&c->__seq, 1, __ATOMIC_ACQ_REL);
	if (__atomic_load_n(&c->__waiters, __ATOMIC_ACQUIRE))
		futex_wake(&c->__seq, 1);
	return 0;
}

int pthread_cond_broadcast(pthread_cond_t *c)
{
	__atomic_add_fetch(&c->__seq, 1, __ATOMIC_ACQ_REL);
	if (__atomic_load_n(&c->__waiters, __ATOMIC_ACQUIRE))
		futex_wake(&c->__seq, 0x7FFFFFFF);
	return 0;
}

/* ---- une seule fois ----------------------------------------------------------------------- */

int pthread_once(pthread_once_t *o, void (*fn)(void))
{
	for (;;) {
		int s = __atomic_load_n(&o->__state, __ATOMIC_ACQUIRE);
		if (s == 2) return 0;
		if (s == 0) {
			int z = 0;
			if (__atomic_compare_exchange_n(&o->__state, &z, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {
				fn();
				__atomic_store_n(&o->__state, 2, __ATOMIC_RELEASE);
				futex_wake((volatile unsigned *)&o->__state, 0x7FFFFFFF);
				return 0;
			}
			continue;
		}
		futex_wait((volatile unsigned *)&o->__state, 1);
	}
}

/* ---- les cœurs ------------------------------------------------------------------------------ */

/* (SYS_SYSINFO : +0 cœurs) le nombre de cœurs du système, au moins 1 */
long mk_cpu_count(void)
{
	static long n;
	if (!n) {
		uint64_t info[10] = { 0 };
		long r = mk_svc6(SYS_SYSINFO, (long)info, 0, 0, 0, 0, 0);
		n = r >= 0 && info[0] > 0 && info[0] < 1024 ? (long)info[0] : 1;
	}
	return n;
}

long sysconf(int name)
{
	if (name == _SC_NPROCESSORS_ONLN || name == _SC_NPROCESSORS_CONF) return mk_cpu_count();
	if (name == _SC_PAGESIZE) return 4096;
	return -1;
}
