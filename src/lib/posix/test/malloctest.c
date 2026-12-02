/*
 * malloctest -- la reserve par thread de malloc_cache.c : contenu des blocs (melange malloc, calloc, realloc,
 * memalign ; blocs rendus par un autre thread que le leur), memoire rendue par les threads qui finissent, fork,
 * epuisement ; puis le banc (un malloc + free, 1 a 8 threads).
 */
#include <errno.h>
#include <malloc.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int fails;
static void check (const char *what, int ok) { printf ("%s  %s\n", ok ? "PASS" : "FAIL", what); if (!ok) fails++; fflush (stdout); }

/* ---- des blocs marques, echanges entre threads ---- */
#define SHARED 4096
static void *shared[SHARED];		/* (chaque case : un bloc dont l'entete dit sa taille et son motif) */
struct head { uint32_t size, seed; };
static int corrupt;

static void fill (void *p, uint32_t n, uint32_t seed)
{
	struct head *h = p; h->size = n; h->seed = seed;
	for (uint32_t i = sizeof *h; i < n; i++) ((unsigned char *) p)[i] = (unsigned char) (seed + i);
}
static void verify (void *p)
{
	struct head *h = p;
	for (uint32_t i = sizeof *h; i < h->size; i++)
		if (((unsigned char *) p)[i] != (unsigned char) (h->seed + i)) { __atomic_add_fetch (&corrupt, 1, __ATOMIC_RELAXED); return; }
}
static void *churn (void *arg)
{
	unsigned x = (unsigned) (uintptr_t) arg * 2654435761u + 1;
	for (int i = 0; i < 200000; i++)
	{
		x ^= x << 13; x ^= x >> 17; x ^= x << 5;
		uint32_t n = 8 + (x >> 8) % ((x & 63) == 0 ? 20000 : 1100);
		void *p;
		switch (x & 7)
		{
		case 0:
			p = calloc (1, n);
			for (uint32_t k = 0; p && k < n; k++) if (((char *) p)[k]) { __atomic_add_fetch (&corrupt, 1, __ATOMIC_RELAXED); break; }
			break;
		case 1: p = memalign (64, n); if ((uintptr_t) p & 63) __atomic_add_fetch (&corrupt, 1, __ATOMIC_RELAXED); break;
		default: p = malloc (n); if ((uintptr_t) p & 15) __atomic_add_fetch (&corrupt, 1, __ATOMIC_RELAXED); break;
		}
		if (!p) { __atomic_add_fetch (&corrupt, 1, __ATOMIC_RELAXED); continue; }
		fill (p, n, x);
		void *old = __atomic_exchange_n (&shared[(x >> 3) % SHARED], p, __ATOMIC_ACQ_REL);
		if (!old) continue;
		verify (old);
		if ((x & 0x700) == 0)
		{
			uint32_t was = ((struct head *) old)->size, seed = ((struct head *) old)->seed, m = 8 + (x >> 20) % 3000;
			old = realloc (old, m);
			((struct head *) old)->size = was < m ? was : m; ((struct head *) old)->seed = seed;
			verify (old);
		}
		free (old);
	}
	return 0;
}

static void *brief (void *arg)
{
	void *p[400];
	for (int i = 0; i < 400; i++) p[i] = malloc (16 + i % 60 * 16);
	for (int i = 0; i < 400; i++) free (p[i]);
	return arg;
}

static double now (void) { struct timespec t; clock_gettime (CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static long counter;
static void *locked (void *arg) { for (int i = 0; i < 200000; i++) { pthread_mutex_lock (&mx); counter++; pthread_mutex_unlock (&mx); } return arg; }

int main (void)
{
	pthread_t t[16];
	for (int i = 0; i < 12; i++) pthread_create (&t[i], 0, churn, (void *) (uintptr_t) i);
	for (int i = 0; i < 12; i++) pthread_join (t[i], 0);
	for (int i = 0; i < SHARED; i++) if (shared[i]) { verify (shared[i]); free (shared[i]); shared[i] = 0; }
	check ("12 threads, blocs echanges : contenus et alignements", corrupt == 0);

	for (int i = 0; i < 50; i++) { pthread_create (&t[0], 0, brief, 0); pthread_join (t[0], 0); }
	char *before = sbrk (0);
	for (int i = 0; i < 1000; i++) { pthread_create (&t[0], 0, brief, 0); pthread_join (t[0], 0); }
	char *after = sbrk (0);
	printf ("      le tas a grandi de %ld Ko en 1000 threads\n", (long) (after - before) / 1024);
	check ("la reserve d'un thread qui finit revient au tas", after < before + 1024 * 1024);

	errno = 0;
	void *big = malloc ((size_t) 1 << 46);
	check ("un malloc impossible : 0", big == 0);
	check ("calloc qui deborde : 0", calloc ((size_t) -1 / 2, 4) == 0);
	void *z = malloc (0); check ("malloc (0) : un bloc", z != 0); free (z); free (0);

	for (int i = 0; i < 8; i++) pthread_create (&t[i], 0, locked, 0);
	for (int i = 0; i < 8; i++) pthread_join (t[i], 0);
	check ("mutex : 8 threads, 1 600 000 prises", counter == 1600000);

	for (int i = 0; i < 4; i++) pthread_create (&t[i], 0, churn, (void *) (uintptr_t) (100 + i));
	int forks = 0;
	for (int i = 0; i < 20; i++)
	{
		pid_t p = fork ();
		if (p == 0) { void *q[200]; for (int k = 0; k < 200; k++) q[k] = malloc (k * 7); for (int k = 0; k < 200; k++) free (q[k]); _exit (0); }
		int st = 1;
		if (p > 0 && waitpid (p, &st, 0) == p && st == 0) forks++;
	}
	for (int i = 0; i < 4; i++) pthread_join (t[i], 0);
	check ("20 fork pendant que 4 threads allouent", forks == 20);
	check ("contenus apres les fork", corrupt == 0);

	for (int n = 1; n <= 8; n *= 2)
	{
		double a = now ();
		for (int i = 0; i < n; i++) pthread_create (&t[i], 0, churn, (void *) (uintptr_t) i);
		for (int i = 0; i < n; i++) pthread_join (t[i], 0);
		printf ("      %d thread(s), melange avec verification : %.0f ms\n", n, (now () - a) * 1000);
	}
	printf ("malloctest : %d echec(s)\n", fails);
	return fails != 0;
}
