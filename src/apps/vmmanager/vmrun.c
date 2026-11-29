/*
 * vmrun.c -- Machines virtuelles : process, état des machines qui tournent, fichiers (vmrun.h).
 */
#include "vmrun.h"
#include "vmconfig.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <dirent.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#ifdef __armpi__
#include <armpi/syscall.h>
#endif

extern char **environ;

#ifndef SYS_HV
#define SYS_HV 0x9A			/* l'hyperviseur du noyau de Korin (op 31 : son état) */
#endif

int hv_state (void)
{
#ifdef __armpi__
	return (int) armpi_syscall (SYS_HV, 31, 0, 0, 0, 0, 0);
#else
	return -1;			/* (l'hôte de l'essai : pas d'hyperviseur de Korin) */
#endif
}

int hv_available (void)
{
	int st = hv_state ();
	return st == HV_AMDV || st == HV_VTX;
}

int vm_host_mb (void)
{
	long pages = sysconf (_SC_PHYS_PAGES), size = sysconf (_SC_PAGESIZE);
	if (pages <= 0 || size <= 0)
		return 0;
	return (int) ((long long) pages * size / (1024 * 1024));
}

int vm_host_cores (void)
{
	long n = sysconf (_SC_NPROCESSORS_ONLN);
	return n > 0 ? (int) n : 0;
}

/* ---- fichiers ----------------------------------------------------------------------------------------------- */

int vm_exists (const char *p)
{
	struct stat st;
	return p && *p && stat (p, &st) == 0;
}

int vm_is_dir (const char *p)
{
	struct stat st;
	return p && *p && stat (p, &st) == 0 && S_ISDIR (st.st_mode);
}

long long vm_file_size (const char *p)
{
	struct stat st;
	if (!p || !*p || stat (p, &st) != 0)
		return -1;
	return (long long) st.st_size;
}

int vm_copy_file (const char *src, const char *dst)
{
	int in = open (src, O_RDONLY);
	if (in < 0)
		return -1;
	int out = open (dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (out < 0)
	{
		close (in);
		return -1;
	}
	static char buf[65536];
	int ok = 1;
	for (;;)
	{
		ssize_t n = read (in, buf, sizeof buf);
		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
		{
			ok = n == 0;
			break;
		}
		for (ssize_t w = 0; w < n;)
		{
			ssize_t k = write (out, buf + w, (size_t) (n - w));
			if (k < 0 && errno == EINTR)
				continue;
			if (k <= 0)
			{
				ok = 0;
				break;
			}
			w += k;
		}
		if (!ok)
			break;
	}
	close (in);
	if (close (out) != 0)
		ok = 0;
	if (!ok)
		unlink (dst);
	return ok ? 0 : -1;
}

int vm_mkdirs (const char *path)
{
	char p[VM_PATH_MAX];
	snprintf (p, sizeof p, "%s", path);
	for (char *s = p + 1; *s; s++)
	{
		if (*s != '/')
			continue;
		*s = 0;
		if (!vm_is_dir (p) && mkdir (p, 0755) != 0 && errno != EEXIST)
			return -1;
		*s = '/';
	}
	if (!vm_is_dir (p) && mkdir (p, 0755) != 0 && errno != EEXIST)
		return -1;
	return 0;
}

int vm_tail (const char *path, char *out, size_t cap, int lines)
{
	if (!cap)
		return 0;
	out[0] = 0;
	FILE *f = fopen (path, "r");
	if (!f)
		return 0;
	static char buf[8192];
	fseek (f, 0, SEEK_END);
	long size = ftell (f);
	long from = size > (long) sizeof buf - 1 ? size - (long) sizeof buf + 1 : 0;
	fseek (f, from, SEEK_SET);
	size_t n = fread (buf, 1, sizeof buf - 1, f);
	fclose (f);
	buf[n] = 0;
	while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
		buf[--n] = 0;
	size_t s = n;
	for (int k = 0; s > 0; s--)
		if (buf[s - 1] == '\n' && ++k >= lines)
			break;
	snprintf (out, cap, "%s", buf + s);
	return (int) strlen (out);
}

/* ---- les process ------------------------------------------------------------------------------------------------ */

#ifdef __armpi__
/* le nom du process pid (SYS_PROCLIST_FROM : 64 octets par process, pid +0, nom +24) -> 1 trouvé */
static int proc_name (int pid, char *name, size_t cap)
{
	enum { SYS_PROCLIST_FROM_ = 0x1F, ENT = 8, MAXP = 128 };
	static unsigned long raw[MAXP * ENT];
	long n = 0, from = 0;
	for (;;)
	{
		long want = MAXP - n;
		if (want <= 0)
			break;
		long r = armpi_syscall (SYS_PROCLIST_FROM_, (long) (raw + n * ENT), want, from, 0, 0, 0);
		if (r <= 0)
			break;
		n += r;
		from = (long) (raw[(n - 1) * ENT] & 0xFFFF);
		if (r != want)
			break;
	}
	for (long i = 0; i < n; i++)
		if ((int) raw[i * ENT] == pid)
		{
			snprintf (name, cap, "%.32s", (const char *) (raw + i * ENT) + 24);
			return 1;
		}
	return 0;
}
#endif

#ifdef __armpi__
int vm_proc_stats (int pid, long long *runtime_ms, int *threads, long long *heap_kb)
{
	enum { SYS_THREAD_LIST_ = 0x2A, SYS_PROCLIST_FROM_ = 0x1F, ENT = 8, MAXP = 128 };
	static unsigned long tb[64 * 8];
	long n = armpi_syscall (SYS_THREAD_LIST_, pid, (long) tb, 64, 0, 0, 0);	/* (THL_* : tid +0, temps +32, ms) */
	if (n < 0)
		return -1;
	long long rt = 0;
	for (long i = 0; i < n; i++)
		rt += (long long) tb[i * 8 + 4];
	*runtime_ms = rt;
	*threads = (int) n;
	*heap_kb = -1;
	static unsigned long raw[MAXP * ENT];
	long k = 0, from = 0;
	for (;;)
	{
		long want = MAXP - k;
		if (want <= 0)
			break;
		long r = armpi_syscall (SYS_PROCLIST_FROM_, (long) (raw + k * ENT), want, from, 0, 0, 0);
		if (r <= 0)
			break;
		k += r;
		from = (long) (raw[(k - 1) * ENT] & 0xFFFF);
		if (r != want)
			break;
	}
	for (long i = 0; i < k; i++)
		if ((int) raw[i * ENT] == pid)
			*heap_kb = (long long) raw[i * ENT + 2];	/* (pid, threads, tas en Ko) */
	return 0;
}
#else
int vm_proc_stats (int pid, long long *runtime_ms, int *threads, long long *heap_kb)
{
	(void) pid; (void) runtime_ms; (void) threads; (void) heap_kb;
	return -1;
}
#endif

int vm_pid_alive (int pid)
{
	if (pid <= 0 || kill (pid, 0) != 0)
		return 0;
#ifdef __armpi__
	/* (un pid réutilisé par un autre programme : ce n'est plus la machine) */
	char name[40];
	if (proc_name (pid, name, sizeof name) && name[0] && !strstr (name, "qemu"))
		return 0;
#endif
	return 1;
}

int vm_reap (int pid, int *status)
{
	int st = 0;
	pid_t r = waitpid (pid, &st, WNOHANG);
	if (r == pid)
	{
		if (status)
			*status = WIFEXITED (st) ? WEXITSTATUS (st) : -1;
		return 1;
	}
	return 0;
}

int vm_spawn (char *const *argv, const char *log, int *pid)
{
	/* le journal vidé ici : l'ouverture du fils sous Korin est un ajout (proc.c, « Un fichier comme sortie ») */
	int fd = open (log, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd >= 0)
		close (fd);
	posix_spawn_file_actions_t fa;
	posix_spawn_file_actions_init (&fa);
	posix_spawn_file_actions_addopen (&fa, 0, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_addopen (&fa, 1, log, O_WRONLY | O_CREAT | O_APPEND, 0644);
	posix_spawn_file_actions_addopen (&fa, 2, log, O_WRONLY | O_CREAT | O_APPEND, 0644);
	pid_t p = 0;
	int r = posix_spawn (&p, argv[0], &fa, 0, argv, environ);
	posix_spawn_file_actions_destroy (&fa);
	if (r == 0 && pid)
		*pid = (int) p;
	return r;
}

int vm_tool (char *const *argv, char *out, size_t cap)
{
	if (cap)
		out[0] = 0;
	int fds[2];
	if (pipe (fds) != 0)
		return -errno;
	posix_spawn_file_actions_t fa;
	posix_spawn_file_actions_init (&fa);
	posix_spawn_file_actions_addopen (&fa, 0, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_adddup2 (&fa, fds[1], 1);
	posix_spawn_file_actions_adddup2 (&fa, fds[1], 2);
	posix_spawn_file_actions_addclose (&fa, fds[0]);
	pid_t p = 0;
	int r = posix_spawn (&p, argv[0], &fa, 0, argv, environ);
	posix_spawn_file_actions_destroy (&fa);
	close (fds[1]);
	if (r != 0)
	{
		close (fds[0]);
		return -r;
	}
	size_t n = 0;
	char tmp[1024];
	for (;;)
	{
		ssize_t k = read (fds[0], tmp, sizeof tmp);
		if (k < 0 && errno == EINTR)
			continue;
		if (k <= 0)
			break;
		for (ssize_t i = 0; i < k && cap && n + 1 < cap; i++)
			out[n++] = tmp[i];
	}
	if (cap)
		out[n] = 0;
	close (fds[0]);
	int st = 0;
	while (waitpid (p, &st, 0) < 0 && errno == EINTR)
		;
	if (WIFEXITED (st))
		return WEXITSTATUS (st);
	return 128;
}

/* ---- les machines qui tournent ---------------------------------------------------------------------------------- */

void vm_run_key (const char *dir, char *out, size_t cap)
{
	const char *b = dir;
	for (const char *s = dir; *s; s++)
		if (*s == '/' && s[1])
			b = s + 1;
	size_t n = 0;
	for (; *b && *b != '/' && n + 1 < cap; b++)
	{
		unsigned char ch = (unsigned char) *b;
		int ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '.'
			 || ch == '-' || ch == '_';
		out[n++] = ok ? (char) ch : '_';
	}
	if (!n && cap > 2)
		out[n++] = '_';
	out[n] = 0;
}

const char *vm_run_dir (void)
{
	const char *d = getenv ("VMMANAGER_RUN_DIR");	/* (l'essai sur l'hôte : un dossier à lui) */
	return d && *d ? d : VM_RUN_DIR;
}

static void run_path (const char *dir, char *out, size_t cap)
{
	char key[96];
	vm_run_key (dir, key, sizeof key);
	snprintf (out, cap, "%s/%s.run", vm_run_dir (), key);
}

/* lit un .run (sans vérifier le process) -> 0 */
static int run_load (const char *path, struct vm_run *r)
{
	memset (r, 0, sizeof *r);
	FILE *f = fopen (path, "r");
	if (!f)
		return -1;
	char line[400];
	while (fgets (line, sizeof line, f))
	{
		char *eq = strchr (line, '=');
		if (!eq)
			continue;
		*eq = 0;
		char *v = eq + 1;
		while (*v == ' ')
			v++;
		size_t l = strlen (v);
		while (l && (v[l - 1] == '\n' || v[l - 1] == '\r'))
			v[--l] = 0;
		char *k = line;
		l = strlen (k);
		while (l && k[l - 1] == ' ')
			k[--l] = 0;
		if (!strcmp (k, "pid")) r->pid = atoi (v);
		else if (!strcmp (k, "port")) r->port = atoi (v);
		else if (!strcmp (k, "started")) r->started = atol (v);
		else if (!strcmp (k, "dir")) snprintf (r->dir, sizeof r->dir, "%s", v);
	}
	fclose (f);
	return r->pid > 0 ? 0 : -1;
}

int vm_run_read (const char *dir, struct vm_run *r)
{
	char p[VM_PATH_MAX];
	run_path (dir, p, sizeof p);
	if (run_load (p, r) != 0)
		return -1;
	if (strcmp (r->dir, dir) != 0)		/* (une autre machine au dossier du même nom) */
		return -1;
	if (!vm_pid_alive (r->pid))
	{
		vm_reap (r->pid, 0);
		unlink (p);
		return -1;
	}
	return 0;
}

int vm_run_write (const char *dir, const struct vm_run *r)
{
	if (vm_mkdirs (vm_run_dir ()) != 0)
		return -1;
	char p[VM_PATH_MAX];
	run_path (dir, p, sizeof p);
	FILE *f = fopen (p, "w");
	if (!f)
		return -1;
	fprintf (f, "# une machine qui tourne (Machines virtuelles)\npid = %d\nport = %d\nstarted = %ld\ndir = %s\n",
		 r->pid, r->port, r->started, dir);
	return fclose (f) == 0 ? 0 : -1;
}

void vm_run_remove (const char *dir)
{
	char p[VM_PATH_MAX];
	run_path (dir, p, sizeof p);
	unlink (p);
}

/* quelqu'un écoute-t-il sur ce port de 127.0.0.1 ? */
static int port_busy (int port)
{
	int fd = socket (AF_INET, SOCK_STREAM, 0);
	if (fd < 0)
		return 0;
	struct sockaddr_in a;
	memset (&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons ((unsigned short) port);
	a.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
	int r = connect (fd, (struct sockaddr *) &a, sizeof a) == 0;
	close (fd);
	return r;
}

int vm_run_free_port (void)
{
	static unsigned char used[1000];
	memset (used, 0, sizeof used);
	DIR *d = opendir (vm_run_dir ());
	if (d)
	{
		for (struct dirent *e; (e = readdir (d));)
		{
			size_t l = strlen (e->d_name);
			if (l < 5 || strcmp (e->d_name + l - 4, ".run"))
				continue;
			char p[VM_PATH_MAX];
			struct vm_run r;
			snprintf (p, sizeof p, "%s/%s", vm_run_dir (), e->d_name);
			if (run_load (p, &r) == 0 && vm_pid_alive (r.pid) && r.port >= VM_QMP_BASE && r.port < VM_QMP_BASE + 1000)
				used[r.port - VM_QMP_BASE] = 1;
		}
		closedir (d);
	}
	for (int n = 0; n < 1000; n++)
		if (!used[n] && !port_busy (VM_QMP_BASE + n))
			return VM_QMP_BASE + n;
	return -1;
}
