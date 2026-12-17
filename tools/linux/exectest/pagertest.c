/* pagertest.c -- le pager de liblinux (src/lib/linux/pager.c, LINUX_PAGER=1) : 8 Mo de données en lecture seule
 * (pagerdata.S, un segment à part de plus de 1 Mo : laissé au pager), lues par quatre threads, écrites par write()
 * avant d'être touchées (EFAULT repris), rendues par madvise (MADV_DONTNEED) puis relues ; une écriture dans ces
 * données arrive au gestionnaire de SIGSEGV du programme (une vraie faute, pas celle du pager). Sous Linux comme
 * sous l'hôte, sans le pager aussi : « pagertest : RÉUSSI ». */
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define N (8u << 20)
extern const unsigned char pager_ro[N];

static unsigned char pat (uint32_t i) { return (unsigned char) (i * 7u + (i >> 12) + 1u); }

static int fails;
static void fail (const char *what) { printf ("pagertest : ÉCHEC : %s\n", what); fails++; }

/* chaque thread : une tranche, dans un ordre à lui (en arrière pour les impairs) */
static void *reader (void *arg)
{
	long t = (long) arg;
	uint32_t lo = (uint32_t) t * (N / 4), hi = lo + N / 4;
	long bad = 0;
	if (t & 1)
		for (uint32_t i = hi; i-- > lo;)
			bad += pager_ro[i] != pat (i);
	else
		for (uint32_t i = lo; i < hi; i += 1)
			bad += pager_ro[i] != pat (i);
	return (void *) bad;
}

/* la vraie faute : notée, la page rendue inscriptible (mprotect du programme sur une page du pager), l'écriture
   refaite au retour */
static volatile int got_segv;
static unsigned char *target;
static void on_segv (int s)
{
	got_segv = s;
	mprotect ((void *) ((uintptr_t) target & ~(uintptr_t) 4095), 4096, PROT_READ | PROT_WRITE);
}

int main (void)
{
	/* 1. write () depuis une zone jamais touchée (le noyau rendrait EFAULT : le pager la charge, l'appel est refait) */
	const char *tmp = "/tmp/pagertest.bin";
	int fd = open (tmp, O_RDWR | O_CREAT | O_TRUNC, 0600);
	const uint32_t off = 6u << 20, len = 1u << 20;
	if (fd < 0 || write (fd, pager_ro + off, len) != (ssize_t) len)
		fail ("write depuis une zone pas encore lue");
	else
	{
		static unsigned char back[1u << 20];
		if (pread (fd, back, len, 0) != (ssize_t) len)
			fail ("relecture du fichier");
		for (uint32_t i = 0; i < len; i++)
			if (back[i] != pat (off + i))
			{
				fail ("contenu écrit");
				break;
			}
	}
	if (fd >= 0)
		close (fd), unlink (tmp);

	/* 2. quatre threads */
	pthread_t th[4];
	long bad = 0;
	for (long t = 0; t < 4; t++)
		pthread_create (&th[t], 0, reader, (void *) t);
	for (int t = 0; t < 4; t++)
	{
		void *r;
		pthread_join (th[t], &r);
		bad += (long) r;
	}
	if (bad)
		fail ("lecture par quatre threads");

	/* 3. MADV_DONTNEED sur 2 Mo au milieu, puis relu (comme une projection privée de fichier sous Linux) */
	uintptr_t a = ((uintptr_t) pager_ro + (2u << 20) + 4095) & ~(uintptr_t) 4095;
	if (madvise ((void *) a, 2u << 20, MADV_DONTNEED) != 0)
		fail ("madvise");
	for (uint32_t i = 0; i < N; i++)
		if (pager_ro[i] != pat (i))
		{
			fail ("relecture après MADV_DONTNEED");
			break;
		}

	/* 4. une écriture dans des données en lecture seule : au gestionnaire du programme (avec le pager seulement : sans
	   lui, le noyau commun copie une page projetée en privé à l'écriture sans regarder les droits, mm_fault) */
	if (!getenv ("LINUX_PAGER"))
		goto end;
	signal (SIGSEGV, on_segv);
	target = (unsigned char *) pager_ro + (7u << 20) + 123;
	*(volatile unsigned char *) target = 1;
	if (got_segv != SIGSEGV)
		fail ("la vraie faute n'est pas arrivée au programme");
	else if (*(volatile unsigned char *) target != 1 || target[1] != pat ((7u << 20) + 124))
		fail ("l'écriture après mprotect");
end:

	if (!fails)
		printf ("pagertest : RÉUSSI\n");
	return fails ? 1 : 0;
}
