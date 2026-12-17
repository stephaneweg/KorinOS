/*
 * syscall.c -- liblinux : les appels système de Linux x86-64 traduits en appels de libposix
 * (linux.h, docs/etude/WIDEVINE.md § 4.3).
 *
 * linux_syscall rend ce que rendrait le noyau Linux : la valeur, ou -errno de Linux. Les numéros,
 * les constantes (horloges, drapeaux d'open, de mmap) et les numéros d'errno sont ceux de Linux ;
 * libposix (newlib) a les siens, d'où les tables plus bas. Un appel non servi rend -ENOSYS et le dit
 * une fois sur la sortie d'erreur (c'est la liste de ce qui reste à faire).
 *
 * Servis : read, write, open, openat, close, stat, fstat, lstat, newfstatat, lseek, pread64, mmap,
 * mprotect, munmap, madvise, rt_sigaction (gardé, pas installé), rt_sigprocmask, sched_yield,
 * nanosleep, getpid, gettid, get*id, uname, getrlimit, prlimit64, prctl, sched_getaffinity,
 * clock_gettime, clock_getres, gettimeofday, time, getrandom, exit, exit_group. Les chemins de /proc
 * sont fabriqués (/proc/self/maps : linux_maps d'elf.c ; /proc/net/unix : l'en-tête seul ;
 * LINUX_TRACE_PROC=1 les note). Futex, clone, et le reste : plus tard.
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "linux.h"
#include "glibc_internal.h"
#include "pager.h"

/* numéros d'appels de Linux x86-64 (arch/x86/entry/syscalls/syscall_64.tbl) */
#define LNR_read		0
#define LNR_write		1
#define LNR_open		2
#define LNR_close		3
#define LNR_stat		4
#define LNR_fstat		5
#define LNR_lstat		6
#define LNR_lseek		8
#define LNR_mmap		9
#define LNR_mprotect		10
#define LNR_munmap		11
#define LNR_rt_sigaction	13
#define LNR_rt_sigprocmask	14
#define LNR_pread64		17
#define LNR_sched_yield		24
#define LNR_madvise		28
#define LNR_nanosleep		35
#define LNR_getpid		39
#define LNR_exit		60
#define LNR_uname		63
#define LNR_gettimeofday	96
#define LNR_getrlimit		97
#define LNR_getuid		102
#define LNR_getgid		104
#define LNR_geteuid		107
#define LNR_getegid		108
#define LNR_prctl		157
#define LNR_gettid		186
#define LNR_time		201
#define LNR_futex		202
#define LNR_sched_getaffinity	204
#define LNR_clock_gettime	228
#define LNR_clock_getres	229
#define LNR_exit_group		231
#define LNR_openat		257
#define LNR_newfstatat		262
#define LNR_prlimit64		302
#define LNR_getrandom		318

/* errno de Linux (include/uapi/asm-generic/errno-base.h et errno.h) ; 1 à 34 sont les mêmes que
   ceux de newlib, la suite diffère */
static const struct { int korin, lnx; } s_errno[] =
{
	{ EDEADLK, 35 }, { ENAMETOOLONG, 36 }, { ENOLCK, 37 }, { ENOSYS, 38 }, { ENOTEMPTY, 39 },
	{ ELOOP, 40 }, { ENOMSG, 42 }, { EIDRM, 43 }, { ENOSTR, 60 }, { ENODATA, 61 }, { ETIME, 62 },
	{ ENOSR, 63 }, { ENOLINK, 67 }, { EPROTO, 71 }, { EMULTIHOP, 72 }, { EBADMSG, 74 },
	{ EOVERFLOW, 75 }, { EILSEQ, 84 }, { ENOTSOCK, 88 }, { EDESTADDRREQ, 89 }, { EMSGSIZE, 90 },
	{ EPROTOTYPE, 91 }, { ENOPROTOOPT, 92 }, { EPROTONOSUPPORT, 93 }, { EOPNOTSUPP, 95 },
	{ EAFNOSUPPORT, 97 }, { EADDRINUSE, 98 }, { EADDRNOTAVAIL, 99 }, { ENETDOWN, 100 },
	{ ENETUNREACH, 101 }, { ENETRESET, 102 }, { ECONNABORTED, 103 }, { ECONNRESET, 104 },
	{ ENOBUFS, 105 }, { EISCONN, 106 }, { ENOTCONN, 107 }, { ETIMEDOUT, 110 },
	{ ECONNREFUSED, 111 }, { EHOSTUNREACH, 113 }, { EALREADY, 114 }, { EINPROGRESS, 115 },
	{ ESTALE, 116 }, { EDQUOT, 122 }, { ECANCELED, 125 }, { EOWNERDEAD, 130 },
	{ ENOTRECOVERABLE, 131 },
};

int linux_errno (int e)
{
	if (e > 0 && e <= 34)
		return e;
	for (size_t i = 0; i < sizeof s_errno / sizeof s_errno[0]; i++)
		if (s_errno[i].korin == e)
			return s_errno[i].lnx;
	return e == ENOTSUP ? 95 : 5;	/* (EIO pour le reste) */
}

int linux_errno_korin (int e)
{
	if (e > 0 && e <= 34)
		return e;
	for (size_t i = 0; i < sizeof s_errno / sizeof s_errno[0]; i++)
		if (s_errno[i].lnx == e)
			return s_errno[i].korin;
	return e == 95 ? ENOTSUP : EIO;
}

unsigned long linux_syscall_count[512];

/* ---- fichiers fabriqués (Korin n'a pas de /proc) : des descripteurs à part, servis ici ---- */
#define SYNTH_BASE	0x7000
#define SYNTH_MAX	16
static struct
{
	char *data;
	size_t len, pos;
} s_synth[SYNTH_MAX];
static int s_synth_lock;

static void synth_lock (void)
{
	while (__atomic_exchange_n (&s_synth_lock, 1, __ATOMIC_ACQUIRE))
		sched_yield ();
}

static void synth_unlock (void)
{
	__atomic_store_n (&s_synth_lock, 0, __ATOMIC_RELEASE);
}

static int synth_slot (long fd)
{
	if (fd < SYNTH_BASE || fd >= SYNTH_BASE + SYNTH_MAX || !s_synth[fd - SYNTH_BASE].data)
		return -1;
	return (int) (fd - SYNTH_BASE);
}

/* syscall2.c : les autres fichiers de /proc (statm, stat, status, meminfo, cpuinfo…) */
char *lx_proc_more (const char *path, size_t *len);

/* le contenu d'un chemin de /proc (malloc), ou NULL */
static char *synth_content (const char *path, size_t *len)
{
	char *b = 0;
	if (!strcmp (path, "/proc/self/maps") || !strcmp (path, "/proc/thread-self/maps"))
	{
		size_t cap = 64 * 1024;
		b = malloc (cap);
		if (b)
			*len = linux_maps (b, cap);
	}
	else if ((b = lx_proc_more (path, len)) != 0)
		;
	else if (!strcmp (path, "/proc/net/unix"))
	{
		static const char h[] = "Num       RefCount Protocol Flags    Type St Inode Path\n";
		b = malloc (sizeof h);
		if (b)
		{
			memcpy (b, h, sizeof h);
			*len = sizeof h - 1;
		}
	}
	if (getenv ("LINUX_TRACE_PROC"))
		fprintf (stderr, "liblinux : %s %s\n", path, b ? "fabriqué" : "absent (ENOENT)");
	return b;
}

long lx_synth_open (const char *path)
{
	size_t len = 0;
	char *data = synth_content (path, &len);
	if (!data)
		return -2;	/* ENOENT */
	synth_lock ();
	for (int i = 0; i < SYNTH_MAX; i++)
		if (!s_synth[i].data)
		{
			s_synth[i].data = data;
			s_synth[i].len = len;
			s_synth[i].pos = 0;
			synth_unlock ();
			return SYNTH_BASE + i;
		}
	synth_unlock ();
	free (data);
	return -24;	/* EMFILE */
}

static long synth_io (int si, long nr, long b, long c, long d)
{
	long r = 0;
	synth_lock ();
	if (nr == LNR_read || nr == LNR_pread64)
	{
		size_t pos = nr == LNR_read ? s_synth[si].pos : (size_t) d;
		size_t n = pos < s_synth[si].len ? s_synth[si].len - pos : 0;
		if (n > (size_t) c)
			n = (size_t) c;
		memcpy ((void *) b, s_synth[si].data + pos, n);
		if (nr == LNR_read)
			s_synth[si].pos += n;
		r = (long) n;
	}
	else if (nr == LNR_lseek)
	{
		long base = c == 0 ? 0 : c == 1 ? (long) s_synth[si].pos : (long) s_synth[si].len;
		if (base + b < 0)
			r = -22;
		else
			r = (long) (s_synth[si].pos = (size_t) (base + b));
	}
	else if (nr == LNR_fstat)
	{
		struct stat st;
		memset (&st, 0, sizeof st);
		st.st_mode = S_IFREG | 0444;		/* fichier ordinaire en lecture, taille 0 (comme /proc) */
		st.st_blksize = 4096;
		st.st_nlink = 1;
		lx_stat_out ((void *) b, &st);
	}
	else	/* close */
	{
		free (s_synth[si].data);
		s_synth[si].data = 0;
	}
	synth_unlock ();
	return r;
}

/* drapeaux d'open de Linux -> libposix */
int lx_open_flags (long f)
{
	int r = (int) (f & 3);	/* O_RDONLY, O_WRONLY, O_RDWR : les mêmes */
	if (f & 0x40) r |= O_CREAT;
	if (f & 0x80) r |= O_EXCL;
	if (f & 0x200) r |= O_TRUNC;
	if (f & 0x400) r |= O_APPEND;
	if (f & 0x800) r |= O_NONBLOCK;
#ifdef O_DIRECTORY
	if (f & LX_O_DIRECTORY) r |= O_DIRECTORY;
#endif
#ifdef O_NOFOLLOW
	if (f & LX_O_NOFOLLOW) r |= O_NOFOLLOW;
#endif
#ifdef O_CLOEXEC
	if (f & 0x80000) r |= O_CLOEXEC;
#endif
	return r;
}

static long do_open (const char *path, long flags, long mode)
{
	if (!path)
		return -14;	/* EFAULT */
	if (!strncmp (path, "/proc/", 6))
		return lx_synth_open (path);
	int fd = open (path, lx_open_flags (flags), (int) mode);
	return fd < 0 ? -linux_errno (errno) : fd;
}

/* struct stat de Linux x86-64 (144 octets) depuis celle de libposix ; arm64 : celle d'asm-generic (128) */
void lx_stat_out (void *out, const struct stat *st)
{
#if defined(__aarch64__)
	uint64_t *q = out;
	uint32_t *w = out;
	memset (out, 0, 128);
	q[0] = (uint64_t) st->st_dev;
	q[1] = (uint64_t) st->st_ino;
	w[4] = (uint32_t) st->st_mode;
	w[5] = (uint32_t) st->st_nlink;
	w[6] = (uint32_t) st->st_uid;
	w[7] = (uint32_t) st->st_gid;
	q[4] = (uint64_t) st->st_rdev;
	q[6] = (uint64_t) st->st_size;
	w[14] = (uint32_t) st->st_blksize;
	q[8] = (uint64_t) st->st_blocks;
	q[9] = (uint64_t) st->st_atime;
	q[11] = (uint64_t) st->st_mtime;
	q[13] = (uint64_t) st->st_ctime;
#else
	uint64_t *q = out;
	memset (out, 0, 144);
	q[0] = (uint64_t) st->st_dev;
	q[1] = (uint64_t) st->st_ino;
	q[2] = (uint64_t) st->st_nlink;
	uint32_t *w = (uint32_t *) (q + 3);
	w[0] = (uint32_t) st->st_mode;
	w[1] = (uint32_t) st->st_uid;
	w[2] = (uint32_t) st->st_gid;
	q[5] = (uint64_t) st->st_rdev;
	q[6] = (uint64_t) st->st_size;
	q[7] = (uint64_t) st->st_blksize;
	q[8] = (uint64_t) st->st_blocks;
	q[9] = (uint64_t) st->st_atime;
	q[11] = (uint64_t) st->st_mtime;
	q[13] = (uint64_t) st->st_ctime;
#endif
}

/* rt_sigaction : ce que le module pose est gardé, pas installé ; il relit ce qu'il a posé, sinon
   SIG_DFL (struct de Linux : gestionnaire, drapeaux, retour, masque : 32 octets) */
static uint64_t s_sigact[65][4];

static long do_sigaction (long sig, const uint64_t *act, uint64_t *old)
{
	if (sig < 1 || sig > 64 || sig == 9 || sig == 19)
		return -22;
	if (old)
		memcpy (old, s_sigact[sig], 32);
	if (act)
	{
		memcpy (s_sigact[sig], act, 32);
		fprintf (stderr, "liblinux : rt_sigaction (%ld) posé par le module : gardé, pas installé\n", sig);
	}
	return 0;
}

/* struct utsname de Linux : 6 champs de 65 octets */
static long do_uname (char *u)
{
	static const char *f[6] = { "Linux", "korin", "6.8.0-korin", "#1 SMP PREEMPT_DYNAMIC",
#if defined(__aarch64__)
		"aarch64",
#else
		"x86_64",
#endif
		"(none)" };
	memset (u, 0, 6 * 65);
	for (int i = 0; i < 6; i++)
		strncpy (u + i * 65, f[i], 64);
	return 0;
}

/* limites (RLIMIT_* de Linux) : struct rlimit = deux u64 */
static long do_getrlimit (long res, uint64_t *out)
{
	if (!out)
		return -14;
	uint64_t inf = ~0ULL;
	switch (res)
	{
	case 3: out[0] = 8 << 20; out[1] = inf; break;	/* RLIMIT_STACK */
	case 7: out[0] = 64; out[1] = 64; break;	/* RLIMIT_NOFILE (64 fichiers par process) */
	default: out[0] = inf; out[1] = inf; break;
	}
	return 0;
}

/* futex de Linux sur ceux de Korin (FUTEX_WAIT/WAKE et leurs formes _BITSET, bitset ignoré : tous) */
#if defined(__linux__)
static long do_futex (long addr, long op, long val, long tmo, long a5, long a6)
{
	return syscall (SYS_futex, addr, op, val, tmo, a5, a6) < 0 ? -errno : 0;
}
#else
#include <armpi/syscall.h>
#include "korin_sys_nr.h"

static long do_futex (long addr, long op, long val, long tmo, long a5, long a6)
{
	(void) a5;
	(void) a6;
	int cmd = (int) (op & 0x7f);	/* (sans FUTEX_PRIVATE_FLAG 128, FUTEX_CLOCK_REALTIME 256) */
	if (cmd == 1 || cmd == 10)	/* FUTEX_WAKE, FUTEX_WAKE_BITSET */
		return armpi_syscall (SYS_FUTEX_WAKE, addr, val, 0, 0, 0, 0);
	if (cmd != 0 && cmd != 9)	/* FUTEX_WAIT, FUTEX_WAIT_BITSET */
		return -38;
	uint64_t ms = 0;	/* (0 : sans fin, pour Korin) */
	if (tmo)
	{
		const struct timespec *t = (const struct timespec *) tmo;
		int64_t ns = (int64_t) t->tv_sec * 1000000000 + t->tv_nsec;
		if (cmd == 9)	/* délai absolu : sur CLOCK_MONOTONIC, ou CLOCK_REALTIME avec le drapeau 256 */
		{
			struct timespec now;
			clock_gettime ((op & 256) ? CLOCK_REALTIME : CLOCK_MONOTONIC, &now);
			ns -= (int64_t) now.tv_sec * 1000000000 + now.tv_nsec;
		}
		if (ns <= 0)
			return *(volatile uint32_t *) addr == (uint32_t) val ? -110 : -11;	/* ETIMEDOUT, EAGAIN */
		ms = (uint64_t) ((ns + 999999) / 1000000);
	}
	/* (E_AGAIN, E_TIMEDOUT, E_INTR de Korin ont les valeurs de Linux : -11, -110, -4) */
	return armpi_syscall (SYS_FUTEX_WAIT, addr, (uint32_t) val, (long) ms, 0, 0, 0);
}
#endif

static char s_thread_name[16] = "cdmhost";

static long do_prctl (long op, long a)
{
	switch (op)
	{
	case 15: strncpy (s_thread_name, (const char *) a, 15); return 0;	/* PR_SET_NAME */
	case 16: memcpy ((char *) a, s_thread_name, 16); return 0;		/* PR_GET_NAME */
	case 3: return 1;							/* PR_GET_DUMPABLE */
	case 4: return 0;							/* PR_SET_DUMPABLE */
	}
	return -22;
}

/* horloges de Linux -> celles de libposix */
static int clock_of (long id, clockid_t *out)
{
	switch (id)
	{
	case 0: case 5: *out = CLOCK_REALTIME; return 0;		/* REALTIME, REALTIME_COARSE */
	case 1: case 4: case 6: case 7: *out = CLOCK_MONOTONIC; return 0;	/* MONOTONIC, _RAW, _COARSE, BOOTTIME */
#ifdef CLOCK_PROCESS_CPUTIME_ID
	case 2: *out = CLOCK_PROCESS_CPUTIME_ID; return 0;
#endif
#ifdef CLOCK_THREAD_CPUTIME_ID
	case 3: *out = CLOCK_THREAD_CPUTIME_ID; return 0;
#endif
	}
	return -1;
}

/* drapeaux de mmap de Linux -> libposix (les mêmes valeurs aujourd'hui : sys/mman.h de libposix les
   a pris de Linux ; la table garde le code juste si l'un des deux change) */
static int mmap_flags (long f, int *out)
{
	int r = 0;
	if (f & 0x01) r |= MAP_SHARED;
	if (f & 0x02) r |= MAP_PRIVATE;
	if (f & 0x10) r |= MAP_FIXED;
	if (f & 0x20) r |= MAP_ANONYMOUS;
	/* (0x4000 MAP_NORESERVE, 0x8000 MAP_POPULATE, 0x20000 MAP_STACK : sans effet ici) */
	if (f & ~(0x01 | 0x02 | 0x10 | 0x20 | 0x4000 | 0x8000 | 0x20000 | 0x100000))
		return -1;
	if (f & 0x100000)
#ifdef MAP_FIXED_NOREPLACE
		r |= MAP_FIXED_NOREPLACE;
#else
		return -1;
#endif
	*out = r;
	return 0;
}

static long fail (void)
{
	return -linux_errno (errno);
}

static void not_served (long nr)
{
	static unsigned char said[512];
	if (nr >= 0 && nr < 512)
	{
		if (said[nr])
			return;
		said[nr] = 1;
	}
	fprintf (stderr, "liblinux : appel système de Linux %ld non servi (ENOSYS)\n", nr);
}

static long linux_syscall_ (long nr, long a, long b, long c, long d, long e, long f);

/* ---- LINUX_COUNT_SYS=fichier : sans ralentir le programme (au contraire de LINUX_TRACE_SYS, une ligne par appel), un
 * compteur par appel et par chemin ; un thread réécrit le fichier toutes les 5 s : les appels de ces 5 s, triés, avec
 * leur nom, et les chemins les plus demandés (open, stat, access…) (22/11/2026 : Claude Code à 83 000 appels/s) */
static const char *lx_name (long nr)
{
	switch (nr)
	{
	case 0: return "read"; case 1: return "write"; case 2: return "open"; case 3: return "close"; case 4: return "stat";
	case 5: return "fstat"; case 6: return "lstat"; case 7: return "poll"; case 8: return "lseek"; case 9: return "mmap";
	case 10: return "mprotect"; case 11: return "munmap"; case 12: return "brk"; case 13: return "rt_sigaction";
	case 14: return "rt_sigprocmask"; case 16: return "ioctl"; case 17: return "pread64"; case 18: return "pwrite64";
	case 19: return "readv"; case 20: return "writev"; case 21: return "access"; case 22: return "pipe";
	case 23: return "select"; case 24: return "sched_yield"; case 28: return "madvise"; case 32: return "dup";
	case 33: return "dup2"; case 35: return "nanosleep"; case 39: return "getpid"; case 41: return "socket";
	case 42: return "connect"; case 44: return "sendto"; case 45: return "recvfrom"; case 46: return "sendmsg";
	case 47: return "recvmsg"; case 56: return "clone"; case 57: return "fork"; case 59: return "execve";
	case 61: return "wait4"; case 62: return "kill"; case 72: return "fcntl"; case 79: return "getcwd";
	case 89: return "readlink"; case 96: return "gettimeofday"; case 102: return "getuid"; case 158: return "arch_prctl";
	case 186: return "gettid"; case 200: return "tkill"; case 201: return "time"; case 202: return "futex";
	case 217: return "getdents64"; case 228: return "clock_gettime"; case 230: return "clock_nanosleep";
	case 232: return "epoll_wait"; case 233: return "epoll_ctl"; case 257: return "openat"; case 262: return "newfstatat";
	case 270: return "pselect6"; case 271: return "ppoll"; case 281: return "epoll_pwait"; case 284: return "eventfd";
	case 290: return "eventfd2"; case 291: return "epoll_create1"; case 293: return "pipe2"; case 318: return "getrandom";
	case 332: return "statx"; case 435: return "clone3"; case 441: return "epoll_pwait2";
	}
	return "?";
}

#define CNT_PATHS 128
static struct { unsigned long h, n, n0; char p[96]; } cnt_path[CNT_PATHS];
static unsigned long cnt_prev[512];
static const char *cnt_file;

static void cnt_path_add (const char *s)
{
	if (!s)
		return;
	unsigned long h = 5381;
	for (const char *q = s; *q && q - s < 200; q++)
		h = h * 33 + (unsigned char) *q;
	unsigned k = (unsigned) (h % CNT_PATHS);
	if (cnt_path[k].h != h)
	{
		if (cnt_path[k].n > 4 && cnt_path[(k + 1) % CNT_PATHS].h == 0)
			k = (k + 1) % CNT_PATHS;	/* (une deuxième chance, sans plus) */
		if (cnt_path[k].h != h)
		{
			cnt_path[k].h = h;
			cnt_path[k].n = cnt_path[k].n0 = 0;
			snprintf (cnt_path[k].p, sizeof cnt_path[k].p, "%s", s);
		}
	}
	cnt_path[k].n++;
}

static void *cnt_thread (void *arg)
{
	(void) arg;
	for (int tick = 1;; tick++)
	{
		struct timespec ts = { 5, 0 };
		nanosleep (&ts, 0);
		static char out[16384];
		int o = snprintf (out, sizeof out, "linuxhost pid %d, après %d s : appels de Linux des 5 dernières secondes\n",
				  (int) getpid (), tick * 5);
		unsigned long d[512], total = 0;
		for (int i = 0; i < 512; i++)
		{
			d[i] = linux_syscall_count[i] - cnt_prev[i];
			cnt_prev[i] = linux_syscall_count[i];
			total += d[i];
		}
		o += snprintf (out + o, sizeof out - o, "  total : %lu (%lu par seconde)\n", total, total / 5);
		for (int k = 0; k < 20; k++)
		{
			int best = -1;
			for (int i = 0; i < 512; i++)
				if (d[i] && (best < 0 || d[i] > d[best]))
					best = i;
			if (best < 0)
				break;
			o += snprintf (out + o, sizeof out - o, "  %8lu  %3d %s\n", d[best], best, lx_name (best));
			d[best] = 0;
		}
		o += snprintf (out + o, sizeof out - o, "chemins les plus demandés (ces 5 s) :\n");
		unsigned long pd[CNT_PATHS];
		for (int i = 0; i < CNT_PATHS; i++)
		{
			pd[i] = cnt_path[i].n - cnt_path[i].n0;
			cnt_path[i].n0 = cnt_path[i].n;
		}
		for (int k = 0; k < 12; k++)
		{
			int best = -1;
			for (int i = 0; i < CNT_PATHS; i++)
				if (pd[i] && (best < 0 || pd[i] > pd[best]))
					best = i;
			if (best < 0)
				break;
			o += snprintf (out + o, sizeof out - o, "  %8lu  %s\n", pd[best], cnt_path[best].p);
			pd[best] = 0;
		}
		int fd = open (cnt_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (fd >= 0)
		{
			(void) write (fd, out, (size_t) o);
			close (fd);
		}
	}
	return 0;
}

/* LINUX_TRACE_SYS=fichier : chaque appel de Linux (numéro, arguments, résultat) noté dans ce fichier */
/* un appel rendu EFAULT parce qu'un tampon tombe dans un segment pas encore lu (pager.c) : chargé, l'appel refait */
static long call_paged (long nr, long a, long b, long c, long d, long e, long f)
{
	long r = linux_syscall_ (nr, a, b, c, d, e, f);
	for (int i = 0; i < 4 && r == -14 && lx_pager_efault (nr, a, b, c, d, e, f); i++)
		r = linux_syscall_ (nr, a, b, c, d, e, f);
	return r;
}

long linux_syscall (long nr, long a, long b, long c, long d, long e, long f)
{
	static int tfd = -2;
	static int cnt = -1;
	if (cnt < 0)
	{
		cnt_file = getenv ("LINUX_COUNT_SYS");
		cnt = cnt_file != 0;
		if (cnt)
		{
			pthread_t th;
			if (pthread_create (&th, 0, cnt_thread, 0) == 0)
				pthread_detach (th);
		}
	}
	if (cnt && (nr == 2 || nr == 4 || nr == 6 || nr == 21 || nr == 89 || nr == 257 || nr == 262 || nr == 269 || nr == 332))
		cnt_path_add ((const char *) (nr == 257 || nr == 262 || nr == 269 || nr == 332 ? b : a));
	if (tfd == -2)
	{
		const char *p = getenv ("LINUX_TRACE_SYS");
		tfd = p ? open (p, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0644) : -1;
	}
	if (tfd < 0)
		return call_paged (nr, a, b, c, d, e, f);
	long r = call_paged (nr, a, b, c, d, e, f);
	char line[200];
	int n = snprintf (line, sizeof line, "[%ld] %ld (%#lx, %#lx, %#lx, %#lx) = %ld\n", (long) syscall (SYS_gettid), nr, a, b, c, d, r);
	if (nr == 257 || nr == 2 || nr == 262 || nr == 4 || nr == 21 || nr == 332 || nr == 59 || nr == 89)
	{
		const char *path = (const char *) (nr == 257 || nr == 262 || nr == 332 ? b : a);
		n = snprintf (line, sizeof line, "[%ld] %ld (%ld, \"%.100s\", %#lx) = %ld\n", (long) syscall (SYS_gettid), nr,
			      a, path ? path : "(null)", nr == 257 || nr == 262 ? c : b, r);
	}
	if (nr == 233 && d)	/* epoll_ctl : l'événement (12 octets de Linux) */
		n = snprintf (line, sizeof line, "[%ld] 233 (ep %ld, op %ld, fd %ld, ev %#x, data %#llx) = %ld\n",
			      (long) syscall (SYS_gettid), a, b, c, *(const unsigned *) d,
			      (unsigned long long) *(const uint64_t *) ((const char *) d + 4), r);
	if ((nr == 232 || nr == 281 || nr == 441) && r > 0)	/* epoll_wait : le premier événement rendu */
		n = snprintf (line, sizeof line, "[%ld] %ld (ep %ld) = %ld : ev %#x, data %#llx\n", (long) syscall (SYS_gettid),
			      nr, a, r, *(const unsigned *) b, (unsigned long long) *(const uint64_t *) ((const char *) b + 4));
	write (tfd, line, (size_t) n);
	return r;
}

#if defined(__aarch64__)
/* numéros d'appels de Linux arm64 (include/uapi/asm-generic/unistd.h) -> ceux de x86-64, la numérotation de
   ce fichier et de syscall2.c (+ 1 : 0 = pas d'équivalent) ; à partir de 424 (pidfd_send_signal, clone3,
   epoll_pwait2…), les mêmes numéros. Les appels absents d'arm64 (open, stat, fork, pipe, poll…) n'arrivent
   jamais d'un programme, seulement de la glibc de compatibilité (ses numéros de x86-64). */
static const unsigned short s_a64_x86[295] = {
	[0] = 206 + 1, [1] = 207 + 1, [2] = 209 + 1, [3] = 210 + 1, [4] = 208 + 1, [5] = 188 + 1, [6] = 189 + 1,
	[7] = 190 + 1, [8] = 191 + 1, [9] = 192 + 1, [10] = 193 + 1, [11] = 194 + 1, [12] = 195 + 1, [13] = 196 + 1,
	[14] = 197 + 1, [15] = 198 + 1, [16] = 199 + 1, [17] = 79 + 1, [18] = 212 + 1, [19] = 290 + 1,
	[20] = 291 + 1, [21] = 233 + 1, [22] = 281 + 1, [23] = 32 + 1, [24] = 292 + 1, [25] = 72 + 1, [26] = 294 + 1,
	[27] = 254 + 1, [28] = 255 + 1, [29] = 16 + 1, [30] = 251 + 1, [31] = 252 + 1, [32] = 73 + 1, [33] = 259 + 1,
	[34] = 258 + 1, [35] = 263 + 1, [36] = 266 + 1, [37] = 265 + 1, [38] = 264 + 1, [39] = 166 + 1,
	[40] = 165 + 1, [41] = 155 + 1, [42] = 180 + 1, [43] = 137 + 1, [44] = 138 + 1, [45] = 76 + 1, [46] = 77 + 1,
	[47] = 285 + 1, [48] = 269 + 1, [49] = 80 + 1, [50] = 81 + 1, [51] = 161 + 1, [52] = 91 + 1, [53] = 268 + 1,
	[54] = 260 + 1, [55] = 93 + 1, [56] = 257 + 1, [57] = 3 + 1, [58] = 153 + 1, [59] = 293 + 1, [60] = 179 + 1,
	[61] = 217 + 1, [62] = 8 + 1, [63] = 0 + 1, [64] = 1 + 1, [65] = 19 + 1, [66] = 20 + 1, [67] = 17 + 1,
	[68] = 18 + 1, [69] = 295 + 1, [70] = 296 + 1, [71] = 40 + 1, [72] = 270 + 1, [73] = 271 + 1, [74] = 289 + 1,
	[75] = 278 + 1, [76] = 275 + 1, [77] = 276 + 1, [78] = 267 + 1, [79] = 262 + 1, [80] = 5 + 1, [81] = 162 + 1,
	[82] = 74 + 1, [83] = 75 + 1, [84] = 277 + 1, [85] = 283 + 1, [86] = 286 + 1, [87] = 287 + 1, [88] = 280 + 1,
	[89] = 163 + 1, [90] = 125 + 1, [91] = 126 + 1, [92] = 135 + 1, [93] = 60 + 1, [94] = 231 + 1,
	[95] = 247 + 1, [96] = 218 + 1, [97] = 272 + 1, [98] = 202 + 1, [99] = 273 + 1, [100] = 274 + 1,
	[101] = 35 + 1, [102] = 36 + 1, [103] = 38 + 1, [104] = 246 + 1, [105] = 175 + 1, [106] = 176 + 1,
	[107] = 222 + 1, [108] = 224 + 1, [109] = 225 + 1, [110] = 223 + 1, [111] = 226 + 1, [112] = 227 + 1,
	[113] = 228 + 1, [114] = 229 + 1, [115] = 230 + 1, [116] = 103 + 1, [117] = 101 + 1, [118] = 142 + 1,
	[119] = 144 + 1, [120] = 145 + 1, [121] = 143 + 1, [122] = 203 + 1, [123] = 204 + 1, [124] = 24 + 1,
	[125] = 146 + 1, [126] = 147 + 1, [127] = 148 + 1, [128] = 219 + 1, [129] = 62 + 1, [130] = 200 + 1,
	[131] = 234 + 1, [132] = 131 + 1, [133] = 130 + 1, [134] = 13 + 1, [135] = 14 + 1, [136] = 127 + 1,
	[137] = 128 + 1, [138] = 129 + 1, [139] = 15 + 1, [140] = 141 + 1, [141] = 140 + 1, [142] = 169 + 1,
	[143] = 114 + 1, [144] = 106 + 1, [145] = 113 + 1, [146] = 105 + 1, [147] = 117 + 1, [148] = 118 + 1,
	[149] = 119 + 1, [150] = 120 + 1, [151] = 122 + 1, [152] = 123 + 1, [153] = 100 + 1, [154] = 109 + 1,
	[155] = 121 + 1, [156] = 124 + 1, [157] = 112 + 1, [158] = 115 + 1, [159] = 116 + 1, [160] = 63 + 1,
	[161] = 170 + 1, [162] = 171 + 1, [163] = 97 + 1, [164] = 160 + 1, [165] = 98 + 1, [166] = 95 + 1,
	[167] = 157 + 1, [168] = 309 + 1, [169] = 96 + 1, [170] = 164 + 1, [171] = 159 + 1, [172] = 39 + 1,
	[173] = 110 + 1, [174] = 102 + 1, [175] = 107 + 1, [176] = 104 + 1, [177] = 108 + 1, [178] = 186 + 1,
	[179] = 99 + 1, [180] = 240 + 1, [181] = 241 + 1, [182] = 242 + 1, [183] = 243 + 1, [184] = 244 + 1,
	[185] = 245 + 1, [186] = 68 + 1, [187] = 71 + 1, [188] = 70 + 1, [189] = 69 + 1, [190] = 64 + 1,
	[191] = 66 + 1, [192] = 220 + 1, [193] = 65 + 1, [194] = 29 + 1, [195] = 31 + 1, [196] = 30 + 1,
	[197] = 67 + 1, [198] = 41 + 1, [199] = 53 + 1, [200] = 49 + 1, [201] = 50 + 1, [202] = 43 + 1,
	[203] = 42 + 1, [204] = 51 + 1, [205] = 52 + 1, [206] = 44 + 1, [207] = 45 + 1, [208] = 54 + 1,
	[209] = 55 + 1, [210] = 48 + 1, [211] = 46 + 1, [212] = 47 + 1, [213] = 187 + 1, [214] = 12 + 1,
	[215] = 11 + 1, [216] = 25 + 1, [217] = 248 + 1, [218] = 249 + 1, [219] = 250 + 1, [220] = 56 + 1,
	[221] = 59 + 1, [222] = 9 + 1, [223] = 221 + 1, [224] = 167 + 1, [225] = 168 + 1, [226] = 10 + 1,
	[227] = 26 + 1, [228] = 149 + 1, [229] = 150 + 1, [230] = 151 + 1, [231] = 152 + 1, [232] = 27 + 1,
	[233] = 28 + 1, [234] = 216 + 1, [235] = 237 + 1, [236] = 239 + 1, [237] = 238 + 1, [238] = 256 + 1,
	[239] = 279 + 1, [240] = 297 + 1, [241] = 298 + 1, [242] = 288 + 1, [243] = 299 + 1, [260] = 61 + 1,
	[261] = 302 + 1, [262] = 300 + 1, [263] = 301 + 1, [264] = 303 + 1, [265] = 304 + 1, [266] = 305 + 1,
	[267] = 306 + 1, [268] = 308 + 1, [269] = 307 + 1, [270] = 310 + 1, [271] = 311 + 1, [272] = 312 + 1,
	[273] = 313 + 1, [274] = 314 + 1, [275] = 315 + 1, [276] = 316 + 1, [277] = 317 + 1, [278] = 318 + 1,
	[279] = 319 + 1, [280] = 321 + 1, [281] = 322 + 1, [282] = 323 + 1, [283] = 324 + 1, [284] = 325 + 1,
	[285] = 326 + 1, [286] = 327 + 1, [287] = 328 + 1, [288] = 329 + 1, [289] = 330 + 1, [290] = 331 + 1,
	[291] = 332 + 1, [292] = 333 + 1, [293] = 334 + 1, [294] = 320 + 1,
};

long linux_syscall_native (long nr, long a, long b, long c, long d, long e, long f)
{
	if (nr >= 0 && nr < (long) (sizeof s_a64_x86 / sizeof s_a64_x86[0]) && s_a64_x86[nr])
		return linux_syscall (s_a64_x86[nr] - 1, a, b, c, d, e, f);
	if (nr >= 424 && nr < 512)
		return linux_syscall (nr, a, b, c, d, e, f);
	static unsigned char said[512];
	if (nr >= 0 && nr < 512 && !said[nr])
	{
		said[nr] = 1;
		fprintf (stderr, "liblinux : appel %ld d'arm64 sans équivalent : ENOSYS\n", nr);
	}
	return -38;	/* ENOSYS */
}
#else
long linux_syscall_native (long nr, long a, long b, long c, long d, long e, long f)
{
	return linux_syscall (nr, a, b, c, d, e, f);
}
#endif

static long linux_syscall_ (long nr, long a, long b, long c, long d, long e, long f)
{
	(void) d;
	(void) e;
	if (nr >= 0 && nr < 512)
		linux_syscall_count[nr]++;
	{
		extern void lx_rewrite_fd_paths (long nr, long *a, long *b, long *c, long *d);
		lx_rewrite_fd_paths (nr, &a, &b, &c, &d);	/* (/proc/self/fd/N/… : syscall2.c) */
	}
	long r2;
	if (lx_syscall2 (nr, a, b, c, d, e, f, &r2))	/* (syscall2.c : ceux d'un exécutable, jalon 3) */
		return r2;
	int si = synth_slot (a);
	if (si >= 0 && (nr == LNR_read || nr == LNR_close || nr == LNR_lseek || nr == LNR_fstat || nr == LNR_pread64))
		return synth_io (si, nr, b, c, d);
	switch (nr)
	{
	case LNR_open:
		return do_open ((const char *) a, b, c);
	case LNR_openat:
		/* (dirfd ignoré pour un chemin absolu ; AT_FDCWD = -100) */
		if (b && ((const char *) b)[0] != '/' && a != -100)
			return -38;
		return do_open ((const char *) b, c, d);
	case LNR_stat:
	case LNR_lstat:
	case LNR_newfstatat:
	{
		const char *path = (const char *) (nr == LNR_newfstatat ? b : a);
		void *out = (void *) (nr == LNR_newfstatat ? c : b);
		if (!path)
			return -14;
		if (!strncmp (path, "/proc/", 6))
		{
			long fd = lx_synth_open (path);
			if (fd < 0)
				return fd;
			synth_io (synth_slot (fd), LNR_fstat, (long) out, 0, 0);
			synth_io (synth_slot (fd), LNR_close, 0, 0, 0);
			return 0;
		}
		struct stat st;
		if (stat (path, &st) < 0)
			return fail ();
		lx_stat_out (out, &st);
		return 0;
	}
	case LNR_fstat:
	{
		struct stat st;
		if (fstat ((int) a, &st) < 0)
			return fail ();
		lx_stat_out ((void *) b, &st);
		return 0;
	}
	case LNR_pread64:
	{
		ssize_t r = pread ((int) a, (void *) b, (size_t) c, (off_t) d);
		return r < 0 ? fail () : r;
	}
	case LNR_rt_sigaction:
		return do_sigaction (a, (const uint64_t *) b, (uint64_t *) c);
	case LNR_rt_sigprocmask:
		if (c)
			memset ((void *) c, 0, (size_t) (d > 0 && d <= 128 ? d : 8));
		return 0;
	case LNR_madvise:
		return 0;
	case LNR_futex:
		return do_futex (a, b, c, d, e, f);
	case LNR_uname:
		return do_uname ((char *) a);
	case LNR_getrlimit:
		return do_getrlimit (a, (uint64_t *) b);
	case LNR_prlimit64:
		return c ? do_getrlimit (b, (uint64_t *) c) : 0;
	case LNR_prctl:
		return do_prctl (a, b);
	case LNR_sched_getaffinity:
	{
		long n = sysconf (_SC_NPROCESSORS_ONLN);
		if (n < 1)
			n = 1;
		memset ((void *) c, 0, (size_t) b);
		for (long i = 0; i < n && i < b * 8; i++)
			((unsigned char *) c)[i / 8] |= (unsigned char) (1 << (i % 8));
		return 8;
	}
	case LNR_read:
	{
		ssize_t r = read ((int) a, (void *) b, (size_t) c);
		return r < 0 ? fail () : r;
	}
	case LNR_write:
	{
		ssize_t r = write ((int) a, (const void *) b, (size_t) c);
		return r < 0 ? fail () : r;
	}
	case LNR_close:
		return close ((int) a) < 0 ? fail () : 0;
	case LNR_lseek:
	{
		/* SEEK_SET, SEEK_CUR, SEEK_END : 0, 1, 2 des deux côtés */
		off_t r = lseek ((int) a, (off_t) b, (int) c);
		return r < 0 ? fail () : (long) r;
	}
	case LNR_mmap:
	{
		int fl;
		if (mmap_flags (d, &fl))
			return -22;	/* EINVAL */
		void *p = mmap ((void *) a, (size_t) b, (int) c, fl, (int) e, (off_t) f);
		return p == MAP_FAILED ? fail () : (long) p;
	}
	case LNR_mprotect:
		return lx_pager_protect ((void *) a, (size_t) b, (int) c) < 0 ? fail () : 0;	/* (pager.c : ses pages) */
	case LNR_munmap:
		return munmap ((void *) a, (size_t) b) < 0 ? fail () : 0;
	case LNR_sched_yield:
		sched_yield ();
		return 0;
	case LNR_nanosleep:
		/* struct timespec : deux longs des deux côtés */
		return nanosleep ((const struct timespec *) a, (struct timespec *) b) < 0 ? fail () : 0;
	case LNR_getpid:
		return getpid ();
	case LNR_gettid:
		return syscall (SYS_gettid);
	case LNR_getuid:
		return getuid ();
	case LNR_geteuid:
		return geteuid ();
	case LNR_getgid:
		return getgid ();
	case LNR_getegid:
		return getegid ();
	case LNR_clock_gettime:
	case LNR_clock_getres:
	{
		clockid_t id;
		if (clock_of (a, &id))
			return -22;
		int r = nr == LNR_clock_gettime ? clock_gettime (id, (struct timespec *) b)
						 : clock_getres (id, (struct timespec *) b);
		return r < 0 ? fail () : 0;
	}
	case LNR_gettimeofday:
	{
		/* struct timeval : deux longs des deux côtés ; le fuseau (b) : UTC */
		if (a && gettimeofday ((struct timeval *) a, 0) < 0)
			return fail ();
		if (b)
			memset ((void *) b, 0, 8);
		return 0;
	}
	case LNR_time:
	{
		time_t t = time (0);
		if (a)
			*(long *) a = (long) t;
		return (long) t;
	}
	case LNR_getrandom:
	{
		/* GRND_NONBLOCK (1), GRND_RANDOM (2) : toujours prêt */
		ssize_t r = getrandom ((void *) a, (size_t) b, 0);
		return r < 0 ? fail () : (long) r;
	}
	case LNR_exit:
	case LNR_exit_group:
		_exit ((int) a);
	}
	not_served (nr);
	return -38;	/* ENOSYS de Linux */
}
