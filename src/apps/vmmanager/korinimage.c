/*
 * korinimage.c -- Machines virtuelles : le disque d'une machine Korin OS fait depuis le système qui tourne
 * (korinimage.h). Trois couches : la sortie (qcow2 ou brut), la table GPT (src/lib/gpt, par gpt_inc.c), le
 * volume FAT32 (l'arbre lu, les clusters donnés d'un seul tenant, puis tout écrit dans l'ordre du disque).
 */
#include "korinimage.h"
#include "../../lib/gpt/gpt.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#ifdef __armpi__
#include <armpi/syscall.h>
#else
#include <sys/statvfs.h>
#endif

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

#define SECTOR 512
#define MIB_SECTORS 2048ull
#define LABEL "KORIN OS"

static void scpy (char *d, const char *s, size_t cap) { snprintf (d, cap, "%s", s ? s : ""); }

static void st16 (u8 *p, u64 v) { p[0] = (u8) v; p[1] = (u8) (v >> 8); }
static void st32 (u8 *p, u64 v) { st16 (p, v); st16 (p + 2, v >> 16); }
static void be32 (u8 *p, u64 v) { p[0] = (u8) (v >> 24); p[1] = (u8) (v >> 16); p[2] = (u8) (v >> 8); p[3] = (u8) v; }
static void be64 (u8 *p, u64 v) { be32 (p, v >> 32); be32 (p + 4, v); }

static void join (char *o, size_t cap, const char *a, const char *b)
{
	size_t l = strlen (a);
	if (l && a[l - 1] == '/')
		snprintf (o, cap, "%s%s", a, b);
	else
		snprintf (o, cap, "%s/%s", a, b);
}

/* ==== la sortie : qcow2 (seuls les clusters non nuls sont écrits) ou brut ======================================= */

#define QC_BITS 16
#define QC_SIZE (1u << QC_BITS)			/* 64 Kio */
#define QC_L2 (QC_SIZE / 8)			/* entrées par table L2 */
#define QC_RC (QC_SIZE / 2)			/* compteurs (16 bits) par bloc */
#define QC_COPIED (1ull << 63)

struct out
{
	int fd, qcow;
	u64 vsize;				/* taille du disque (octets) */
	/* qcow2 */
	u64 *map;				/* cluster du disque -> cluster du fichier (0 : pas écrit) */
	u64 nclusters, next;			/* clusters du disque ; prochain cluster libre du fichier */
	u64 cur;				/* le cluster du disque en cache (-1 : aucun) */
	int dirty;
	u8 *cache;
};

static long out_open (struct out *o, const char *path, u64 vsize, int qcow)
{
	memset (o, 0, sizeof *o);
	o->fd = open (path, O_RDWR | O_CREAT | O_TRUNC, 0644);
	if (o->fd < 0)
		return -errno;
	o->qcow = qcow;
	o->vsize = vsize;
	o->cur = (u64) -1;
	if (qcow)
	{
		o->nclusters = (vsize + QC_SIZE - 1) / QC_SIZE;
		o->map = (u64 *) calloc (o->nclusters, sizeof (u64));
		o->cache = (u8 *) malloc (QC_SIZE);
		if (!o->map || !o->cache)
			return -ENOMEM;
		o->next = 1;				/* (le cluster 0 : l'en-tête) */
	}
	return 0;
}

static long pwrite_all (int fd, const void *b, u64 n, u64 off)
{
	const u8 *p = (const u8 *) b;
	while (n)
	{
		ssize_t k = pwrite (fd, p, n, (off_t) off);
		if (k < 0 && errno == EINTR)
			continue;
		if (k <= 0)
			return k < 0 ? -errno : -EIO;
		p += k;
		n -= (u64) k;
		off += (u64) k;
	}
	return 0;
}

static int all_zero (const u8 *p, u64 n)
{
	for (u64 i = 0; i < n; i += 8)
		if (*(const u64 *) (p + i))
			return 0;
	return 1;
}

static long qc_flush (struct out *o)
{
	if (o->cur == (u64) -1 || !o->dirty)
		return 0;
	o->dirty = 0;
	u64 h = o->map[o->cur];
	if (!h)
	{
		if (all_zero (o->cache, QC_SIZE))	/* (un cluster nul n'est pas écrit : il se lit à zéro) */
			return 0;
		h = o->map[o->cur] = o->next++;
	}
	return pwrite_all (o->fd, o->cache, QC_SIZE, h * QC_SIZE);
}

static long qc_load (struct out *o, u64 c)
{
	if (c == o->cur)
		return 0;
	long r = qc_flush (o);
	if (r < 0)
		return r;
	o->cur = c;
	if (o->map[c])
	{
		ssize_t k = pread (o->fd, o->cache, QC_SIZE, (off_t) (o->map[c] * QC_SIZE));
		if (k != QC_SIZE)
			return -EIO;
	}
	else
		memset (o->cache, 0, QC_SIZE);
	return 0;
}

static long out_write (struct out *o, u64 off, const void *buf, u64 n)
{
	if (off + n > o->vsize)
		return -EINVAL;
	if (!o->qcow)
		return pwrite_all (o->fd, buf, n, off);
	const u8 *p = (const u8 *) buf;
	while (n)
	{
		u64 c = off / QC_SIZE, in = off % QC_SIZE, k = QC_SIZE - in;
		if (k > n)
			k = n;
		long r = qc_load (o, c);
		if (r < 0)
			return r;
		memcpy (o->cache + in, p, k);
		o->dirty = 1;
		p += k;
		off += k;
		n -= k;
	}
	return 0;
}

/* la fin : qcow2 : les tables L2, L1, les compteurs, l'en-tête ; brut : la taille */
static long out_finish (struct out *o)
{
	if (!o->qcow)
		return ftruncate (o->fd, (off_t) o->vsize) == 0 ? 0 : -errno;
	long r = qc_flush (o);
	if (r < 0)
		return r;
	u64 data_end = o->next;				/* clusters 1 .. data_end - 1 : les données */
	u64 l1_size = (o->nclusters + QC_L2 - 1) / QC_L2;
	u64 nl2 = 0;
	for (u64 i = 0; i < l1_size; i++)
	{
		u64 a = i * QC_L2, b = a + QC_L2 < o->nclusters ? a + QC_L2 : o->nclusters;
		for (u64 c = a; c < b; c++)
			if (o->map[c]) { nl2++; break; }
	}
	u64 l1_cl = (l1_size * 8 + QC_SIZE - 1) / QC_SIZE;
	if (!l1_cl)
		l1_cl = 1;
	/* les compteurs : une table, des blocs ; leur nombre dépend du total (point fixe) */
	u64 rb = 1, rt = 1, total;
	for (;;)
	{
		total = data_end + nl2 + l1_cl + rt + rb;
		u64 nrb = (total + QC_RC - 1) / QC_RC, nrt = (nrb * 8 + QC_SIZE - 1) / QC_SIZE;
		if (nrb == rb && nrt == rt)
			break;
		rb = nrb;
		rt = nrt;
	}
	u64 l2_at = data_end, l1_at = l2_at + nl2, rt_at = l1_at + l1_cl, rb_at = rt_at + rt;
	u8 *buf = (u8 *) calloc (1, QC_SIZE);
	u8 *l1 = (u8 *) calloc (l1_cl, QC_SIZE);
	if (!buf || !l1)
		return -ENOMEM;
	u64 k = 0;
	for (u64 i = 0; i < l1_size; i++)
	{
		u64 a = i * QC_L2, b = a + QC_L2 < o->nclusters ? a + QC_L2 : o->nclusters;
		int used = 0;
		memset (buf, 0, QC_SIZE);
		for (u64 c = a; c < b; c++)
			if (o->map[c])
			{
				be64 (buf + (c - a) * 8, (o->map[c] * QC_SIZE) | QC_COPIED);
				used = 1;
			}
		if (!used)
			continue;
		u64 at = l2_at + k++;
		be64 (l1 + i * 8, (at * QC_SIZE) | QC_COPIED);
		if ((r = pwrite_all (o->fd, buf, QC_SIZE, at * QC_SIZE)) < 0)
			break;
	}
	if (r >= 0)
		r = pwrite_all (o->fd, l1, l1_cl * QC_SIZE, l1_at * QC_SIZE);
	/* la table des compteurs, puis les blocs : chaque cluster du fichier compte 1 */
	if (r >= 0)
	{
		u8 *t = (u8 *) calloc (rt, QC_SIZE);
		if (!t)
			r = -ENOMEM;
		for (u64 i = 0; t && i < rb; i++)
			be64 (t + i * 8, (rb_at + i) * QC_SIZE);
		if (t && r >= 0)
			r = pwrite_all (o->fd, t, rt * QC_SIZE, rt_at * QC_SIZE);
		free (t);
		for (u64 i = 0; r >= 0 && i < rb; i++)
		{
			memset (buf, 0, QC_SIZE);
			for (u64 j = 0; j < QC_RC; j++)
				if (i * QC_RC + j < total)
					buf[j * 2 + 1] = 1;	/* (16 bits, gros-boutiste) */
			r = pwrite_all (o->fd, buf, QC_SIZE, (rb_at + i) * QC_SIZE);
		}
	}
	/* l'en-tête (version 2) */
	if (r >= 0)
	{
		memset (buf, 0, QC_SIZE);
		memcpy (buf, "QFI\xfb", 4);
		be32 (buf + 4, 2);
		be32 (buf + 20, QC_BITS);
		be64 (buf + 24, o->vsize);
		be32 (buf + 36, (u32) l1_size);
		be64 (buf + 40, l1_at * QC_SIZE);
		be64 (buf + 48, rt_at * QC_SIZE);
		be32 (buf + 56, (u32) rt);
		r = pwrite_all (o->fd, buf, QC_SIZE, 0);
	}
	free (buf);
	free (l1);
	return r;
}

static void out_close (struct out *o)
{
	if (o->fd >= 0)
		close (o->fd);
	free (o->map);
	free (o->cache);
	o->fd = -1;
	o->map = 0;
	o->cache = 0;
}

/* ==== l'arbre ===================================================================================================== */

struct node
{
	char *name;
	char *src;				/* le fichier à recopier (0 : un dossier, ou un contenu donné) */
	const char *data;			/* un contenu fait ici (etc/users.ini...) */
	long long size;
	long mtime;
	struct node *child, *last, *next;
	u32 first, ncl;				/* ses clusters */
	u8 dir;
};

struct arena { char *p; size_t left; void *blocks[4096]; int nb; };

static void *aalloc (struct arena *a, size_t n)
{
	n = (n + 7) & ~(size_t) 7;
	if (n > a->left)
	{
		size_t sz = n > (1 << 20) ? n : (1 << 20);
		if (a->nb >= 4096)
			return 0;
		a->p = (char *) calloc (1, sz);
		if (!a->p)
			return 0;
		a->blocks[a->nb++] = a->p;
		a->left = sz;
	}
	void *r = a->p;
	a->p += n;
	a->left -= n;
	return r;
}

static char *astr (struct arena *a, const char *s)
{
	size_t n = strlen (s) + 1;
	char *d = (char *) aalloc (a, n);
	if (d)
		memcpy (d, s, n);
	return d;
}

static void afree (struct arena *a)
{
	for (int i = 0; i < a->nb; i++)
		free (a->blocks[i]);
	memset (a, 0, sizeof *a);
}

struct ctx
{
	struct kimg_job *j;
	struct arena ar;
	struct node *root;
	long long bytes;			/* le contenu des fichiers */
	long nodes;
	/* les fichiers exécutables hors des règles (le futur /.exec) */
	char *exec;
	size_t exec_len, exec_cap;
	char rules[32][128];			/* les dossiers de /etc/exec.txt */
	int nrules;
	/* FAT32 */
	u64 part_start, sectors, spc, fatsz, data_start, clusters, next;
	u8 *eoc;				/* le dernier cluster de chaque chaîne (un bit par cluster) */
	struct out o;
	u8 *buf;				/* 64 Kio */
	FILE *skipf;				/* les fichiers sautés (job->skiplog) */
};

/* un fichier sauté : compté, noté avec la raison */
static void skip_note (struct ctx *c, const char *path, const char *why)
{
	c->j->skipped++;
	if (!c->skipf && c->j->skiplog[0])
		c->skipf = fopen (c->j->skiplog, "w");
	if (c->skipf)
		fprintf (c->skipf, "%s : %s\n", path, why);
}

static struct node *node_add (struct ctx *c, struct node *parent, const char *name, int dir)
{
	struct node *n = (struct node *) aalloc (&c->ar, sizeof *n);
	if (!n || !(n->name = astr (&c->ar, name)))
		return 0;
	n->dir = (u8) dir;
	n->mtime = (long) time (0);
	if (parent)
	{
		if (parent->last)
			parent->last->next = n;
		else
			parent->child = n;
		parent->last = n;
	}
	c->nodes++;
	return n;
}

static struct node *node_find (struct node *parent, const char *name)
{
	for (struct node *n = parent->child; n; n = n->next)
		if (!strcasecmp (n->name, name))
			return n;
	return 0;
}

static struct node *node_dir (struct ctx *c, struct node *parent, const char *name)
{
	struct node *n = node_find (parent, name);
	if (n)
		return n->dir ? n : 0;
	return node_add (c, parent, name, 1);
}

/* rel est-il couvert par les règles de vfs (bin, sbin, sys, apps/x.app/main, dossiers d'exec.txt) ? */
static int exec_by_rule (struct ctx *c, const char *rel)
{
	if (!strncasecmp (rel, "bin/", 4) || !strncasecmp (rel, "sbin/", 5) || !strncasecmp (rel, "sys/", 4))
		return 1;
	if (!strncasecmp (rel, "apps/", 5))
	{
		const char *s = strchr (rel + 5, '/');
		if (s && !strcasecmp (s, "/main"))
			return 1;
	}
	for (int i = 0; i < c->nrules; i++)
	{
		size_t l = strlen (c->rules[i]);
		if (!strncasecmp (rel, c->rules[i], l) && rel[l] == '/')
			return 1;
	}
	return 0;
}

static void exec_note (struct ctx *c, const char *rel)
{
	size_t n = strlen (rel) + 1;
	if (c->exec_len + n + 1 > 32 * 1024)	/* (vfs en lit 32 Kio par volume) */
		return;
	if (c->exec_len + n + 1 > c->exec_cap)
	{
		size_t cap = c->exec_cap ? c->exec_cap * 2 : 4096;
		char *p = (char *) realloc (c->exec, cap);
		if (!p)
			return;
		c->exec = p;
		c->exec_cap = cap;
	}
	memcpy (c->exec + c->exec_len, rel, n - 1);
	c->exec[c->exec_len + n - 1] = '\n';
	c->exec_len += n;
	c->exec[c->exec_len] = 0;
}

/* les dossiers d'exec.txt de la racine copiée (« /devtools/gcc/bin » -> « devtools/gcc/bin ») */
static void read_rules (struct ctx *c)
{
	char p[300];
	join (p, sizeof p, c->j->root, "etc/exec.txt");
	FILE *f = fopen (p, "r");
	if (!f)
		return;
	char line[300];
	while (c->nrules < 32 && fgets (line, sizeof line, f))
	{
		char *s = line;
		while (*s == ' ' || *s == '\t')
			s++;
		if (*s != '/')
			continue;
		size_t l = strlen (s);
		while (l && (s[l - 1] == '\n' || s[l - 1] == '\r' || s[l - 1] == ' ' || s[l - 1] == '/'))
			s[--l] = 0;
		scpy (c->rules[c->nrules++], s + 1, sizeof c->rules[0]);
	}
	fclose (f);
}

typedef int (*skip_fn) (struct ctx *c, const char *rel, const char *name, int dir);

/* un dossier de la source dans node, récursivement ; rel : son chemin relatif à la racine -> 0 ; -2 annulé */
static int add_tree (struct ctx *c, struct node *node, const char *src, const char *rel, skip_fn skip)
{
	if (c->j->cancel)
		return -2;
	DIR *d = opendir (src);
	if (!d)
	{
		skip_note (c, src, strerror (errno));
		return 0;
	}
	struct dirent *e;
	while ((e = readdir (d)))
	{
		const char *nm = e->d_name;
		if (!strcmp (nm, ".") || !strcmp (nm, ".."))
			continue;
		char sp[512], rp[512];
		join (sp, sizeof sp, src, nm);
		if (rel[0])
			snprintf (rp, sizeof rp, "%s/%s", rel, nm);
		else
			snprintf (rp, sizeof rp, "%s", nm);
		struct stat st;
		if (stat (sp, &st) != 0)
		{
			skip_note (c, sp, strerror (errno));
			continue;
		}
		int dir = S_ISDIR (st.st_mode);
		if (!dir && !S_ISREG (st.st_mode))
			continue;
		if (skip && skip (c, rp, nm, dir))
			continue;
		if (node_find (node, nm))		/* (un nom qui ne diffère que par la casse : FAT n'en garde qu'un) */
		{
			skip_note (c, sp, "même nom à la casse près");
			continue;
		}
		if (!dir && (st.st_size >= 0xFFFFFFFFll))	/* (FAT32 : 4 Gio moins un octet au plus) */
		{
			skip_note (c, sp, "plus de 4 Gio (FAT32)");
			continue;
		}
		struct node *n = node_add (c, node, nm, dir);
		if (!n)
		{
			closedir (d);
			return -1;
		}
		n->mtime = (long) st.st_mtime;
		if (dir)
		{
			int r = add_tree (c, n, sp, rp, skip);
			if (r < 0)
			{
				closedir (d);
				return r;
			}
		}
		else
		{
			n->src = astr (&c->ar, sp);
			n->size = st.st_size;
			c->bytes += st.st_size;
			if ((st.st_mode & S_IXUSR) && !exec_by_rule (c, rp))
				exec_note (c, rp);
		}
	}
	closedir (d);
	return 0;
}

/* /etc : ni les secrets, ni les comptes, ni les réglages propres à cette machine (refaits plus bas) */
static int skip_etc (struct ctx *c, const char *rel, const char *name, int dir)
{
	(void) c;
	static const char *const top[] = { "etc/oauth", "etc/users.ini", "etc/elevate.ini", "etc/system.ini",
		"etc/mounts.txt", "etc/wifi.txt", "etc/remote.txt", "etc/pointer.ini", "etc/lastclock", "etc/local.tar", 0 };
	for (int i = 0; top[i]; i++)
		if (!strcasecmp (rel, top[i]))
			return 1;
	if (!strncasecmp (name, "shadow", 6))		/* (shadow.ini et ses copies) */
		return 1;
	if (!strcasecmp (rel, "etc/keyvault"))	/* (le coffre : seulement la liste des interprètes, plus bas ; le */
		return 1;				/* dossier lui-même ne se lit pas sans droits) */
	if (!strncasecmp (name, ".", 1))		/* (les fichiers cachés : historiques, jetons) */
		return 1;
	return 0;
}

/* les autres dossiers recopiés : rien de caché (.git ici et là est gardé : seul le premier niveau compte) */
static int skip_none (struct ctx *c, const char *rel, const char *name, int dir)
{
	(void) c; (void) rel; (void) dir; (void) name;
	return 0;
}

static const char ETC_USERS[] =
	"# Comptes de Korin OS (docs/etude/MULTI-UTILISATEUR.md 2.1) : ceux d'une machine neuve (Machines virtuelles)\n"
	"[system]\nuid = 0\nname = Systeme\nhome = /\ngroups = admin\n\n"
	"[user]\nuid = 1000\nname = Utilisateur\nhome = /home\nshell = /bin/bash\ngroups = admin\n";
static const char ETC_ELEVATE[] =
	"# Qui peut s'elever (docs/etude/MULTI-UTILISATEUR.md 2.6) : machine neuve (Machines virtuelles)\n"
	"[elevate]\nusers = user\ngroups = admin\n";
static const char ETC_SYSTEM[] =
	"# Reglages du systeme Korin OS (PC) : une machine virtuelle neuve (Machines virtuelles)\nshell=desktop\n";
static const char ETC_MOUNTS[] =
	"# Volumes montes (service vfs) : / est la partition KORIN OS entiere (init.txt de l'initrd) ;\n"
	"# une machine virtuelle de Korin (Machines virtuelles) : un seul disque, une seule partition\n"
	"/tmp = ram:256M, ramfs\n";

static int add_data (struct ctx *c, struct node *dir, const char *name, const char *data)
{
	struct node *n = node_find (dir, name);
	if (!n && !(n = node_add (c, dir, name, 0)))
		return -1;
	n->dir = 0;
	n->src = 0;
	n->data = data;
	n->size = (long long) strlen (data);
	c->bytes += n->size;
	return 0;
}

static int add_file (struct ctx *c, struct node *dir, const char *name, const char *src)
{
	struct stat st;
	if (stat (src, &st) != 0)
		return -1;
	struct node *n = node_add (c, dir, name, 0);
	if (!n)
		return -1;
	n->src = astr (&c->ar, src);
	n->size = st.st_size;
	n->mtime = (long) st.st_mtime;
	c->bytes += st.st_size;
	return 0;
}

static const char *base_of (const char *rel)
{
	const char *b = strrchr (rel, '/');
	return b ? b + 1 : rel;
}

/* /var/pkg/db : les fiches des paquets copiés (pas celles des ensembles décochés) */
static int skip_db (struct ctx *c, const char *rel, const char *name, int dir)
{
	(void) rel;
	if (dir)
		return 1;
	size_t l = strlen (name);
	if (l < 5 || strcasecmp (name + l - 4, ".ini"))
		return 1;
	for (int i = 0; i < c->j->nitems; i++)
	{
		const struct kimg_item *it = &c->j->items[i];
		if (it->checked)
			continue;
		char b[128];
		scpy (b, base_of (it->rel), sizeof b);
		size_t bl = strlen (b);
		if (bl > 4 && !strcasecmp (b + bl - 4, ".app"))
			b[bl - 4] = 0;
		if (strlen (b) == l - 4 && !strncasecmp (name, b, l - 4))
			return 1;
	}
	return 0;
}

static int build_tree (struct ctx *c)
{
	struct kimg_job *j = c->j;
	c->root = node_add (c, 0, "", 1);
	if (!c->root)
		return -1;
	read_rules (c);
	/* le démarrage : le chargeur au chemin de secours, le noyau, l'initrd, boot.cfg */
	struct node *efi = node_dir (c, c->root, "EFI"), *eb = efi ? node_dir (c, efi, "BOOT") : 0;
	struct node *k = node_dir (c, c->root, "korin");
	if (!eb || !k || add_file (c, eb, "BOOTX64.EFI", j->boot.loader) < 0 || add_file (c, k, "kernel.elf", j->boot.kernel) < 0
	    || add_file (c, k, "initrd.tar", j->boot.initrd) < 0)
	{
		snprintf (j->err, sizeof j->err, "Les fichiers de démarrage ne se lisent pas (%s, %s, %s).", j->boot.loader,
			  j->boot.kernel, j->boot.initrd);
		return -1;
	}
	if (add_data (c, k, "boot.cfg", "# menu de démarrage d'une machine virtuelle (Machines virtuelles)\ndefault = korin\ntimeout = 0\n") < 0)
		return -1;
	/* le système de base */
	static const char *const base[] = { "bin", "sbin", "sys", "lib", "res", 0 };
	char sp[300];
	for (int i = 0; base[i]; i++)
	{
		join (sp, sizeof sp, j->root, base[i]);
		struct node *n = node_dir (c, c->root, base[i]);
		if (!n)
			return -1;
		int r = add_tree (c, n, sp, base[i], skip_none);
		if (r < 0)
			return r;
	}
	join (sp, sizeof sp, j->root, "etc");
	struct node *etc = node_dir (c, c->root, "etc");
	if (!etc)
		return -1;
	int r = add_tree (c, etc, sp, "etc", skip_etc);
	if (r < 0)
		return r;
	join (sp, sizeof sp, j->root, "etc/keyvault/interpreters.ini");
	int kfd = open (sp, O_RDONLY);			/* (lisible seulement par l'administrateur : alors passé) */
	if (kfd >= 0)
	{
		close (kfd);
		struct node *kv = node_dir (c, etc, "keyvault");
		if (!kv || add_file (c, kv, "interpreters.ini", sp) < 0)
			return -1;
	}
	if (add_data (c, etc, "users.ini", ETC_USERS) < 0 || add_data (c, etc, "elevate.ini", ETC_ELEVATE) < 0
	    || add_data (c, etc, "system.ini", ETC_SYSTEM) < 0 || add_data (c, etc, "mounts.txt", ETC_MOUNTS) < 0)
		return -1;
	/* les ensembles cochés */
	for (int i = 0; i < j->nitems; i++)
	{
		const struct kimg_item *it = &j->items[i];
		if (!it->checked)
			continue;
		struct node *at = c->root;
		char part[128];
		const char *p = it->rel;
		while (at && strchr (p, '/'))
		{
			size_t l = (size_t) (strchr (p, '/') - p);
			if (l >= sizeof part)
				l = sizeof part - 1;
			memcpy (part, p, l);
			part[l] = 0;
			at = node_dir (c, at, part);
			p += l + 1;
		}
		struct node *n = at ? node_dir (c, at, p) : 0;
		if (!n)
			return -1;
		join (sp, sizeof sp, j->root, it->rel);
		if ((r = add_tree (c, n, sp, it->rel, skip_none)) < 0)
			return r;
	}
	/* la base des paquets (les fiches seulement), /home vide */
	join (sp, sizeof sp, j->root, "var/pkg/db");
	struct stat st;
	if (stat (sp, &st) == 0 && S_ISDIR (st.st_mode))
	{
		struct node *v = node_dir (c, c->root, "var"), *pk = v ? node_dir (c, v, "pkg") : 0, *db = pk ? node_dir (c, pk, "db") : 0;
		if (!db || (r = add_tree (c, db, sp, "var/pkg/db", skip_db)) < 0)
			return r < 0 ? r : -1;
	}
	if (!node_dir (c, c->root, "home"))
		return -1;
	if (c->exec_len && add_data (c, c->root, ".exec", c->exec) < 0)
		return -1;
	return 0;
}

/* ==== FAT32 ======================================================================================================= */

/* la disposition (comme mkfs : fatgen103, clusters comme Windows) -> 0 ; -1 trop petit */
static int fat_layout (struct ctx *c)
{
	u64 s = c->sectors, k;
	if (s <= 131072) k = 1;
	else if (s <= 262144) k = 2;
	else if (s <= 524288) k = 4;
	else if (s <= 16777216) k = 8;
	else if (s <= 33554432) k = 16;
	else if (s <= 67108864) k = 32;
	else k = 64;
	c->spc = k;
	u64 t1 = s - 32, t2 = (k << 7) + 1;
	c->fatsz = (t1 + t2 - 1) / t2;
	c->data_start = 32 + (c->fatsz << 1);
	if (s <= c->data_start)
		return -1;
	c->clusters = (s - c->data_start) / k;
	return c->clusters >= 65525 && c->clusters < 0x0FFFFFF5 ? 0 : -1;
}

/* UTF-8 -> UTF-16 (au plus max unités) -> nombre */
static int utf16 (const char *s, u16 *o, int max)
{
	int n = 0;
	const u8 *p = (const u8 *) s;
	while (*p && n < max)
	{
		u32 cp;
		if (*p < 0x80) cp = *p++;
		else if ((*p & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) { cp = ((u32) (p[0] & 0x1F) << 6) | (p[1] & 0x3F); p += 2; }
		else if ((*p & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80)
		{ cp = ((u32) (p[0] & 0x0F) << 12) | ((u32) (p[1] & 0x3F) << 6) | (p[2] & 0x3F); p += 3; }
		else if ((*p & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80)
		{ cp = ((u32) (p[0] & 0x07) << 18) | ((u32) (p[1] & 0x3F) << 12) | ((u32) (p[2] & 0x3F) << 6) | (p[3] & 0x3F); p += 4; }
		else { cp = '_'; p++; }
		if (cp >= 0x10000)
		{
			if (n + 2 > max)
				break;
			cp -= 0x10000;
			o[n++] = (u16) (0xD800 | (cp >> 10));
			o[n++] = (u16) (0xDC00 | (cp & 0x3FF));
		}
		else
			o[n++] = (u16) cp;
	}
	return n;
}

static int sfn_char (int ch)
{
	if (ch >= 'a' && ch <= 'z') return ch - 32;
	if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) return ch;
	if (ch && strchr ("_-!#$%&'()@^`{}", ch)) return ch;
	return 0;
}

/* le nom court : le nom lui-même s'il est un 8.3 en majuscules, sinon BASE~N.EXT (n : unique dans le dossier)
 * -> 1 : il faut des entrées LFN */
static int short_name (const char *name, u8 sn[11], long n)
{
	memset (sn, ' ', 11);
	const char *dot = strrchr (name, '.');
	if (dot == name)
		dot = 0;
	size_t bl = dot ? (size_t) (dot - name) : strlen (name), el = dot ? strlen (dot + 1) : 0;
	int exact = bl >= 1 && bl <= 8 && el <= 3 && !strchr (name, '~');
	for (size_t i = 0; exact && i < bl; i++)
		exact = sfn_char ((u8) name[i]) == name[i];
	for (size_t i = 0; exact && i < el; i++)
		exact = sfn_char ((u8) dot[1 + i]) == dot[1 + i];
	if (exact)
	{
		memcpy (sn, name, bl);
		if (el)
			memcpy (sn + 8, dot + 1, el);
		return 0;
	}
	char tail[16];
	int tl = snprintf (tail, sizeof tail, "~%ld", n);
	int keep = 8 - tl, k = 0;
	for (size_t i = 0; i < bl && k < keep; i++)
	{
		int ch = sfn_char ((u8) name[i]);
		if (ch)
			sn[k++] = (u8) ch;
	}
	memcpy (sn + k, tail, (size_t) tl);
	for (size_t i = 0, e = 0; dot && i < el && e < 3; i++)
	{
		int ch = sfn_char ((u8) dot[1 + i]);
		if (ch)
			sn[8 + e++] = (u8) ch;
	}
	return 1;
}

/* les entrées d'un nom (LFN et courte) */
static int name_entries (const char *name)
{
	u16 u[260];
	u8 sn[11];
	if (!short_name (name, sn, 1))
		return 1;
	int n = utf16 (name, u, 255);
	return 1 + (n + 1 + 12) / 13;
}

static u64 dir_bytes (const struct node *d, int is_root)
{
	u64 n = is_root ? 1 : 2;			/* l'étiquette ; « . » et « .. » */
	for (const struct node *k = d->child; k; k = k->next)
		n += (u64) name_entries (k->name);
	return (n + 1) * 32;				/* (et une entrée de fin) */
}

static u64 csize (struct ctx *c) { return c->spc * SECTOR; }

static long alloc_chain (struct ctx *c, u64 bytes, u32 *first, u32 *ncl)
{
	u64 n = (bytes + csize (c) - 1) / csize (c);
	if (!n)
	{
		*first = 0;
		*ncl = 0;
		return 0;
	}
	if (c->next + n > c->clusters + 2)
		return -1;
	*first = (u32) c->next;
	*ncl = (u32) n;
	c->next += n;
	u64 last = c->next - 1;
	c->eoc[last >> 3] |= (u8) (1 << (last & 7));
	return 0;
}

/* les clusters de tout l'arbre, dans l'ordre où il sera écrit -> 0 ; -1 : le volume est trop petit */
static long alloc_tree (struct ctx *c, struct node *d, int is_root)
{
	if (is_root)
	{
		u64 n = (dir_bytes (d, 1) + csize (c) - 1) / csize (c);
		d->first = 2;
		d->ncl = (u32) n;
		c->next = 2 + n;
		u64 last = c->next - 1;
		c->eoc[last >> 3] |= (u8) (1 << (last & 7));
	}
	for (struct node *k = d->child; k; k = k->next)
	{
		if (k->dir)
		{
			if (alloc_chain (c, dir_bytes (k, 0), &k->first, &k->ncl) < 0 || alloc_tree (c, k, 0) < 0)
				return -1;
		}
		else if (alloc_chain (c, (u64) k->size, &k->first, &k->ncl) < 0)
			return -1;
	}
	return 0;
}

static void dos_time (long t, u16 *date, u16 *tm)
{
	time_t tt = (time_t) t;
	struct tm *g = gmtime (&tt);
	if (!g || g->tm_year < 80)
	{
		*date = (u16) ((0 << 9) | (1 << 5) | 1);
		*tm = 0;
		return;
	}
	*date = (u16) (((g->tm_year - 80) << 9) | ((g->tm_mon + 1) << 5) | g->tm_mday);
	*tm = (u16) ((g->tm_hour << 11) | (g->tm_min << 5) | (g->tm_sec / 2));
}

static void raw_entry (u8 *e, const u8 sn[11], u8 attr, u32 cl, u32 size, long mtime)
{
	u16 d, t;
	dos_time (mtime, &d, &t);
	memset (e, 0, 32);
	memcpy (e, sn, 11);
	e[11] = attr;
	st16 (e + 14, t);
	st16 (e + 16, d);
	st16 (e + 18, d);
	st16 (e + 20, cl >> 16);
	st16 (e + 22, t);
	st16 (e + 24, d);
	st16 (e + 26, cl & 0xFFFF);
	st32 (e + 28, size);
}

static u8 lfn_sum (const u8 sn[11])
{
	u8 s = 0;
	for (int i = 0; i < 11; i++)
		s = (u8) ((((s & 1) << 7) | (s >> 1)) + sn[i]);
	return s;
}

/* écrit au fil du disque (un tampon de 64 Kio) */
struct seqw { struct ctx *c; u64 off; u64 fill; };

static long seq_flush (struct seqw *w)
{
	if (!w->fill)
		return 0;
	long r = out_write (&w->c->o, w->off, w->c->buf, w->fill);
	w->off += w->fill;
	w->fill = 0;
	return r;
}

static long seq_put (struct seqw *w, const void *p, u64 n)
{
	const u8 *s = (const u8 *) p;
	while (n)
	{
		u64 k = 65536 - w->fill;
		if (k > n)
			k = n;
		memcpy (w->c->buf + w->fill, s, k);
		w->fill += k;
		s += k;
		n -= k;
		if (w->fill == 65536)
		{
			long r = seq_flush (w);
			if (r < 0)
				return r;
		}
	}
	return 0;
}

static u64 cl_off (struct ctx *c, u32 cl)
{
	return (c->part_start + c->data_start + (u64) (cl - 2) * c->spc) * SECTOR;
}

/* le contenu d'un répertoire, au début de ses clusters */
static long write_dir (struct ctx *c, struct node *d, u32 parent_cl, int is_root)
{
	u64 cap = (u64) d->ncl * csize (c);
	u8 *blob = (u8 *) calloc (1, cap);
	if (!blob)
		return -ENOMEM;
	u64 n = 0;
	u8 sn[11];
	if (is_root)
	{
		memcpy (sn, LABEL "   ", 11);
		raw_entry (blob, sn, 0x08, 0, 0, d->mtime);
		n = 32;
	}
	else
	{
		memcpy (sn, ".          ", 11);
		raw_entry (blob, sn, 0x10, d->first, 0, d->mtime);
		memcpy (sn, "..         ", 11);
		raw_entry (blob + 32, sn, 0x10, parent_cl, 0, d->mtime);
		n = 64;
	}
	long serial = 1;
	for (struct node *k = d->child; k; k = k->next)
	{
		int lfn = short_name (k->name, sn, serial);
		if (lfn)
		{
			serial++;
			u16 u[260];
			int len = utf16 (k->name, u, 255);
			int parts = (len + 1 + 12) / 13;
			u16 full[13 * 21];
			for (int i = 0; i < parts * 13; i++)
				full[i] = i < len ? u[i] : i == len ? 0 : 0xFFFF;
			u8 sum = lfn_sum (sn);
			for (int p = parts; p >= 1; p--)
			{
				u8 *e = blob + n;
				const u16 *ch = full + (p - 1) * 13;
				memset (e, 0, 32);
				e[0] = (u8) (p | (p == parts ? 0x40 : 0));
				for (int i = 0; i < 5; i++) st16 (e + 1 + i * 2, ch[i]);
				e[11] = 0x0F;
				e[13] = sum;
				for (int i = 0; i < 6; i++) st16 (e + 14 + i * 2, ch[5 + i]);
				for (int i = 0; i < 2; i++) st16 (e + 28 + i * 2, ch[11 + i]);
				n += 32;
			}
		}
		raw_entry (blob + n, sn, k->dir ? 0x10 : 0x20, k->first, k->dir ? 0 : (u32) k->size, k->mtime);
		n += 32;
	}
	long r = out_write (&c->o, cl_off (c, d->first), blob, cap);
	free (blob);
	c->j->dirs++;
	return r;
}

static long copy_file (struct ctx *c, struct node *f)
{
	if (!f->ncl)
	{
		c->j->files++;
		return 0;
	}
	scpy ((char *) c->j->current, f->src ? f->src : f->name, sizeof c->j->current);
	u64 off = cl_off (c, f->first);
	if (f->data)
	{
		long r = out_write (&c->o, off, f->data, (u64) f->size);
		c->j->done += f->size;
		c->j->files++;
		return r;
	}
	int fd = open (f->src, O_RDONLY);
	if (fd < 0)
	{
		skip_note (c, f->src, strerror (errno));	/* (le fichier reste, plein de zéros : sa place est prise) */
		return 0;
	}
	u64 left = (u64) f->size;
	long r = 0;
	while (left)
	{
		if (c->j->cancel)
		{
			r = -2;
			break;
		}
		ssize_t k = read (fd, c->buf, left < 65536 ? left : 65536);
		if (k < 0 && errno == EINTR)
			continue;
		if (k <= 0)
		{
			skip_note (c, f->src, k < 0 ? strerror (errno) : "plus court que prévu");	/* (le reste à zéro) */
			break;
		}
		if ((r = out_write (&c->o, off, c->buf, (u64) k)) < 0)
			break;
		off += (u64) k;
		left -= (u64) k;
		c->j->done += k;
	}
	close (fd);
	c->j->files++;
	return r;
}

/* les répertoires et les fichiers, dans l'ordre des clusters */
static long write_tree (struct ctx *c, struct node *d, u32 parent_cl, int is_root)
{
	long r = write_dir (c, d, parent_cl, is_root);
	for (struct node *k = d->child; r >= 0 && k; k = k->next)
	{
		if (c->j->cancel)
			return -2;
		if (k->dir)
			r = write_tree (c, k, is_root ? 0 : d->first, 0);
		else
			r = copy_file (c, k);
	}
	return r;
}

/* les secteurs réservés et les deux FAT */
static long write_fat (struct ctx *c)
{
	u8 b[SECTOR];
	u64 ps = c->part_start;
	memset (b, 0, sizeof b);
	b[0] = 0xEB; b[1] = 0x58; b[2] = 0x90;
	memcpy (b + 3, "KORIN OS", 8);
	st16 (b + 11, SECTOR);
	b[13] = (u8) c->spc;
	st16 (b + 14, 32);
	b[16] = 2;
	b[21] = 0xF8;
	st16 (b + 24, 63);
	st16 (b + 26, 255);
	st32 (b + 28, ps);				/* secteurs cachés : le début de la partition */
	st32 (b + 32, c->sectors);
	st32 (b + 36, c->fatsz);
	st32 (b + 44, 2);
	st16 (b + 48, 1);
	st16 (b + 50, 6);
	b[64] = 0x80;
	b[66] = 0x29;
	st32 (b + 67, (u32) time (0) ^ 0x4B4F5249u);
	memcpy (b + 71, LABEL "   ", 11);
	memcpy (b + 82, "FAT32   ", 8);
	b[90] = 0xEB; b[91] = 0xFE;
	st16 (b + 510, 0xAA55);
	long r = out_write (&c->o, ps * SECTOR, b, SECTOR);
	if (r >= 0)
		r = out_write (&c->o, (ps + 6) * SECTOR, b, SECTOR);
	memset (b, 0, sizeof b);
	st32 (b, 0x41615252);
	st32 (b + 484, 0x61417272);
	st32 (b + 488, c->clusters + 2 - c->next);
	st32 (b + 492, c->next);
	st32 (b + 508, 0xAA550000);
	if (r >= 0)
		r = out_write (&c->o, (ps + 1) * SECTOR, b, SECTOR);
	if (r >= 0)
		r = out_write (&c->o, (ps + 7) * SECTOR, b, SECTOR);
	/* les FAT : chaque chaîne d'un seul tenant (c -> c + 1, la fin marquée dans eoc) */
	for (int f = 0; r >= 0 && f < 2; f++)
	{
		struct seqw w = { c, (ps + 32 + (u64) f * c->fatsz) * SECTOR, 0 };
		u64 n = c->fatsz * SECTOR / 4;
		u8 e[4];
		for (u64 k = 0; r >= 0 && k < n; k++)
		{
			u32 v;
			if (k == 0) v = 0x0FFFFFF8;
			else if (k == 1) v = 0x0FFFFFFF;
			else if (k < c->next) v = (c->eoc[k >> 3] >> (k & 7)) & 1 ? 0x0FFFFFFF : (u32) (k + 1);
			else
			{
				/* (le reste est libre : des zéros, que qcow2 n'écrit pas) */
				r = seq_flush (&w);
				break;
			}
			st32 (e, v);
			r = seq_put (&w, e, 4);
		}
		if (r >= 0)
			r = seq_flush (&w);
	}
	return r;
}

/* ==== le disque ===================================================================================================== */

static long gpt_out (void *ctx, uint64_t sector, uint64_t count, void *buf)
{
	return out_write ((struct out *) ctx, sector * SECTOR, buf, count * SECTOR);
}

static void random_bytes (u8 *p, size_t n)
{
	int fd = open ("/dev/urandom", O_RDONLY);
	size_t got = 0;
	if (fd >= 0)
	{
		ssize_t k = read (fd, p, n);
		got = k > 0 ? (size_t) k : 0;
		close (fd);
	}
	srand ((unsigned) time (0) ^ (unsigned) getpid ());
	for (size_t i = got; i < n; i++)
		p[i] = (u8) rand ();
	p[6] = (u8) ((p[6] & 0x0F) | 0x40);		/* (un GUID de version 4) */
	p[8] = (u8) ((p[8] & 0x3F) | 0x80);
}

int kimg_build (struct kimg_job *j)
{
	struct ctx *c = (struct ctx *) calloc (1, sizeof *c);
	if (!c)
	{
		j->result = -1;
		scpy (j->err, "Plus de mémoire.", sizeof j->err);
		return -1;
	}
	c->j = j;
	c->o.fd = -1;
	j->result = -1;
	j->stage = 0;
	j->done = 0;
	j->files = j->dirs = j->skipped = 0;
	long r = build_tree (c);
	if (r == -2)
		goto cancelled;
	if (r < 0)
	{
		if (!j->err[0])
			scpy (j->err, "L'arbre du système ne se lit pas (mémoire ?).", sizeof j->err);
		goto fail;
	}
	j->total = c->bytes;
	j->stage = 1;
	/* la taille du volume : le contenu, la place des répertoires et des fins de clusters, la place libre */
	u64 want = (u64) c->bytes + (u64) c->nodes * 4096 + (u64) j->free_mb * 1024 * 1024 + (64ull << 20);
	if (want < (128ull << 20))
		want = 128ull << 20;
	for (int tries = 0;; tries++)
	{
		c->sectors = (want / SECTOR + MIB_SECTORS - 1) / MIB_SECTORS * MIB_SECTORS;
		if (fat_layout (c) < 0 || tries > 8)
		{
			scpy (j->err, "Le disque de la machine ne peut pas avoir cette taille (FAT32).", sizeof j->err);
			goto fail;
		}
		free (c->eoc);
		c->eoc = (u8 *) calloc (1, (c->clusters + 2) / 8 + 8);
		if (!c->eoc)
		{
			scpy (j->err, "Plus de mémoire.", sizeof j->err);
			goto fail;
		}
		if (alloc_tree (c, c->root, 1) == 0)
		{
			/* la place libre demandée doit rester après le contenu */
			u64 free_b = (c->clusters + 2 - c->next) * csize (c);
			if (free_b + (16ull << 20) >= (u64) j->free_mb * 1024 * 1024)
				break;
		}
		want += want / 4 + (u64) j->free_mb * 1024 * 1024 / 2;
	}
	/* le disque : 1 Mio, la partition, 1 Mio (la GPT de secours) */
	c->part_start = MIB_SECTORS;
	u64 disk_sectors = c->part_start + c->sectors + MIB_SECTORS;
	j->disk_bytes = (long long) (disk_sectors * SECTOR);
	c->buf = (u8 *) malloc (65536);
	if (!c->buf)
		goto fail;
	if ((r = out_open (&c->o, j->out, disk_sectors * SECTOR, j->qcow2)) < 0)
	{
		snprintf (j->err, sizeof j->err, "%s ne s'écrit pas : %s", j->out, strerror ((int) -r));
		goto fail;
	}
	static struct gpt g;
	u8 dg[16], pg[16];
	random_bytes (dg, 16);
	random_bytes (pg, 16);
	gpt_init (&g, disk_sectors, dg);
	if (gpt_add (&g, GPT_T_BASIC, c->part_start, c->part_start + c->sectors - 1, LABEL, pg) != 1)
	{
		scpy (j->err, "La table des partitions ne se fait pas.", sizeof j->err);
		goto fail;
	}
	if ((r = gpt_write (&g, gpt_out, &c->o)) < 0 || (r = write_fat (c)) < 0)
		goto io;
	j->stage = 2;
	if ((r = write_tree (c, c->root, 0, 1)) == -2)
		goto cancelled;
	if (r < 0)
		goto io;
	j->stage = 3;
	if ((r = out_finish (&c->o)) < 0)
		goto io;
	fsync (c->o.fd);
	out_close (&c->o);
	j->stage = 4;
	j->result = 0;
	goto end;
io:
	snprintf (j->err, sizeof j->err, "L'écriture du disque a échoué (%s) : %s", j->out, strerror ((int) (r < 0 ? -r : EIO)));
	goto fail;
cancelled:
	j->result = -2;
	scpy (j->err, "Annulé.", sizeof j->err);
	out_close (&c->o);
	unlink (j->out);
	goto end;
fail:
	j->result = -1;
	if (c->o.fd >= 0)
	{
		out_close (&c->o);
		unlink (j->out);
	}
end:
	if (c->skipf)
		fclose (c->skipf);
	j->stage = 4;
	afree (&c->ar);
	free (c->eoc);
	free (c->buf);
	free (c->exec);
	free (c);
	return j->result;
}

/* ==== ce qui se coche, les tailles, le démarrage, la place libre =================================================== */

long long kimg_du (const char *path, long *files)
{
	DIR *d = opendir (path);
	if (!d)
		return 0;
	long long t = 0;
	struct dirent *e;
	while ((e = readdir (d)))
	{
		if (!strcmp (e->d_name, ".") || !strcmp (e->d_name, ".."))
			continue;
		char p[512];
		join (p, sizeof p, path, e->d_name);
		struct stat st;
		if (stat (p, &st) != 0)
			continue;
		if (S_ISDIR (st.st_mode))
			t += kimg_du (p, files);
		else if (S_ISREG (st.st_mode))
		{
			t += st.st_size;
			if (files)
				(*files)++;
		}
	}
	closedir (d);
	return t;
}

static void app_label (const char *dir, const char *fallback, char *out, size_t cap)
{
	char p[300], line[256];
	scpy (out, fallback, cap);
	join (p, sizeof p, dir, "app.txt");
	FILE *f = fopen (p, "r");
	if (!f)
		return;
	while (fgets (line, sizeof line, f))
	{
		char *s = line;
		while (*s == ' ')
			s++;
		if (strncmp (s, "name", 4))
			continue;
		s += 4;
		while (*s == ' ' || *s == '\t')
			s++;
		if (*s != '=')
			continue;
		s++;
		while (*s == ' ')
			s++;
		size_t l = strlen (s);
		while (l && (s[l - 1] == '\n' || s[l - 1] == '\r' || s[l - 1] == ' '))
			s[--l] = 0;
		if (*s)
			scpy (out, s, cap);
		break;
	}
	fclose (f);
}

static int item_cmp (const void *a, const void *b)
{
	const struct kimg_item *x = (const struct kimg_item *) a, *y = (const struct kimg_item *) b;
	if (x->kind != y->kind)
		return x->kind - y->kind;
	return strcasecmp (x->label, y->label);
}

int kimg_scan (const char *root, struct kimg_item *items, int max, long long *base_bytes)
{
	int n = 0;
	char p[300], q[512];
	/* les apps (et ce qui est dans /apps : qemu...) */
	join (p, sizeof p, root, "apps");
	DIR *d = opendir (p);
	struct dirent *e;
	while (d && (e = readdir (d)) && n < max)
	{
		if (e->d_name[0] == '.')
			continue;
		join (q, sizeof q, p, e->d_name);
		struct stat st;
		if (stat (q, &st) != 0 || !S_ISDIR (st.st_mode))
			continue;
		struct kimg_item *it = &items[n++];
		memset (it, 0, sizeof *it);
		snprintf (it->rel, sizeof it->rel, "apps/%s", e->d_name);
		char nm[96];
		scpy (nm, e->d_name, sizeof nm);
		size_t l = strlen (nm);
		if (l > 4 && !strcmp (nm + l - 4, ".app"))
			nm[l - 4] = 0;
		app_label (q, nm, it->label, sizeof it->label);
		it->kind = 0;
		it->bytes = kimg_du (q, &it->files);
		/* cochées d'emblée : les apps de moins de 64 Mo (pas QEMU lui-même, ni les gros logiciels) */
		it->checked = it->bytes < (64ll << 20) && strstr (e->d_name, ".app") != 0;
	}
	if (d)
		closedir (d);
	/* les outils de développement */
	join (p, sizeof p, root, "devtools");
	d = opendir (p);
	while (d && (e = readdir (d)) && n < max)
	{
		if (e->d_name[0] == '.')
			continue;
		join (q, sizeof q, p, e->d_name);
		struct stat st;
		if (stat (q, &st) != 0)
			continue;
		struct kimg_item *it = &items[n++];
		memset (it, 0, sizeof *it);
		snprintf (it->rel, sizeof it->rel, "devtools/%s", e->d_name);
		snprintf (it->label, sizeof it->label, "/devtools/%s", e->d_name);
		it->kind = 1;
		if (S_ISDIR (st.st_mode))
			it->bytes = kimg_du (q, &it->files);
		else
		{
			it->bytes = st.st_size;
			it->files = 1;
		}
	}
	if (d)
		closedir (d);
	/* les autres dossiers de la racine (pas le système, ni les volumes, ni ce qui est à l'utilisateur) */
	static const char *const known[] = { "bin", "sbin", "sys", "lib", "res", "etc", "apps", "devtools", "home", "var",
		"tmp", "media", "net", "boot", "korin", "EFI", "dev", "proc", "acpi", "lost+found", "System Volume Information", 0 };
	d = opendir (root);
	while (d && (e = readdir (d)) && n < max)
	{
		if (e->d_name[0] == '.')
			continue;
		int skip = 0;
		for (int i = 0; known[i]; i++)
			if (!strcasecmp (e->d_name, known[i]))
				skip = 1;
		if (skip)
			continue;
		join (q, sizeof q, root, e->d_name);
		struct stat st;
		if (stat (q, &st) != 0 || !S_ISDIR (st.st_mode))
			continue;
		struct kimg_item *it = &items[n++];
		memset (it, 0, sizeof *it);
		scpy (it->rel, e->d_name, sizeof it->rel);
		snprintf (it->label, sizeof it->label, "/%s", e->d_name);
		it->kind = 2;
		it->bytes = kimg_du (q, &it->files);
	}
	if (d)
		closedir (d);
	qsort (items, (size_t) n, sizeof items[0], item_cmp);
	if (base_bytes)
	{
		static const char *const base[] = { "bin", "sbin", "sys", "lib", "res", "etc", 0 };
		long long t = 0;
		for (int i = 0; base[i]; i++)
		{
			join (p, sizeof p, root, base[i]);
			t += kimg_du (p, 0);
		}
		*base_bytes = t;
	}
	return n;
}

#ifdef __armpi__
extern long __armpi_vfs_call (void *m);
struct vfs_msg { long op, a, b, c, d; unsigned len, pid; unsigned char data[464]; };
enum { VFS_BOOT_BEGIN_ = 50, VFS_BOOT_END_ = 51 };
#endif

static int boot_in (const char *dir, struct kimg_boot *b)
{
	char p[300];
	/* \korin\ab.txt : les deux emplacements (le chargeur prend celui qui a démarré) */
	char ab[64] = "";
	join (p, sizeof p, dir, "korin/ab.txt");
	FILE *f = fopen (p, "r");
	if (f)
	{
		size_t n = fread (ab, 1, sizeof ab - 1, f);
		ab[n] = 0;
		fclose (f);
	}
	char slot[8] = "";
	if (strlen (ab) >= 36 && !strncmp (ab, "confirmed=", 10) && (ab[35] == 'a' || ab[35] == 'b'))
		snprintf (slot, sizeof slot, "%c/", ab[35]);
	snprintf (b->kernel, sizeof b->kernel, "%s%skorin/%skernel.elf", dir, dir[strlen (dir) - 1] == '/' ? "" : "/", slot);
	snprintf (b->initrd, sizeof b->initrd, "%s%skorin/%sinitrd.tar", dir, dir[strlen (dir) - 1] == '/' ? "" : "/", slot);
	static const char *const loaders[] = { "EFI/Korin/korin.efi", "EFI/BOOT/BOOTX64.EFI", 0 };
	b->loader[0] = 0;
	for (int i = 0; loaders[i]; i++)
	{
		join (p, sizeof p, dir, loaders[i]);
		if (access (p, R_OK) == 0)
		{
			scpy (b->loader, p, sizeof b->loader);
			break;
		}
	}
	return b->loader[0] && access (b->kernel, R_OK) == 0 && access (b->initrd, R_OK) == 0;
}

int kimg_find_boot (const char *root, struct kimg_boot *b, char *err, size_t cap)
{
	memset (b, 0, sizeof *b);
	if (strcmp (root, "/"))			/* (un arbre d'essai : ses fichiers à sa racine) */
	{
		scpy (b->where, root, sizeof b->where);
		if (boot_in (root, b))
			return 0;
		snprintf (err, cap, "Pas de noyau, d'initrd ou de chargeur dans %s (korin/, EFI/).", root);
		return -1;
	}
#ifdef __armpi__
	/* /boot : la partition du chargeur, montée à la demande (docs/FICHIERS.md 4.4) */
	struct vfs_msg m;
	memset (&m, 0, sizeof m);
	m.op = VFS_BOOT_BEGIN_;
	long r = __armpi_vfs_call (&m);
	if (r >= 0 && m.data[0] == '/' && m.data[1])
	{
		b->boot_taken = m.a != 0;
		scpy (b->where, "/boot", sizeof b->where);
		if (boot_in ("/boot", b))
			return 0;
		kimg_boot_release (b);
	}
#endif
	scpy (b->where, "/", sizeof b->where);		/* (la partition du chargeur est aussi / : les images d'essai) */
	if (boot_in ("/", b))
		return 0;
	snprintf (err, cap, "Le noyau, l'initrd ou le chargeur du système qui tourne sont introuvables : ni dans /boot "
		  "(la partition de démarrage : il faut parfois être administrateur pour la lire), ni dans /korin et /EFI.");
	return -1;
}

void kimg_boot_release (struct kimg_boot *b)
{
#ifdef __armpi__
	if (b->boot_taken)
	{
		struct vfs_msg m;
		memset (&m, 0, sizeof m);
		m.op = VFS_BOOT_END_;
		__armpi_vfs_call (&m);
	}
#endif
	b->boot_taken = 0;
}

#ifdef __armpi__
/* la place libre : le volume de vfs qui porte path (VFS_VOLUMES), puis FS_INFO de son service (comme Disques) */
struct fs_msg { long op, a, b, c, d; int len, pid; char data[464]; };
long long kimg_free_bytes (const char *path)
{
	enum { SVC_OPEN = 0x31, SVC_CALL = 0x32, VFS_VOLUMES = 22, FS_INFO = 19 };
	long vfs = armpi_syscall (SVC_OPEN, (long) "vfs", 0, 0, 0, 0, 0);
	if (vfs < 0)
		return -1;
	static struct fs_msg m;
	memset (&m, 0, sizeof m);
	m.op = VFS_VOLUMES;
	if (armpi_syscall (SVC_CALL, vfs, (long) &m, 0, 0, 0, 0) < 0)
		return -1;
	int n = (int) m.b;
	if (n > 8)
		n = 8;
	char best[16] = "", names[8][16];
	size_t bl = 0;
	for (int i = 0; i < n; i++)
		scpy (names[i], m.data + i * 56, sizeof names[i]);
	for (int i = 0; i < n; i++)
	{
		const char *v = names[i];
		char mp[64];
		if (!strcmp (v, "root")) scpy (mp, "/", sizeof mp);
		else if (!strcmp (v, "boot")) scpy (mp, "/boot", sizeof mp);
		else if (!strcmp (v, "tmp") || !strcmp (v, "ram0")) scpy (mp, "/tmp", sizeof mp);
		else if (!strcmp (v, "home")) scpy (mp, "/home", sizeof mp);
		else snprintf (mp, sizeof mp, "%s%s", !strncmp (v, "net", 3) ? "/net/" : "/media/", v);
		size_t l = strlen (mp);
		int match = !strcmp (mp, "/") || (!strncmp (path, mp, l) && (path[l] == '/' || !path[l]));
		if (match && l >= bl)
		{
			bl = l;
			scpy (best, v, sizeof best);
		}
	}
	if (!best[0])
		return -1;
	char s[32];
	snprintf (s, sizeof s, "fs.%s", best);
	long ch = armpi_syscall (SVC_OPEN, (long) s, 200, 0, 0, 0, 0);
	if (ch < 0)
		return -1;
	memset (&m, 0, sizeof m);
	m.op = FS_INFO;
	if (armpi_syscall (SVC_CALL, ch, (long) &m, 0, 0, 0, 0) < 0)
		return -1;
	return m.b >= 0 ? m.b : -1;
}
#else
long long kimg_free_bytes (const char *path)
{
	struct statvfs s;
	if (statvfs (path, &s) != 0)
		return -1;
	return (long long) s.f_bavail * (long long) s.f_frsize;
}
#endif
