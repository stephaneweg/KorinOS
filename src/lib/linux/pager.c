/* pager.c -- la pagination à la demande des gros segments d'un exécutable de Linux (docs/etude/LINUX-PAGER.md).
 *
 * Claude Code (371 Mo) ne touche qu'un cinquième de son fichier au démarrage ; liblinux le lisait en entier. Avec
 * LINUX_PAGER=1, un segment de plus de 1 Mo est laissé sans droits (PROT_NONE, sans pages) ; la première faute dans
 * un morceau (512 Ko ; LINUX_PAGER_CHUNK=Ko) le lit depuis le fichier, lui donne les droits voulus, et l'instruction
 * est refaite. Le gestionnaire de SIGSEGV passe avant celui du programme (syscall2.c, trampoline) ; une faute hors
 * du pager, ou de nouveau à la même adresse d'un morceau déjà chargé (une vraie faute de droits), va au programme.
 *
 * Les pages sont celles d'un objet de mémoire (memfd_create) projeté deux fois : la vue du programme (à l'adresse
 * du segment, sans droits tant que le morceau n'est pas lu) et celle du pager (inscriptible, ailleurs). Le morceau
 * est lu par la vue du pager, puis la vue du programme reçoit ses droits : un autre thread ne voit jamais un
 * morceau à moitié lu (il faute, et attend le verrou).
 *
 * Ce qui tourne dans le gestionnaire de signal : mprotect, pread (un descripteur à soi : son verrou n'est tenu par
 * personne d'autre), __builtin___clear_cache ; un verrou tournant (sched_yield) entre les threads.
 * Les appels système qui lisent ou écrivent un tampon pas encore chargé rendent EFAULT sans faute : syscall.c
 * appelle lx_pager_efault, qui charge les tampons, puis refait l'appel.
 * LINUX_PAGER_STATS=1 : à la sortie, les morceaux lus et les fautes, sur la sortie d'erreur. */
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "pager.h"

#define PG		4096ull
#define MAX_RANGES	8
#define ST_ABSENT	0
#define ST_LOADED	2

struct range
{
	uint64_t lo, hi;	/* [lo, hi) en mémoire, alignés sur la page */
	uint64_t foff, filesz;	/* le fichier : à partir de foff (lo), filesz octets au plus */
	int fd, exec;
	unsigned char *alias;	/* la vue du pager (inscriptible) */
	size_t nchunks;
	uint8_t *state;		/* par morceau : ST_ABSENT, ST_LOADED */
	uint8_t *prot;		/* par page : les droits voulus (PROT_*) */
};

static struct range s_r[MAX_RANGES];
static int s_n;
static uint64_t s_chunk = 512 << 10;
static volatile int s_lock;
static __thread uintptr_t t_last;	/* la dernière faute servie par ce thread (une seconde au même endroit : pas la nôtre) */
static unsigned long s_loads, s_faults, s_efaults;
static uint64_t s_bytes;

static void lock (void)
{
	while (__atomic_exchange_n (&s_lock, 1, __ATOMIC_ACQUIRE))
		sched_yield ();
}
static void unlock (void) { __atomic_store_n (&s_lock, 0, __ATOMIC_RELEASE); }

static struct range *find (uint64_t p)
{
	for (int i = 0; i < s_n; i++)
		if (p >= s_r[i].lo && p < s_r[i].hi)
			return &s_r[i];
	return 0;
}

static void stats (void)
{
	char l[200];
	int n = snprintf (l, sizeof l, "liblinux : pager : %lu morceau(x) lu(s), %llu Ko, %lu faute(s), %lu EFAULT repris\n",
			  s_loads, (unsigned long long) (s_bytes >> 10), s_faults, s_efaults);
	write (2, l, (size_t) n);
}

/* le pager pour l'exécutable path (size octets) ? LINUX_PAGER=1 : toujours, LINUX_PAGER=0 : jamais ; sinon pour un
   fichier d'au moins 64 Mo (LINUX_PAGER_MIN, en Mo) qui n'est pas déjà gardé en mémoire (épinglé : la projection de
   l'objet est alors plus rapide, rien à lire) */
static int s_on;
int lx_pager_choose (const char *path, long long size)
{
	const char *e = getenv ("LINUX_PAGER");
	if (e && *e)
		s_on = atoi (e) > 0;
	else
	{
		const char *m = getenv ("LINUX_PAGER_MIN");
		long long min = (m && atoll (m) > 0 ? atoll (m) : 64) << 20;
		s_on = size >= min && !file_pinned (path);
	}
	return s_on;
}

int lx_pager_wanted (void)
{
	return s_on;
}

/* les droits des pages [a, b) d'un morceau chargé, par suites de mêmes droits */
static void apply_prot (struct range *r, uint64_t a, uint64_t b)
{
	while (a < b)
	{
		uint8_t p = r->prot[(a - r->lo) / PG];
		uint64_t e = a + PG;
		while (e < b && r->prot[(e - r->lo) / PG] == p)
			e += PG;
		mprotect ((void *) (uintptr_t) a, e - a, p);
		a = e;
	}
}

/* les pages [a, b) (adresses du programme) lues depuis le fichier, par la vue du pager */
static void read_pages (struct range *r, uint64_t a, uint64_t b)
{
	uint64_t off = a - r->lo;
	if (off >= r->filesz)
		return;
	uint64_t n = b - a;
	if (n > r->filesz - off)
		n = r->filesz - off;
	for (uint64_t done = 0; done < n;)
	{
		ssize_t k = pread (r->fd, r->alias + off + done, n - done, (off_t) (r->foff + off + done));
		if (k <= 0)
			break;		/* (une fin de fichier plus tôt que prévu : des zéros, comme le reste) */
		done += (uint64_t) k;
	}
	s_bytes += n;
}

/* le cache d'instructions à jour pour [a, b) (écrit par la vue du pager : les caches de l'ARM sont indexés par
   l'adresse physique, la vue du pager suffit) */
static void sync_code (struct range *r, uint64_t a, uint64_t b)
{
	if (r->exec)
		__builtin___clear_cache ((char *) r->alias + (a - r->lo), (char *) r->alias + (b - r->lo));
}

/* le morceau ci de r : lu par la vue du pager, cache d'instructions à jour, puis les droits voulus dans la vue
   du programme (verrou tenu) */
static void load_chunk (struct range *r, size_t ci)
{
	uint64_t a = r->lo + ci * s_chunk, b = a + s_chunk;
	if (b > r->hi)
		b = r->hi;
	read_pages (r, a, b);
	sync_code (r, a, b);
	apply_prot (r, a, b);
	r->state[ci] = ST_LOADED;
	s_loads++;
}

int lx_pager_add (void *lo_, size_t len, const char *path, uint64_t foff, uint64_t filesz, int prot, int exec)
{
	uint64_t lo = (uint64_t) (uintptr_t) lo_;
	if (s_n >= MAX_RANGES || (lo & (PG - 1)) || (len & (PG - 1)) || !len)
		return -1;
	if (s_n == 0)
	{
		const char *c = getenv ("LINUX_PAGER_CHUNK");
		long k = c ? atol (c) : 0;
		if (k >= 4 && k <= 65536)
			s_chunk = ((uint64_t) k << 10) & ~(PG - 1);
	}
	int fd = open (path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return -1;
	/* l'objet des pages, projeté sans droits à la place du segment, et inscriptible pour le pager */
	int mfd = memfd_create ("linuxhost-pager", 0);
	void *view = MAP_FAILED, *alias = MAP_FAILED;
	if (mfd >= 0 && ftruncate (mfd, (off_t) len) == 0)
	{
		view = mmap (lo_, len, PROT_NONE, MAP_SHARED | MAP_FIXED, mfd, 0);
		if (view != MAP_FAILED)
			alias = mmap (0, len, PROT_READ | PROT_WRITE, MAP_SHARED, mfd, 0);
	}
	if (mfd >= 0)
		close (mfd);
	if (view != lo_ || alias == MAP_FAILED)
	{
		/* (la place de nouveau réservée, comme load_common l'avait faite : le segment sera lu en entier) */
		if (view != MAP_FAILED)
			mmap (lo_, len, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
		if (alias != MAP_FAILED)
			munmap (alias, len);
		close (fd);
		return -1;
	}
	struct range *r = &s_r[s_n];
	memset (r, 0, sizeof *r);
	r->lo = lo;
	r->hi = lo + len;
	r->foff = foff;
	r->filesz = filesz;
	r->fd = fd;
	r->exec = exec;
	r->alias = alias;
	r->nchunks = (len + s_chunk - 1) / s_chunk;
	r->state = calloc (r->nchunks, 1);
	r->prot = malloc (len / PG);
	if (!r->state || !r->prot)
	{
		free (r->state);
		free (r->prot);
		munmap (alias, len);
		mmap (lo_, len, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
		close (fd);
		return -1;
	}
	memset (r->prot, prot, len / PG);
	if (s_n++ == 0)
	{
		lx_pager_signals ();
		if (getenv ("LINUX_PAGER_STATS"))
			atexit (stats);
	}
	return 0;
}

int lx_pager_owns (const void *p)
{
	return s_n && find ((uint64_t) (uintptr_t) p) != 0;
}

int lx_pager_fault (void *p_)
{
	uint64_t p = (uint64_t) (uintptr_t) p_;
	struct range *r = s_n ? find (p) : 0;
	if (!r)
		return 0;
	lock ();
	size_t ci = (p - r->lo) / s_chunk;
	int ours = 1;
	if (r->state[ci] == ST_ABSENT)
		load_chunk (r, ci);
	else if (t_last == (uintptr_t) p)
		ours = 0;	/* (chargé, et de nouveau la même faute : une vraie faute de droits) */
	t_last = ours ? (uintptr_t) p : 0;
	if (ours)
		s_faults++;
	unlock ();
	return ours;
}

int lx_pager_protect (void *a_, size_t n, int prot)
{
	uint64_t a = (uint64_t) (uintptr_t) a_, end = a + ((n + PG - 1) & ~(PG - 1));
	if (!s_n || (a & (PG - 1)))
		return mprotect (a_, n, prot);
	int rc = 0;
	lock ();
	while (a < end)
	{
		struct range *r = find (a);
		if (!r)
		{
			/* hors du pager : jusqu'à la prochaine plage */
			uint64_t e = end;
			for (int i = 0; i < s_n; i++)
				if (s_r[i].lo > a && s_r[i].lo < e)
					e = s_r[i].lo;
			if (mprotect ((void *) (uintptr_t) a, e - a, prot) != 0)
				rc = -1;
			a = e;
			continue;
		}
		/* dans r : les droits retenus ; appliqués aux pages des morceaux chargés */
		uint64_t e = end < r->hi ? end : r->hi;
		memset (r->prot + (a - r->lo) / PG, prot, (size_t) ((e - a) / PG));
		while (a < e)
		{
			size_t ci = (a - r->lo) / s_chunk;
			uint64_t ce = r->lo + (ci + 1) * s_chunk;
			if (ce > e)
				ce = e;
			if (r->state[ci] == ST_LOADED)
				mprotect ((void *) (uintptr_t) a, ce - a, prot);
			a = ce;
		}
	}
	unlock ();
	return rc;
}

int lx_pager_dropped (void *a_, size_t n)
{
	uint64_t a = (uint64_t) (uintptr_t) a_ & ~(PG - 1), b = ((uint64_t) (uintptr_t) a_ + n + PG - 1) & ~(PG - 1);
	int hit = 0;
	if (!s_n)
		return 0;
	lock ();
	for (int i = 0; i < s_n; i++)
	{
		struct range *r = &s_r[i];
		uint64_t lo = a > r->lo ? a : r->lo, hi = b < r->hi ? b : r->hi;
		if (lo >= hi)
			continue;
		hit = 1;
		for (size_t ci = (lo - r->lo) / s_chunk; ci < r->nchunks && r->lo + ci * s_chunk < hi; ci++)
		{
			if (r->state[ci] != ST_LOADED)
				continue;
			uint64_t c0 = r->lo + ci * s_chunk, c1 = c0 + s_chunk;
			if (c1 > r->hi)
				c1 = r->hi;
			if (c0 >= lo && c1 <= hi)
			{
				/* tout le morceau rendu : absent de nouveau, relu à la prochaine faute (le contenu du fichier,
				   comme une projection privée sous Linux ; les pages de l'objet restent prises) */
				mprotect ((void *) (uintptr_t) c0, c1 - c0, PROT_NONE);
				r->state[ci] = ST_ABSENT;
				continue;
			}
			/* une partie : ces pages relues tout de suite, par la vue du pager (le reste du morceau a pu être
			   écrit par le programme) */
			uint64_t p0 = c0 > lo ? c0 : lo, p1 = c1 < hi ? c1 : hi;
			read_pages (r, p0, p1);
			sync_code (r, p0, p1);
		}
	}
	unlock ();
	return hit;
}

/* [p, p + len) : les morceaux du pager qu'elle touche, chargés */
static int prefault (uint64_t p, uint64_t len)
{
	int hit = 0;
	if (!len)
		len = 1;
	for (int i = 0; i < s_n; i++)
	{
		struct range *r = &s_r[i];
		uint64_t lo = p > r->lo ? p : r->lo, hi = p + len < r->hi ? p + len : r->hi;
		if (lo >= hi)
			continue;
		lock ();
		for (size_t ci = (lo - r->lo) / s_chunk; ci < r->nchunks && r->lo + ci * s_chunk < hi; ci++)
			if (r->state[ci] == ST_ABSENT)
			{
				load_chunk (r, ci);
				hit = 1;
			}
		unlock ();
	}
	return hit;
}

/* struct iovec de Linux : base, longueur */
static int prefault_iov (const uint64_t *iov, long cnt)
{
	int hit = 0;
	if (!iov || cnt <= 0 || cnt > 1024)
		return 0;
	if (lx_pager_owns (iov))
		hit |= prefault ((uint64_t) (uintptr_t) iov, (uint64_t) cnt * 16);
	for (long i = 0; i < cnt; i++)
		if (iov[2 * i + 1])
			hit |= prefault (iov[2 * i], iov[2 * i + 1]);
	return hit;
}

int lx_pager_efault (long nr, long a, long b, long c, long d, long e, long f)
{
	if (!s_n)
		return 0;
	long v[6] = { a, b, c, d, e, f };
	int hit = 0;
	for (int i = 0; i < 6; i++)
		if (lx_pager_owns ((const void *) (uintptr_t) v[i]))
		{
			/* (l'argument suivant, s'il a l'air d'une longueur : write, pwrite, send, sendto, read...) */
			uint64_t len = i < 5 && v[i + 1] > 0 && v[i + 1] < (256l << 20) ? (uint64_t) v[i + 1] : 1;
			hit |= prefault ((uint64_t) v[i], len);
		}
	if (nr == 19 || nr == 20 || nr == 295 || nr == 296)	/* readv, writev, preadv, pwritev */
		hit |= prefault_iov ((const uint64_t *) (uintptr_t) b, c);
	if ((nr == 46 || nr == 47) && b)			/* sendmsg, recvmsg : msghdr (iov +16, iovlen +24) */
		hit |= prefault_iov (*(const uint64_t *const *) (uintptr_t) (b + 16), *(const long *) (uintptr_t) (b + 24));
	if (hit)
		s_efaults++;
	return hit;
}
