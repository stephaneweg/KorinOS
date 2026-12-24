/*
 * malloc_cache.c -- une reserve de petits blocs par thread devant le malloc de newlib (libposix, docs/POSIX.md,
 * « La reserve par thread »).
 *
 * newlib a un seul tas sous un seul verrou : des que deux threads allouaient, chaque malloc + free coutait dix fois
 * plus (47 ns seul, 500 a deux, 3,8 us a huit sur le PC), et un programme a plusieurs threads (WebKit, .NET, Qt)
 * passait son temps a s'attendre. Chaque thread garde ici des blocs libres de 1 Ko au plus, ranges par tailles de
 * 16 octets : le cas courant (malloc puis free du meme ordre de taille) ne prend plus de verrou. La reserve se
 * remplit et se vide par lots, sous une seule prise du verrou, est plafonnee, et revient au tas quand le thread
 * finit.
 *
 * Les blocs sont des blocs ordinaires de newlib : realloc, memalign, _malloc_r / _free_r (stdio, le C de newlib) se
 * melangent librement avec ceux-ci. Un programme qui apporte son propre malloc garde le sien (ce fichier n'est
 * alors pas tire de la bibliotheque). Un thread sans bloc de thread (pointeur de thread nul) passe tout droit.
 *
 * Copyright (c) 2026 Stéphane Wegener. MIT licence.
 */
#include <errno.h>
#include <malloc.h>
#include <reent.h>
#include <stdlib.h>
#include <string.h>
#include "posix_internal.h"

#define STEP		16
#define CLASSES		65		/* (blocs de 16 a 1024 octets ; la classe 0 ne sert pas) */
#define SMALL_MAX	((CLASSES - 1) * STEP)
#define CLASS_BYTES	16384		/* gardes par classe, au plus */
#define CLASS_BLOCKS	128
#define TOTAL_BYTES	(512 * 1024)	/* gardes par thread, au plus */

struct bin { void *head; unsigned count; };
static __thread struct
{
	struct bin bin[CLASSES];
	size_t bytes;
	int dead;			/* (le thread finit : plus rien n'est garde) */
} cache;

static inline unsigned limit_of (unsigned c)
{
	unsigned n = CLASS_BYTES / (c * STEP);
	return n > CLASS_BLOCKS ? CLASS_BLOCKS : n;
}

static inline void push (unsigned c, void *p)
{
	*(void **) p = cache.bin[c].head;
	cache.bin[c].head = p;
	cache.bin[c].count++;
	cache.bytes += c * STEP;
}

static inline void *pop (unsigned c)
{
	void *p = cache.bin[c].head;
	cache.bin[c].head = *(void **) p;
	cache.bin[c].count--;
	cache.bytes -= c * STEP;
	return p;
}

/* rend au tas les blocs d'une classe au-dela de keep, sous une seule prise du verrou */
static void drain (unsigned c, unsigned keep)
{
	if (cache.bin[c].count <= keep)
		return;
	struct _reent *r = _REENT;
	__malloc_lock (r);
	while (cache.bin[c].count > keep)
		_free_r (r, pop (c));
	__malloc_unlock (r);
}

static void drain_all (void)
{
	struct _reent *r = _REENT;
	__malloc_lock (r);
	for (unsigned c = 1; c < CLASSES; c++)
		while (cache.bin[c].head != 0)
			_free_r (r, pop (c));
	__malloc_unlock (r);
}

/* la fin d'un thread (pthread.c, apres les destructeurs de ses cles) */
void __posix_malloc_cache_exit (void)
{
	if (__posix_tp () == 0)
		return;
	drain_all ();
	cache.dead = 1;
}

/* la classe est vide : un lot de blocs sous une seule prise du verrou, le premier pour l'appelant */
static void *refill (unsigned c)
{
	struct _reent *r = _REENT;
	unsigned want = c <= 16 ? 8 : 4;	/* (jusqu'a 256 octets : par 8) */
	__malloc_lock (r);
	void *p = _malloc_r (r, c * STEP);
	if (p != 0 && !cache.dead)
		for (unsigned i = 1; i < want && cache.bin[c].count < limit_of (c) && cache.bytes < TOTAL_BYTES; i++)
		{
			int e = errno;
			void *q = _malloc_r (r, c * STEP);
			if (q == 0)
			{
				errno = e;
				break;
			}
			push (c, q);
		}
	__malloc_unlock (r);
	return p;
}

void *malloc (size_t n)
{
	if (__posix_tp () != 0)
	{
		if (n <= SMALL_MAX)
		{
			unsigned c = n ? (unsigned) ((n + STEP - 1) / STEP) : 1;
			if (cache.bin[c].head != 0)
				return pop (c);
			void *p = refill (c);
			if (p != 0)
				return p;
		}
		else
		{
			int e = errno;
			void *p = _malloc_r (_REENT, n);
			if (p != 0)
				return p;
			errno = e;
		}
		drain_all ();		/* (plus de memoire : la reserve d'abord rendue, puis un dernier essai) */
	}
	return _malloc_r (_REENT, n);
}

void free (void *p)
{
	if (p == 0)
		return;
	if (__posix_tp () != 0 && !cache.dead)
	{
		size_t c = malloc_usable_size (p) / STEP;	/* (le bloc tient au moins c * 16) */
		if (c > 0 && c < CLASSES)
		{
			if (cache.bin[c].count >= limit_of ((unsigned) c))
				drain ((unsigned) c, limit_of ((unsigned) c) / 2);
			if (cache.bytes < TOTAL_BYTES)
			{
				push ((unsigned) c, p);
				return;
			}
		}
	}
	_free_r (_REENT, p);
}

void *calloc (size_t count, size_t size)
{
	size_t n;
	if (__builtin_mul_overflow (count, size, &n) || n > SMALL_MAX)
		return _calloc_r (_REENT, count, size);	/* (newlib : le debordement, les pages deja nulles) */
	void *p = malloc (n);
	if (p != 0)
		memset (p, 0, n);
	return p;
}
