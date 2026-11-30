/*
 * fd.c -- la table des descripteurs (libposix, docs/POSIX.md ; repris d'Onyx).
 *
 * fds[0..1023] -> descriptions ouvertes comptees (struct __posix_ofd), chacune sur un objet
 * d'ARMPI : un descripteur d'AppKit (fichier, repertoire), un bout de tube de vfs, un socket de
 * NetKit, un pseudo-fichier de /dev, l'entree / la sortie / l'erreur standard. dup / dup2 / dup3 /
 * F_DUPFD partagent une description (donc sa position : AppKit garde la position par descripteur,
 * un descripteur d'AppKit par description) ; FD_CLOEXEC est par descripteur (garde ; pas d'exec).
 * Une description est rendue -- son objet ferme -- quand son dernier descripteur se ferme ET
 * qu'aucun appel ne s'en sert (__posix_fd_get prend une reference). pipe2 : un tube de vfs
 * (V_PIPE). unlink d'un fichier ouvert ici : differe a la derniere fermeture (chemin cache).
 * fork : dans le fils, les references de chaque description sont recomptees d'apres la table (un
 * autre thread du pere qui lisait ou ecrivait en tenait une de plus, et ce thread n'existe pas dans
 * le fils : sans cela, le close du fils ne rendait jamais le bout de tube a vfs, et un programme
 * lance ensuite par exec gardait, par exemple, l'ecrivain du tube de sa propre entree : jamais de
 * fin) ; une description qui n'est plus a aucun numero (fermee pendant l'appel d'un autre thread)
 * est rendue ; leurs verrous sont remis a zero.
 *
 * Copyright (c) 2026 Stéphane Wegener and the Onyx contributors. MIT licence: Permission is
 * hereby granted, free of charge, to any person obtaining a copy of this software and associated
 * documentation files (the "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the Software is furnished to
 * do so, subject to the following conditions: The above copyright notice and this permission
 * notice shall be included in all copies or substantial portions of the Software. THE SOFTWARE
 * IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED.
 */
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/stat.h>
#include "posix_internal.h"

/* (flock : les valeurs de sys/file.h de libposix, sans l'inclure : newlib a la sienne) */
#define LOCK_SH_V	1
#define LOCK_EX_V	2
#define LOCK_NB_V	4
#define LOCK_UN_V	8

struct __posix_ofd;
static void locks_on_close (struct __posix_ofd *d);	/* (verrous de fichiers, plus bas) */

static struct
{
	struct __posix_ofd *d;
	int cloexec;
} s_fd[POSIX_FD_MAX];
static volatile unsigned s_fdLock;
static int s_inited;
static struct __posix_ofd *s_ofds;		/* toutes les descriptions vivantes */
static volatile unsigned s_ofdLock;		/* (apres s_fdLock, jamais l'inverse) */

void __posix_ofd_lock (struct __posix_ofd *d) { __posix_lock (&d->lock); }
void __posix_ofd_unlock (struct __posix_ofd *d) { __posix_unlock (&d->lock); }

void __posix_ofd_unlink (struct __posix_ofd *d)
{
	__posix_lock (&s_ofdLock);
	if (d->all_prev)
		d->all_prev->all_next = d->all_next;
	else if (s_ofds == d)
		s_ofds = d->all_next;
	if (d->all_next)
		d->all_next->all_prev = d->all_prev;
	d->all_next = d->all_prev = 0;
	__posix_unlock (&s_ofdLock);
}

/* fils d'un fork (lui seul) : references recomptees, verrous a zero, descriptions orphelines
 * rendues (tubes, canaux, fichiers : les poignees du fils) ou oubliees (sockets, pty) */
static void fork_child_fix (void)
{
	for (struct __posix_ofd *d = s_ofds; d; d = d->all_next)
	{
		d->refs = 0;
		d->lock = 0;
	}
	for (int i = 0; i < POSIX_FD_MAX; i++)
		if (s_fd[i].d)
			s_fd[i].d->refs++;
	for (struct __posix_ofd *d = s_ofds, *n; d; d = n)
	{
		n = d->all_next;
		if (d->refs)
			continue;
		switch (d->type)
		{
		case POSIX_FD_PIPE_R:
		case POSIX_FD_PIPE_W:
		case POSIX_FD_LSOCK:
		case POSIX_FD_SHM:
		case POSIX_FD_FILE:
		case POSIX_FD_DIR:
			__posix_ofd_release (d);
			break;
		default:
			__posix_ofd_unlink (d);
			free (d->path);
			free (d->carry);
			free (d);
		}
	}
}

void __posix_fd_fork (int phase)
{
	__posix_fork_lock (&s_fdLock, phase);
	__posix_fork_lock (&s_ofdLock, phase);
	if (phase == POSIX_FORK_CHILD)
		fork_child_fix ();
}

struct __posix_ofd *__posix_ofd_new (int type, int flags)
{
	struct __posix_ofd *d = (struct __posix_ofd *) calloc (1, sizeof *d);
	if (d == 0)
	{
		errno = ENOMEM;
		return 0;
	}
	d->type = type;
	d->refs = 1;
	d->flags = flags;
	__posix_lock (&s_ofdLock);
	d->all_next = s_ofds;
	if (s_ofds)
		s_ofds->all_prev = d;
	s_ofds = d;
	__posix_unlock (&s_ofdLock);
	return d;
}

int __posix_ofd_handle_shared (struct __posix_ofd *d)
{
	int r = 0;
	__posix_lock (&s_ofdLock);
	for (struct __posix_ofd *o = s_ofds; o && !r; o = o->all_next)
		if (o != d && o->h == d->h && (o->type == POSIX_FD_PIPE_R || o->type == POSIX_FD_PIPE_W))
			r = 1;
	__posix_unlock (&s_ofdLock);
	return r;
}

static struct __posix_ofd *console (int which)
{
	struct __posix_ofd *d = __posix_ofd_new (POSIX_FD_CONSOLE, which == 0 ? O_RDONLY : O_WRONLY);
	if (d)
		d->console = which;
	return d;
}

void __posix_fd_init (void)
{
	if (s_inited)
		return;
	s_inited = 1;
	for (int i = 0; i < 3; i++)
		if (s_fd[i].d == 0)
		{
			s_fd[i].d = __posix_std_ofd (i);	/* un bout de pty (tty.c), sinon AppKit */
			if (s_fd[i].d == 0)
				s_fd[i].d = console (i);
		}
	__posix_inherit_init ();		/* canaux et memoire partagee donnes par le pere (ipc.c) */
}

/* posix_spawn (proc.c) : la description du descripteur fd (une reference de plus) et son
 * FD_CLOEXEC ; 0 si fd est libre */
struct __posix_ofd *__posix_fd_peek (int fd, int *cloexec)
{
	if (fd < 0 || fd >= POSIX_FD_MAX)
		return 0;
	__posix_lock (&s_fdLock);
	struct __posix_ofd *d = s_fd[fd].d;
	if (d)
	{
		__atomic_add_fetch (&d->refs, 1, __ATOMIC_ACQ_REL);
		*cloexec = s_fd[fd].cloexec;
	}
	__posix_unlock (&s_fdLock);
	return d;
}

void (*__posix_fd_closing) (int fd);

/* d (its reference moves in) at descriptor fd, replacing what was there -> fd, or -1 (EBADF). */
int __posix_fd_place (struct __posix_ofd *d, int fd, int cloexec)
{
	if (fd < 0 || fd >= POSIX_FD_MAX)
	{
		__posix_fd_put (d);
		return POSIX_ERR (EBADF);
	}
	if (__posix_fd_closing)
		__posix_fd_closing (fd);
	__posix_lock (&s_fdLock);
	struct __posix_ofd *old = s_fd[fd].d;
	s_fd[fd].d = d;
	s_fd[fd].cloexec = cloexec;
	__posix_unlock (&s_fdLock);
	if (old)
		__posix_fd_put (old);
	return fd;
}


struct __posix_ofd *__posix_fd_get (int fd)
{
	if (!s_inited)
		__posix_fd_init ();
	if (fd < 0 || fd >= POSIX_FD_MAX)
	{
		errno = EBADF;
		return 0;
	}
	__posix_lock (&s_fdLock);
	struct __posix_ofd *d = s_fd[fd].d;
	if (d)
		__atomic_add_fetch (&d->refs, 1, __ATOMIC_ACQ_REL);
	__posix_unlock (&s_fdLock);
	if (d == 0)
		errno = EBADF;
	return d;
}

void __posix_fd_put (struct __posix_ofd *d)
{
	if (d && __atomic_sub_fetch (&d->refs, 1, __ATOMIC_ACQ_REL) == 0)
		__posix_ofd_release (d);
}

/* Le chemin absolu d'un fichier ou d'un dossier ouvert (readlink de /proc/self/fd/N dans l'hote Linux) ;
   0 si le descripteur n'en a pas (tube, socket, console). */
char *__posix_fd_path (int fd, char *buf, size_t cap)
{
	struct __posix_ofd *d = __posix_fd_get (fd);
	char *r = 0;
	if (d && (d->type == POSIX_FD_FILE || d->type == POSIX_FD_DIR) && d->path && d->path[0] == '/'
		&& strlen (d->path) < cap)
	{
		strcpy (buf, d->path);
		r = buf;
	}
	__posix_fd_put (d);
	return r;
}

int __posix_fd_install (struct __posix_ofd *d, int min, int cloexec)
{
	if (!s_inited)
		__posix_fd_init ();
	if (min < 0)
		min = 0;
	__posix_lock (&s_fdLock);
	for (int i = min; i < POSIX_FD_MAX; i++)
		if (s_fd[i].d == 0)
		{
			s_fd[i].d = d;
			s_fd[i].cloexec = cloexec;
			__posix_unlock (&s_fdLock);
			return i;
		}
	__posix_unlock (&s_fdLock);
	__posix_fd_put (d);
	errno = EMFILE;
	return -1;
}

int __posix_fd_close (int fd)
{
	if (!s_inited)
		__posix_fd_init ();
	if (fd < 0 || fd >= POSIX_FD_MAX)
		return POSIX_ERR (EBADF);
	if (__posix_fd_closing)		/* (avant de rendre le numero : un autre thread peut le reprendre) */
		__posix_fd_closing (fd);
	__posix_lock (&s_fdLock);
	struct __posix_ofd *d = s_fd[fd].d;
	s_fd[fd].d = 0;
	s_fd[fd].cloexec = 0;
	__posix_unlock (&s_fdLock);
	if (d == 0)
		return POSIX_ERR (EBADF);
	locks_on_close (d);
	int r = 0;
	if (__atomic_sub_fetch (&d->refs, 1, __ATOMIC_ACQ_REL) == 0)
		r = __posix_ofd_release (d);
	return r;
}

int __posix_fd_cloexec (int fd, int set)
{
	if (fd < 0 || fd >= POSIX_FD_MAX)
		return POSIX_ERR (EBADF);
	__posix_lock (&s_fdLock);
	int r = -1;
	if (s_fd[fd].d)
	{
		r = s_fd[fd].cloexec;
		if (set >= 0)
			s_fd[fd].cloexec = set;
	}
	__posix_unlock (&s_fdLock);
	if (r < 0)
		errno = EBADF;
	return r;
}


/* un autre descripteur de ce process a-t-il le meme fichier ouvert ? (file.c : sa taille vient
 * alors aussi de vfs, les ecritures de l'autre n'etant pas vues par le descripteur d'AppKit) */
int __posix_path_shared (struct __posix_ofd *me)
{
	int r = 0;
	__posix_lock (&s_fdLock);
	for (int i = 0; i < POSIX_FD_MAX && !r; i++)
	{
		struct __posix_ofd *d = s_fd[i].d;
		if (d && d != me && d->type == POSIX_FD_FILE && d->path && me->path && strcasecmp (d->path, me->path) == 0)
			r = 1;
	}
	__posix_unlock (&s_fdLock);
	return r;
}

/* ---- unlink d'un fichier ouvert ---- */
#define UNLINK_MAX	16
static char *s_unlinked[UNLINK_MAX];

int __posix_unlink_defer (const char *abs)
{
	int n = 0;
	__posix_lock (&s_fdLock);
	for (int i = 0; i < POSIX_FD_MAX; i++)
	{
		struct __posix_ofd *d = s_fd[i].d;
		if (d && d->type == POSIX_FD_FILE && d->path && strcasecmp (d->path, abs) == 0)
		{
			d->unlinked = 1;
			n++;
		}
	}
	if (n)
	{
		int k;
		for (k = 0; k < UNLINK_MAX; k++)
			if (s_unlinked[k] && strcasecmp (s_unlinked[k], abs) == 0)
				break;
		if (k == UNLINK_MAX)
			for (k = 0; k < UNLINK_MAX; k++)
				if (s_unlinked[k] == 0)
				{
					s_unlinked[k] = strdup (abs);
					break;
				}
		if (k == UNLINK_MAX)
			n = 0;				/* (liste pleine : efface tout de suite) */
	}
	__posix_unlock (&s_fdLock);
	return n != 0;
}

int __posix_unlink_pending (const char *abs)
{
	int r = 0;
	__posix_lock (&s_fdLock);
	for (int k = 0; k < UNLINK_MAX; k++)
		if (s_unlinked[k] && strcasecmp (s_unlinked[k], abs) == 0)
			r = 1;
	__posix_unlock (&s_fdLock);
	return r;
}

void __posix_unlink_last_close (const char *abs)
{
	int still = 0;
	__posix_lock (&s_fdLock);
	for (int i = 0; i < POSIX_FD_MAX; i++)
	{
		struct __posix_ofd *d = s_fd[i].d;
		if (d && d->type == POSIX_FD_FILE && d->unlinked && d->path && strcasecmp (d->path, abs) == 0)
			still = 1;
	}
	int k = -1;
	if (!still)
		for (k = 0; k < UNLINK_MAX; k++)
			if (s_unlinked[k] && strcasecmp (s_unlinked[k], abs) == 0)
				break;
	char *path = 0;
	if (k >= 0 && k < UNLINK_MAX)
	{
		path = s_unlinked[k];
		s_unlinked[k] = 0;
	}
	__posix_unlock (&s_fdLock);
	if (path)
	{
		__armpi_fsys (SYS_UNLINK, (long) path, 0, 0);
		free (path);
	}
}

/* ---- dup ---- */
int dup (int fd)
{
	struct __posix_ofd *d = __posix_fd_get (fd);
	if (d == 0)
		return -1;
	return __posix_fd_install (d, 0, 0);		/* (the reference moves to the new fd) */
}

int dup3 (int fd, int fd2, int flags)
{
	if (fd2 < 0 || fd2 >= POSIX_FD_MAX)
		return POSIX_ERR (EBADF);
	if (fd == fd2)
		return POSIX_ERR (EINVAL);
	struct __posix_ofd *d = __posix_fd_get (fd);
	if (d == 0)
		return -1;
	__posix_lock (&s_fdLock);
	struct __posix_ofd *old = s_fd[fd2].d;
	s_fd[fd2].d = d;
	s_fd[fd2].cloexec = (flags & O_CLOEXEC) != 0;
	__posix_unlock (&s_fdLock);
	if (old)
		__posix_fd_put (old);
	return fd2;
}

int dup2 (int fd, int fd2)
{
	if (fd == fd2)
	{
		struct __posix_ofd *d = __posix_fd_get (fd);
		if (d == 0)
			return -1;
		__posix_fd_put (d);
		return fd2;
	}
	return dup3 (fd, fd2, 0);
}

/* ---- verrous de fichiers : V_LOCK de vfs (src/svc/vfs/locks.c ; docs/etude/BASE-DE-DONNEES.md §3) ----
 * Les verrous d'octets de POSIX, tenus par vfs pour tout le systeme : par process, par chemin du fichier.
 * Fermer un descripteur du fichier rend tous les verrous du process sur ce fichier (POSIX). flock et lockf
 * passent par eux : flock verrouille tout le fichier au nom du process (pas de la description, comme BSD :
 * deux open du meme fichier dans un process ne se genent pas). Un vfs d'avant V_LOCK (E_INVAL) : tout est
 * accorde, comme avant. */
#define LK_WAIT		1
#define LK_TEST		2
#define LK_CLOSE	4
#define E_AGAIN_V	-11
#define E_INVAL_V	-22
#define E_DEADLK_V	-35
#define E_NOLCK_V	-37
static volatile int s_locks_used;		/* un verrou a ete pose : close previent vfs */

static long lock_call (const char *path, int type, long long start, long long len, int flags, struct __armpi_msg *m)
{
	size_t n = strlen (path);
	if (n >= sizeof m->data)
		return -36;
	memset (m, 0, sizeof *m);
	m->op = V_LOCK;
	m->a = type;
	m->b = start;
	m->c = len;
	m->d = flags;
	memcpy (m->data, path, n + 1);
	m->len = (unsigned) n + 1;
	return __armpi_vfs_call (m);
}

static int lock_err (long r)
{
	switch (r)
	{
	case E_AGAIN_V:	return POSIX_ERR (EAGAIN);
	case E_DEADLK_V:	return POSIX_ERR (EDEADLK);
	case E_NOLCK_V:	return POSIX_ERR (ENOLCK);
	default:	return (int) POSIX_SYS (r);
	}
}

/* (verrou de la description non tenu) genre 0 rendre, 1 lecture, 2 ecriture sur [start, start + len[ (len 0 :
 * jusqu'au bout) ; wait : attendre ; -> 0, ou -1 et errno */
static int lock_range (struct __posix_ofd *d, int type, long long start, long long len, int wait)
{
	struct __armpi_msg m;
	for (;;)
	{
		long r = lock_call (d->path, type, start, len, wait ? LK_WAIT : 0, &m);
		if (r == E_AGAIN_V && wait && m.d == 1)	/* (vfs rend la main au bout de 20 s : on redemande) */
			continue;
		if (r == E_INVAL_V)			/* (vfs d'avant V_LOCK : accorde) */
			return 0;
		if (r < 0)
			return lock_err (r);
		if (type)
			s_locks_used = 1;
		return 0;
	}
}

static int posix_lock (int fd, struct __posix_ofd *d, int cmd, struct flock *fl)
{
	if (fl == 0)
		return POSIX_ERR (EFAULT);
	if (d->type != POSIX_FD_FILE || d->path == 0)
		return POSIX_ERR (EINVAL);
	int type = fl->l_type == F_RDLCK ? 1 : fl->l_type == F_WRLCK ? 2 : fl->l_type == F_UNLCK ? 0 : -1;
	if (type < 0)
		return POSIX_ERR (EINVAL);
	int acc = d->flags & O_ACCMODE;
	if (cmd != F_GETLK && ((type == 1 && acc == O_WRONLY) || (type == 2 && acc == O_RDONLY)))
		return POSIX_ERR (EBADF);
	long long base = 0;
	if (fl->l_whence == SEEK_CUR)
		base = lseek (fd, 0, SEEK_CUR);
	else if (fl->l_whence == SEEK_END)
	{
		struct stat st;
		base = fstat (fd, &st) == 0 ? (long long) st.st_size : -1;
	}
	else if (fl->l_whence != SEEK_SET)
		return POSIX_ERR (EINVAL);
	if (base < 0)
		return -1;
	long long start = base + fl->l_start, len = fl->l_len;
	if (len < 0)
	{
		start += len;
		len = -len;
	}
	if (start < 0)
		return POSIX_ERR (EINVAL);
	if (cmd != F_GETLK)
		return lock_range (d, type, start, len, cmd == F_SETLKW);
	struct __armpi_msg m;
	long r = lock_call (d->path, type ? type : 2, start, len, LK_TEST, &m);
	if (r == E_INVAL_V || (r == 0 && m.a == 0))
	{
		fl->l_type = F_UNLCK;
		return 0;
	}
	if (r < 0)
		return lock_err (r);
	fl->l_type = m.a == 1 ? F_RDLCK : F_WRLCK;
	fl->l_whence = SEEK_SET;
	fl->l_start = m.b;
	fl->l_len = m.c;
	fl->l_pid = (pid_t) m.d;
	return 0;
}

/* close d'un descripteur de fichier : les verrous du process sur ce fichier sont rendus (POSIX) */
static void locks_on_close (struct __posix_ofd *d)
{
	if (!s_locks_used || d->type != POSIX_FD_FILE || d->path == 0)
		return;
	struct __armpi_msg m;
	lock_call (d->path, 0, 0, 0, LK_CLOSE, &m);
}

/* ---- fcntl ---- */
int fcntl (int fd, int cmd, ...)
{
	va_list ap;
	va_start (ap, cmd);
	long arg = va_arg (ap, long);
	va_end (ap);

	struct __posix_ofd *d = __posix_fd_get (fd);
	if (d == 0)
		return -1;
	int r = 0;
	switch (cmd)
	{
	case F_DUPFD:
	case F_DUPFD_CLOEXEC:
		__atomic_add_fetch (&d->refs, 1, __ATOMIC_ACQ_REL);
		r = __posix_fd_install (d, (int) arg, cmd == F_DUPFD_CLOEXEC);
		break;
	case F_GETFD:
		r = __posix_fd_cloexec (fd, -1) > 0 ? FD_CLOEXEC : 0;
		break;
	case F_SETFD:
		__posix_fd_cloexec (fd, (arg & FD_CLOEXEC) != 0);
		break;
	case F_GETFL:
		r = d->flags;
		break;
	case F_SETFL:
	{
		/* O_NONBLOCK : garde dans la description (tubes et sockets le lisent a chaque appel) */
		int keep = d->flags & ~(O_APPEND | O_NONBLOCK);
		d->flags = keep | (int) (arg & (O_APPEND | O_NONBLOCK));
		break;
	}
	case F_ADD_SEALS:				/* memfd_create (ipc.c) */
	case F_GET_SEALS:
		r = d->type == POSIX_FD_SHM ? __posix_shm_seals (d, cmd == F_ADD_SEALS, (int) arg) : POSIX_ERR (EINVAL);
		break;
	case F_GETLK:
	case F_SETLK:
	case F_SETLKW:
		r = posix_lock (fd, d, cmd, (struct flock *) arg);
		break;
	case F_GETOWN:
	case F_SETOWN:
		break;
	default:
		r = POSIX_ERR (EINVAL);
	}
	__posix_fd_put (d);
	return r;
}

int _fcntl (int fd, int cmd, int arg) { return fcntl (fd, cmd, (long) arg); }

int flock (int fd, int op)
{
	struct __posix_ofd *d = __posix_fd_get (fd);
	if (d == 0)
		return -1;
	int r;
	int what = op & ~LOCK_NB_V;
	if (d->type != POSIX_FD_FILE || d->path == 0)
		r = POSIX_ERR (EINVAL);
	else if (what == LOCK_SH_V || what == LOCK_EX_V || what == LOCK_UN_V)
	{
		r = lock_range (d, what == LOCK_SH_V ? 1 : what == LOCK_EX_V ? 2 : 0, 0, 0, !(op & LOCK_NB_V));
		if (r < 0 && errno == EAGAIN)
			errno = EWOULDBLOCK;
	}
	else
		r = POSIX_ERR (EINVAL);
	__posix_fd_put (d);
	return r;
}

/* lockf : un verrou d'ecriture de la position courante sur len octets (0 : jusqu'au bout ; negatif : avant) */
int lockf (int fd, int cmd, off_t len)
{
	struct flock fl;
	memset (&fl, 0, sizeof fl);
	fl.l_whence = SEEK_CUR;
	fl.l_start = 0;
	fl.l_len = len;
	switch (cmd)
	{
	case F_ULOCK:
		fl.l_type = F_UNLCK;
		return fcntl (fd, F_SETLK, &fl);
	case F_LOCK:
		fl.l_type = F_WRLCK;
		return fcntl (fd, F_SETLKW, &fl);
	case F_TLOCK:
		fl.l_type = F_WRLCK;
		return fcntl (fd, F_SETLK, &fl);
	case F_TEST:
		fl.l_type = F_WRLCK;
		if (fcntl (fd, F_GETLK, &fl) < 0)
			return -1;
		if (fl.l_type == F_UNLCK || fl.l_pid == getpid ())
			return 0;
		return POSIX_ERR (EACCES);
	default:
		return POSIX_ERR (EINVAL);
	}
}

int getdtablesize (void) { return POSIX_FD_MAX; }

/* ---- pipes ---- */
int pipe2 (int fds[2], int flags)
{
	/* un tube de vfs (V_PIPE) : deux poignees, un bout de lecture, un d'ecriture */
	struct __armpi_msg m;
	memset (&m, 0, 48);
	m.op = V_PIPE;
	long e = __armpi_vfs_call (&m);
	if (e < 0)
		return POSIX_SYS (e);
	struct __posix_ofd *r = __posix_ofd_new (POSIX_FD_PIPE_R, O_RDONLY | (flags & O_NONBLOCK));
	struct __posix_ofd *w = __posix_ofd_new (POSIX_FD_PIPE_W, O_WRONLY | (flags & O_NONBLOCK));
	if (r == 0 || w == 0)
	{
		if (r)
			__posix_ofd_unlink (r);
		if (w)
			__posix_ofd_unlink (w);
		free (r);
		free (w);
		__posix_pipe_close (m.a);
		__posix_pipe_close (m.b);
		return POSIX_ERR (ENOMEM);
	}
	r->h = m.a;
	w->h = m.b;
	int a = __posix_fd_install (r, 0, (flags & O_CLOEXEC) != 0);
	if (a < 0)
	{
		__posix_fd_put (w);
		return -1;
	}
	int b = __posix_fd_install (w, 0, (flags & O_CLOEXEC) != 0);
	if (b < 0)
	{
		__posix_fd_close (a);
		return -1;
	}
	fds[0] = a;
	fds[1] = b;
	return 0;
}

int pipe (int fds[2]) { return pipe2 (fds, 0); }

int mkfifo (const char *path, mode_t mode) { (void) path; (void) mode; return POSIX_ERR (ENOSYS); }
int mknod (const char *path, mode_t mode, dev_t dev) { (void) path; (void) mode; (void) dev; return POSIX_ERR (EPERM); }
