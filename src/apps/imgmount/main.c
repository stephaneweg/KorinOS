/* imgmount -- Images disque (29/11/2026, docs/FICHIERS.md « Images disque ») : ouvrir un fichier image (disquette
 * .img .ima .vfd .flp, disque .img .dsk .bin .raw .vhd fixe, .iso), voir ce qu'il contient (table MBR ou GPT,
 * partitions, système de fichiers de chacune : src/lib/diskprobe), le servir comme périphérique bloc (le service
 * imgblk, « blk.imgN » et ses partitions « blk.imgNpK », src/svc/imgblk) et monter un volume : la partition K de
 * l'image N sur /media/imgNpK, une image sans table (une disquette, une ISO) ou la partie ISO d'une image hybride sur
 * /media/imgN ; en lecture seule au choix (ISO 9660 et UDF, par isofs : toujours) ;
 * démonter ; plusieurs images à la fois.
 *  * imgblk est un service : le lancer demande l'uid 0 (init2 refuse un service à une app) ; l'app passe par
 *    ui_elevate le temps du lancement, puis revient à son uid. Monter et démonter n'en demandent pas (vfs permet à un
 *    compte une source blk.img* sur /media/<nom>).
 *  * imgblk est lancé avec -t : il s'arrête de lui-même quand plus aucun volume de l'image n'est monté (démonté ici,
 *    par Fichiers, par eject ou imgmount -u). Ce qui est servi se relit du système (BLK_STATS d'imgblk : le fichier ;
 *    VFS_VOLUMES : les volumes) : l'app retrouve les images montées par la commande imgmount, et l'inverse.
 *  * « imgmount FICHIER » (Fichiers : Ouvrir avec, ou l'association des extensions) : l'image est ouverte et ses
 *    volumes lisibles sont montés. */
#include <armpi/syscall.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <uikit.h>
#include <buskit_abi.h>
#include "../../lib/diskprobe/diskprobe.c"

#define TR(s) ((const char *) ui_tr ((long) (s)))

extern char **environ;
static struct ui_vars ui;
static const unsigned *jet;

#define W_WANT 820
#define H_WANT 520
#define IMG_MAX 10
#define ROWS_MAX (IMG_MAX * (DP_PARTS + 1))

enum { SVC_OPEN = 0x31, SVC_CALL = 0x32, VFS_MOUNT = 20, VFS_UNMOUNT = 21, VFS_VOLUMES = 22, FS_SYNC = 25,
       VFS_MOUNTS = 53, BLK_STATS = 7 };
struct msg { long op, a, b, c, d; int len, pid; char data[464]; };

static long sys2 (long n, long a, long b) { return armpi_syscall (n, a, b, 0, 0, 0, 0); }

/* ---- les images de la liste */
struct img
{
	char path[464];
	uint64_t bytes;
	int n;			/* blk.imgN qui la sert, -1 : pas servie */
	int ro;			/* servie en lecture seule */
	struct dp_disk disk;
	char vol[DP_PARTS][16];	/* volume monté de chaque partition (« img0p1 », "" : aucun) */
	char point[DP_PARTS][64];
};
static struct img imgs[IMG_MAX];
static int nimg;

/* ce que le système sert : BLK_STATS de blk.img0..9 */
static struct { int on, ro; char path[464]; } served[IMG_MAX];

/* les lignes de la liste : image, partition (-1 : la ligne de l'image) */
static struct { int img, part; } rows[ROWS_MAX];
static int nrows;

static long g_vfs = -1;
static long w_list, w_title, w_l1, w_l2, w_ro, w_open, w_mount, w_umount, w_files, w_forget, w_status;

static void status (const char *s) { ui_w_set_text (w_status, (long) s); }

static long vfs_call (struct msg *m)
{
	if (g_vfs < 0)
		g_vfs = sys2 (SVC_OPEN, (long) "vfs", 1000);
	if (g_vfs < 0)
		return g_vfs;
	long r = sys2 (SVC_CALL, g_vfs, (long) m);
	return r < 0 ? r : m->op;
}

static void size_text (uint64_t b, char *o, int cap)
{
	const char *u = TR (" Ko");
	uint64_t d = 1024;
	if (b >= (1ull << 40)) { u = TR (" To"); d = 1ull << 40; }
	else if (b >= (1ull << 30)) { u = TR (" Go"); d = 1ull << 30; }
	else if (b >= (1ull << 20)) { u = TR (" Mo"); d = 1ull << 20; }
	uint64_t w = b / d, t = (b % d) * 10 / d;
	if (b < 1024) snprintf (o, (size_t) cap, TR ("%llu octets"), (unsigned long long) b);
	else if (d > 1024 && w < 100) snprintf (o, (size_t) cap, TR ("%llu,%llu%s"), (unsigned long long) w, (unsigned long long) t, u);
	else snprintf (o, (size_t) cap, "%llu%s", (unsigned long long) w, u);
}

static const char *base_name (const char *p)
{
	const char *b = p;
	for (; *p; p++)
		if (*p == '/' && p[1])
			b = p + 1;
	return b;
}

/* ---- l'image : sa lecture, son sondage */
static int probe_fd = -1;
static long rd (void *ctx, uint64_t sector, unsigned n, void *buf)
{
	(void) ctx;
	ssize_t r = pread (probe_fd, buf, (size_t) n * 512, (off_t) (sector * 512));
	if (r < 0)
		return -5;
	if ((size_t) r < (size_t) n * 512)
		memset ((char *) buf + r, 0, (size_t) n * 512 - (size_t) r);
	return 0;
}

static int probe (struct img *m)
{
	struct stat st;
	if (stat (m->path, &st) != 0 || S_ISDIR (st.st_mode))
		return -1;
	m->bytes = (uint64_t) st.st_size;
	probe_fd = open (m->path, O_RDONLY);
	if (probe_fd < 0)
		return -1;
	long r = dp_probe (rd, 0, m->bytes / 512, &m->disk);
	close (probe_fd);
	probe_fd = -1;
	return r < 0 ? -1 : 0;
}

/* un chemin absolu (comme la commande : imgblk et BLK_STATS comparent des chemins) ; « HOME:/a » (le dialogue de
 * fichier le rend ainsi) devient « /home/a » : imgblk tourne en uid 0, pour qui HOME: est « / » */
static void absolute (const char *in, char *out, size_t cap)
{
	const char *home = getenv ("HOME");
	if (!strncmp (in, "HOME:", 5) && home && home[0] == '/')
		snprintf (out, cap, "%s%s%s", strcmp (home, "/") ? home : "", in[5] == '/' ? "" : "/", in + 5);
	else if (in[0] == '/' || !strncmp (in, "HOME:", 5))
		snprintf (out, cap, "%s", in);
	else
	{
		char cwd[400];
		if (!getcwd (cwd, sizeof cwd))
			cwd[0] = 0;
		snprintf (out, cap, "%s/%s", strcmp (cwd, "/") ? cwd : "", in);
	}
}

static struct img *find_img (const char *path)
{
	for (int i = 0; i < nimg; i++)
		if (!strcmp (imgs[i].path, path))
			return &imgs[i];
	return 0;
}

static struct img *add_img (const char *path)
{
	struct img *m = find_img (path);
	if (m)
		return m;
	if (nimg >= IMG_MAX)
		return 0;
	m = &imgs[nimg];
	memset (m, 0, sizeof *m);
	snprintf (m->path, sizeof m->path, "%s", path);
	m->n = -1;
	if (probe (m) < 0)
		return 0;
	nimg++;
	return m;
}

/* ---- ce que le système sert et monte */
static void scan_served (void)
{
	for (int n = 0; n < IMG_MAX; n++)
	{
		char name[24];
		snprintf (name, sizeof name, "blk.img%d", n);
		served[n].on = 0;
		long ch = sys2 (SVC_OPEN, (long) name, 0);
		if (ch < 0)
			continue;
		static struct msg m;
		memset (&m, 0, sizeof m);
		m.op = BLK_STATS;
		m.a = -1;
		served[n].on = 1;
		served[n].path[0] = 0;
		if (sys2 (SVC_CALL, ch, (long) &m) < 0 || m.op < 0)
			continue;
		served[n].ro = (int) m.a;
		m.data[sizeof m.data - 1] = 0;
		snprintf (served[n].path, sizeof served[n].path, "%s", m.data);
	}
}

/* « blk.img3p2 » -> 3 et 2 (0 : le disque) ; -1 : pas une image */
static int parse_src (const char *s, int *part)
{
	if (strncmp (s, "blk.img", 7) || s[7] < '0' || s[7] > '9')
		return -1;
	int n = s[7] - '0';
	*part = 0;
	if (!s[8])
		return n;
	if (s[8] != 'p')
		return -1;
	*part = atoi (s + 9);
	return *part > 0 ? n : -1;
}

static void sync_state (void)
{
	scan_served ();
	for (int n = 0; n < IMG_MAX; n++)		/* une image servie (par la commande, par une autre fois) : dans la liste */
		if (served[n].on && served[n].path[0] && !find_img (served[n].path))
			add_img (served[n].path);
	for (int i = 0; i < nimg; i++)
	{
		struct img *m = &imgs[i];
		m->n = -1;
		for (int n = 0; n < IMG_MAX; n++)
			if (served[n].on && !strcmp (served[n].path, m->path))
			{
				m->n = n;
				m->ro = served[n].ro;
			}
		memset (m->vol, 0, sizeof m->vol);
		memset (m->point, 0, sizeof m->point);
	}
	static struct msg v, p;
	memset (&v, 0, sizeof v);
	v.op = VFS_VOLUMES;
	if (vfs_call (&v) < 0)
		return;
	memset (&p, 0, sizeof p);
	p.op = VFS_MOUNTS;
	vfs_call (&p);
	p.data[sizeof p.data - 1] = 0;
	long nv = v.b > 8 ? 8 : v.b;
	for (long k = 0; k < nv; k++)
	{
		const char *e = v.data + k * 56;
		char src[25];
		memcpy (src, e + 16, 24);
		src[24] = 0;
		int part, n = parse_src (src, &part);
		if (n < 0)
			continue;
		for (int i = 0; i < nimg; i++)
		{
			struct img *m = &imgs[i];
			if (m->n != n)
				continue;
			for (int j = 0; j < m->disk.n; j++)
			{
				if (m->disk.p[j].num != part)
					continue;
				snprintf (m->vol[j], sizeof m->vol[j], "%.15s", e);
				snprintf (m->point[j], sizeof m->point[j], "/media/%s", m->vol[j]);
				const char *q = p.data;	/* le point de montage, d'après VFS_MOUNTS */
				for (long c = 0; c < p.b && q < p.data + sizeof p.data - 2; c++)
				{
					const char *pt = q + strlen (q) + 1;
					if (!strcmp (q, m->vol[j]) && *pt)
						snprintf (m->point[j], sizeof m->point[j], "%s", pt);
					q = pt + strlen (pt) + 1;
				}
			}
		}
	}
}

/* ---- la liste */
static int sel_row (void)
{
	long s = ui_w_get_value (w_list);
	return s >= 0 && s < nrows ? (int) s : -1;
}

static int mountable (const struct dp_part *p) { return dp_fs_service (p->fs) != 0; }

static void part_fs_text (const struct dp_part *p, char *o, int cap)
{
	char x[80] = "";
	if (p->extra[0])
		snprintf (x, sizeof x, " (%s)", TR (p->extra));
	if (p->label[0])
		snprintf (o, (size_t) cap, "%s%s « %s »", TR (dp_fs_name (p->fs)), x, p->label);
	else
		snprintf (o, (size_t) cap, "%s%s", TR (dp_fs_name (p->fs)), x);
}

static void fill_list (void)
{
	int keep = sel_row ();
	int ki = keep >= 0 ? rows[keep].img : -1, kp = keep >= 0 ? rows[keep].part : -1;
	ui_list_clear (w_list);
	nrows = 0;
	int sel = -1;
	for (int i = 0; i < nimg; i++)
	{
		struct img *m = &imgs[i];
		char row[700], sz[32], kind[80], fs[100] = "", where[80] = "";
		size_text (m->bytes, sz, sizeof sz);
		int whole = m->disk.table == DP_TABLE_NONE;
		if (whole)
		{
			snprintf (kind, sizeof kind, "%s", TR (m->bytes <= 2949120 && m->disk.p[0].fs == DP_FS_FAT12 ? "disquette"
								 : dp_optical_fs (m->disk.p[0].fs) ? "disque optique" : "disque entier"));
			part_fs_text (&m->disk.p[0], fs, sizeof fs);
			snprintf (where, sizeof where, "%s", m->point[0]);
		}
		else
		{
			int np = m->disk.n - (m->disk.p[0].num == 0);	/* (le disque entier d'une image hybride n'en est pas une) */
			if (np == 1)
				snprintf (kind, sizeof kind, TR ("%s, 1 partition"), m->disk.table == DP_TABLE_GPT ? "GPT" : "MBR");
			else
				snprintf (kind, sizeof kind, TR ("%s, %d partitions"), m->disk.table == DP_TABLE_GPT ? "GPT" : "MBR", np);
		}
		char name[300];
		if (m->n >= 0)
			snprintf (name, sizeof name, "%s   [img%d%s]", base_name (m->path), m->n, m->ro ? TR (", lecture seule") : "");
		else
			snprintf (name, sizeof name, "%s", base_name (m->path));
		snprintf (row, sizeof row, "%s\t%s\t%s\t%s\t%s", name, kind, fs, sz, where);
		ui_list_add (w_list, (long) row, 0);
		if (i == ki && (kp < 0 || whole))
			sel = nrows;
		rows[nrows].img = i;
		rows[nrows++].part = whole ? 0 : -1;
		if (whole)
			continue;
		for (int j = 0; j < m->disk.n; j++)
		{
			struct dp_part *p = &m->disk.p[j];
			char t[100];
			size_text (p->count * 512, sz, sizeof sz);
			part_fs_text (p, fs, sizeof fs);
			if (p->gpt && p->name[0])
				snprintf (t, sizeof t, "%s « %s »", TR (dp_type_name (p)), p->name);
			else if (!strcmp (dp_type_name (p), "MBR"))
				snprintf (t, sizeof t, TR ("type 0x%02X"), p->type);
			else
				snprintf (t, sizeof t, "%s", TR (dp_type_name (p)));
			if (!p->num)		/* (une image hybride : l'ISO sur le disque entier) */
				snprintf (row, sizeof row, "      %s\t%s\t%s\t%s\t%s", TR ("Image entière"), TR ("hybride"), fs, sz, m->point[j]);
			else
				snprintf (row, sizeof row, "      %s %d\t%s\t%s\t%s\t%s", TR ("Partition"), p->num, t, fs, sz, m->point[j]);
			ui_list_add (w_list, (long) row, 2);
			if (i == ki && kp == j)
				sel = nrows;
			rows[nrows].img = i;
			rows[nrows++].part = j;
		}
	}
	if (sel < 0 && nrows)
		sel = 0;
	if (sel >= 0)
		ui_w_set_value (w_list, sel);
	ui_w_draw (w_list);
}

/* les volumes visés par la ligne choisie : la partition, ou toutes celles de l'image -> nombre (j dans out) */
static int targets (int r, int *out)
{
	struct img *m = &imgs[rows[r].img];
	int n = 0;
	if (rows[r].part >= 0)
		out[n++] = rows[r].part;
	else
		for (int j = 0; j < m->disk.n; j++)
			if (!dp_redundant (&m->disk, j))	/* (la p1 d'une ISO hybride : le disque entier suffit) */
				out[n++] = j;
	return n;
}

static void show_details (void)
{
	int r = sel_row ();
	int have = r >= 0;
	int can_mount = 0, can_umount = 0;
	char a[600] = "", b[300] = "";
	if (have)
	{
		struct img *m = &imgs[rows[r].img];
		int t[DP_PARTS], nt = targets (r, t);
		for (int k = 0; k < nt; k++)
		{
			if (m->vol[t[k]][0])
				can_umount = 1;
			else if (mountable (&m->disk.p[t[k]]))
				can_mount = 1;
		}
		snprintf (a, sizeof a, "%s", m->path);
		if (m->n >= 0)
			snprintf (b, sizeof b, TR ("Servie par imgblk sous le nom img%d (blk.img%d)%s"), m->n, m->n,
				  m->ro ? TR (", en lecture seule") : "");
		else
			snprintf (b, sizeof b, "%s", TR ("Pas encore servie : Monter la sert (droits de l'administrateur)"));
		if (rows[r].part >= 0)
		{
			struct dp_part *p = &m->disk.p[rows[r].part];
			size_t l = strlen (b);
			if (!mountable (p))
				snprintf (b + l, sizeof b - l, "  -  %s", TR ("Korin ne sait pas lire ce système de fichiers"));
			else if (m->disk.note[0])
				snprintf (b + l, sizeof b - l, "  -  %s", TR (m->disk.note));
		}
	}
	ui_w_set_text (w_l1, (long) a);
	ui_w_set_text (w_l2, (long) b);
	ui_w_enable (w_mount, can_mount);
	ui_w_enable (w_umount, can_umount);
	ui_w_enable (w_files, can_umount);
	ui_w_enable (w_forget, have);
	ui_menu_state (2, can_mount ? 0 : UMS_DISABLED);
	ui_menu_state (3, can_umount ? 0 : UMS_DISABLED);
	ui_menu_state (4, can_umount ? 0 : UMS_DISABLED);
	ui_menu_state (5, have ? 0 : UMS_DISABLED);
}

static void refresh (void)
{
	sync_state ();
	fill_list ();
	show_details ();
}

/* ---- servir, monter, démonter */

/* l'image servie (lancée au besoin) -> son numéro, < 0 : erreur (le message dans status) */
static int serve (struct img *m, int ro)
{
	if (m->n >= 0)
	{
		if (ro && !m->ro)
			status (TR ("L'image est déjà servie en écriture : démontez ses volumes pour la monter en lecture seule."));
		return m->n;
	}
	int n = 0;
	for (; n < IMG_MAX; n++)
	{
		char name[24];
		snprintf (name, sizeof name, "blk.img%d", n);
		if (!served[n].on && sys2 (SVC_OPEN, (long) name, 0) < 0)
			break;
	}
	if (n == IMG_MAX)
	{
		status (TR ("Déjà dix images servies (img0 à img9)."));
		return -1;
	}
	char nm[8];
	snprintf (nm, sizeof nm, "img%d", n);
	char *argv[6];
	int k = 0;
	argv[k++] = (char *) "imgblk";
	argv[k++] = (char *) "-t";
	if (ro)
		argv[k++] = (char *) "-r";
	argv[k++] = nm;
	argv[k++] = m->path;
	argv[k] = 0;
	uid_t was = getuid ();
	if (was != 0)
	{
		long e = ui_elevate ((long) TR ("Images disque veut servir une image comme disque (le service imgblk)"));
		if (e != 0)
		{
			status (TR (e == -1 ? "Refusé : ce compte ne peut pas obtenir les droits de l'administrateur (/etc/elevate.ini)."
					    : "Refusé : les droits de l'administrateur n'ont pas été donnés."));
			return -1;
		}
	}
	pid_t pid;
	int err = posix_spawn (&pid, "/sys/svc/imgblk", 0, 0, argv, environ);
	if (was != 0)
		setuid (was);
	if (err)
	{
		char t[200];
		snprintf (t, sizeof t, TR ("Le service imgblk ne se lance pas (erreur %d)."), err);
		status (t);
		return -1;
	}
	char name[24];
	snprintf (name, sizeof name, "blk.img%d", n);
	if (sys2 (SVC_OPEN, (long) name, 3000) < 0)
	{
		status (TR ("imgblk n'a pas servi l'image (fichier illisible ?)."));
		return -1;
	}
	m->n = n;
	m->ro = ro;
	return n;
}

static long mount_one (struct img *m, int j)
{
	struct dp_part *p = &m->disk.p[j];
	char src[24], point[48];
	if (p->num)
	{
		snprintf (src, sizeof src, "blk.img%dp%d", m->n, p->num);
		snprintf (point, sizeof point, "/media/img%dp%d", m->n, p->num);
	}
	else
	{
		snprintf (src, sizeof src, "blk.img%d", m->n);
		snprintf (point, sizeof point, "/media/img%d", m->n);
	}
	if (sys2 (SVC_OPEN, (long) src, 3000) < 0)	/* (une partition s'inscrit après le disque) */
		return -2;
	static struct msg v;
	memset (&v, 0, sizeof v);
	v.op = VFS_MOUNT;
	snprintf (v.data, sizeof v.data, "%s %s %s", point, src, dp_fs_service (p->fs));
	v.len = (int) strlen (v.data) + 1;
	return vfs_call (&v);
}

static void err_text (long e, char *o, int cap)
{
	const char *s;
	switch (e)
	{
	case -1: s = "non permis"; break;
	case -2: s = "pas de système de fichiers reconnu, ou partition absente"; break;
	case -12: s = "plus de place pour un volume (vfs en tient 8)"; break;
	case -17: s = "déjà monté"; break;
	case -22: s = "invalide"; break;
	default: snprintf (o, (size_t) cap, TR ("erreur %ld"), e); return;
	}
	snprintf (o, (size_t) cap, "%s", TR (s));
}

static void do_mount (void)
{
	int r = sel_row ();
	if (r < 0)
		return;
	struct img *m = &imgs[rows[r].img];
	int t[DP_PARTS], nt = targets (r, t), want = 0;
	for (int k = 0; k < nt; k++)
		want += !m->vol[t[k]][0] && mountable (&m->disk.p[t[k]]);
	if (!want)
		return;
	int ro = ui_w_get_value (w_ro) != 0;
	for (int k = 0; k < nt; k++)	/* (un disque optique : toujours en lecture seule, toute l'image) */
		ro |= dp_optical_fs (m->disk.p[t[k]].fs);
	if (serve (m, ro) < 0)
		return;
	char msg[600] = "";
	int ok = 0;
	for (int k = 0; k < nt; k++)
	{
		int j = t[k];
		if (m->vol[j][0] || !mountable (&m->disk.p[j]))
			continue;
		long e = mount_one (m, j);
		size_t l = strlen (msg);
		if (e < 0)
		{
			char et[120];
			err_text (e, et, sizeof et);
			snprintf (msg + l, sizeof msg - l, TR ("%sPartition %d pas montée : %s."), l ? " " : "", m->disk.p[j].num, et);
		}
		else
			ok++;
	}
	refresh ();
	if (!msg[0])
	{
		int last = -1;
		for (int k = 0; k < nt; k++)
			if (m->vol[t[k]][0])
				last = t[k];
		if (ok == 1 && last >= 0)
			snprintf (msg, sizeof msg, TR ("Monté sur %s."), m->point[last]);
		else if (ok > 1)
			snprintf (msg, sizeof msg, TR ("%d volumes montés."), ok);
	}
	status (msg);
}

/* -> 0 démonté, 1 refusé (fichiers ouverts, pas forcé), < 0 erreur */
static long unmount_one (struct img *m, int j, int ask)
{
	char svc[32];
	snprintf (svc, sizeof svc, "fs.%s", m->vol[j]);
	long ch = sys2 (SVC_OPEN, (long) svc, 300);
	if (ch >= 0)
	{
		static struct msg s;
		memset (&s, 0, sizeof s);
		s.op = FS_SYNC;
		long r = sys2 (SVC_CALL, ch, (long) &s);
		if (r >= 0 && s.op > 0 && ask)
		{
			char q[300];
			snprintf (q, sizeof q, TR ("%ld fichiers sont encore ouverts sur %s. Démonter quand même ?"), s.op, m->point[j]);
			if (!ui_message ((long) TR ("Images disque"), (long) q, UM_YESNO))
				return 1;
		}
	}
	static struct msg v;
	memset (&v, 0, sizeof v);
	v.op = VFS_UNMOUNT;
	snprintf (v.data, sizeof v.data, "%s", m->vol[j]);
	v.len = (int) strlen (v.data) + 1;
	return vfs_call (&v);
}

static int do_unmount (int r, int ask)
{
	struct img *m = &imgs[rows[r].img];
	int t[DP_PARTS], nt = targets (r, t), n = 0, fail = 0;
	for (int k = 0; k < nt; k++)
	{
		if (!m->vol[t[k]][0])
			continue;
		long e = unmount_one (m, t[k], ask);
		if (e == 0)
			n++;
		else
			fail = 1;
	}
	usleep (300000);	/* (le volume part à la fin de son service) */
	refresh ();
	char msg[200];
	if (fail)
		snprintf (msg, sizeof msg, "%s", TR ("Un volume n'a pas été démonté."));
	else if (n == 1)
		snprintf (msg, sizeof msg, "%s", TR ("Volume démonté. L'image est libérée quand aucun de ses volumes n'est monté."));
	else
		snprintf (msg, sizeof msg, TR ("%d volumes démontés. L'image est libérée quand aucun de ses volumes n'est monté."), n);
	status (msg);
	return fail;
}

static void do_files (void)
{
	int r = sel_row ();
	if (r < 0)
		return;
	struct img *m = &imgs[rows[r].img];
	int t[DP_PARTS], nt = targets (r, t);
	for (int k = 0; k < nt; k++)
		if (m->vol[t[k]][0])
		{
			char prog[] = "/apps/files.app/main";
			char *argv[] = { prog, m->point[t[k]], 0 };
			pid_t pid;
			if (posix_spawn (&pid, prog, 0, 0, argv, environ))
				status (TR ("Fichiers ne se lance pas."));
			return;
		}
}

static void do_forget (void)
{
	int r = sel_row ();
	if (r < 0)
		return;
	int i = rows[r].img, mounted = 0;
	for (int j = 0; j < imgs[i].disk.n; j++)
		mounted |= imgs[i].vol[j][0] != 0;
	if (mounted)		/* tous ses volumes d'abord : la ligne de l'image les vise tous */
		for (int k = 0; k < nrows; k++)
			if (rows[k].img == i)
			{
				if (do_unmount (k, 1))
					return;
				break;
			}
	memmove (&imgs[i], &imgs[i + 1], (size_t) (nimg - i - 1) * sizeof imgs[0]);
	nimg--;
	fill_list ();
	show_details ();
	status (TR ("Image retirée de la liste."));
}

/* un disque de GameCube ou de Wii (ses marques en 0x1C, 0x18) : l'émulateur GameCube l'ouvre (.iso est aux deux apps :
 * /etc/fileassoc.ini le donne à celle-ci, qui passe la main) -> 1 si lancé */
static int game_disc (const char *path)
{
	unsigned char h[32];
	int fd = open (path, O_RDONLY);
	if (fd < 0)
		return 0;
	ssize_t n = read (fd, h, sizeof h);
	close (fd);
	if (n < 32)
		return 0;
	uint32_t gc = (uint32_t) h[0x1C] << 24 | h[0x1D] << 16 | h[0x1E] << 8 | h[0x1F];
	uint32_t wii = (uint32_t) h[0x18] << 24 | h[0x19] << 16 | h[0x1A] << 8 | h[0x1B];
	if (gc != 0xC2339F3Du && wii != 0x5D1C9EA3u)
		return 0;
	char prog[] = "/apps/gcemu.app/main";
	char *argv[] = { prog, (char *) path, 0 };
	pid_t pid;
	return posix_spawn (&pid, prog, 0, 0, argv, environ) == 0;
}

/* « Ouvrir une image… », ou un chemin donné (argv) ; mount : ses volumes montés aussitôt */
static void open_path (const char *in, int mount)
{
	char path[464];
	absolute (in, path, sizeof path);
	struct img *m = add_img (path);
	char t[600];
	if (!m)
	{
		snprintf (t, sizeof t, TR (nimg >= IMG_MAX ? "Dix images au plus dans la liste." : "%s : illisible, ou pas un fichier."), base_name (path));
		status (t);
		return;
	}
	refresh ();
	for (int k = 0; k < nrows; k++)		/* la ligne de l'image choisie */
		if (&imgs[rows[k].img] == m)
		{
			ui_w_set_value (w_list, k);
			break;
		}
	show_details ();
	int any = 0;
	for (int j = 0; j < m->disk.n; j++)
		any |= mountable (&m->disk.p[j]);
	if (!any)
	{
		snprintf (t, sizeof t, TR ("%s : aucun système de fichiers que Korin sait lire."), base_name (path));
		status (t);
		return;
	}
	if (mount)
		do_mount ();
	else
		status (TR ("Choisissez un volume, puis Monter."));
}

static void on_open (void)
{
	char p[464];
	ui_file_filter ((long) TR ("Images disque|*.img;*.ima;*.vfd;*.flp;*.dsk;*.bin;*.raw;*.vhd;*.iso;*.hdd|Tous les fichiers|*"));
	if (ui_file_open ((long) "HOME:/", (long) p, sizeof p) != 1)
		return;
	open_path (p, 0);
}

/* ---- la fenêtre */
static void lay_out (long w, long h)
{
	ui_w_move (w_title, 16, 10, 300, 26);
	ui_w_move (w_list, 12, 44, w - 24, h - 210);
	long y = h - 158;
	ui_w_move (w_l1, 16, y, w - 32, 22);
	ui_w_move (w_l2, 16, y + 24, w - 32, 22);
	ui_w_move (w_ro, 16, y + 52, 260, 26);
	long by = h - 74, bx = 12;
	long bw[] = { 170, 110, 120, 170, 160 };
	long *b[] = { &w_open, &w_mount, &w_umount, &w_files, &w_forget };
	for (int i = 0; i < 5; i++)
	{
		ui_w_move (*b[i], bx, by, bw[i], 30);
		bx += bw[i] + 8;
	}
	ui_w_move (w_status, 16, h - 34, w - 32, 22);
}

static void on_resize (long w, long h)
{
	ui_fill (0, 0, w, h, jet[TJ_FACE / 4] & 0xFFFFFF);
	lay_out (w, h);
	ui_w_draw (0);
}

static const char menu_txt[] =
	"MFichier\nI1\tOuvrir une image…\tCtrl+O\n-\nI2\tMonter\tCtrl+M\nI3\tDémonter\tCtrl+D\nI4\tOuvrir dans Fichiers\n"
	"I5\tRetirer de la liste\n-\nI6\tActualiser\tF5\n";

int main (int argc, char **argv)
{
	if (!uikit_open (&ui))
		return 1;
	jet = (const unsigned *) ui_tokens ();
	if (ui_window_ex (-1, -1, W_WANT, H_WANT, (long) TR ("Images disque"), WF_RESIZABLE) <= 0)
		return 1;
	ui_min_size (700, 420);
	ui_menu ((long) menu_txt);
	w_title = ui_label (0, 0, 100, 26, (long) TR ("Images disque"), ULB_TITLE);
	w_list = ui_list (0, 0, 100, 100, UL_HEADER | UL_NOSORT | UL_ICONS);
	ui_list_column (w_list, (long) TR ("Image ou volume"), 250, 0);
	ui_list_column (w_list, (long) TR ("Type"), 160, 0);
	ui_list_column (w_list, (long) TR ("Système de fichiers"), 170, 0);
	ui_list_column (w_list, (long) TR ("Taille"), 80, ULC_RIGHT);
	ui_list_column (w_list, (long) TR ("Monté sur"), 130, 0);
	w_l1 = ui_label (0, 0, 100, 22, (long) "", ULB_BOLD);
	w_l2 = ui_label (0, 0, 100, 22, (long) "", ULB_DIM);
	w_ro = ui_checkbox (0, 0, 100, 26, (long) TR ("Monter en lecture seule"), 0);
	w_open = ui_pushbutton (0, 0, 100, 30, (long) TR ("Ouvrir une image…"), UB_DEFAULT);
	w_mount = ui_pushbutton (0, 0, 100, 30, (long) TR ("Monter"), 0);
	w_umount = ui_pushbutton (0, 0, 100, 30, (long) TR ("Démonter"), 0);
	w_files = ui_pushbutton (0, 0, 100, 30, (long) TR ("Ouvrir dans Fichiers"), 0);
	w_forget = ui_pushbutton (0, 0, 100, 30, (long) TR ("Retirer de la liste"), 0);
	w_status = ui_label (0, 0, 100, 22, (long) "", ULB_DIM);
	ui_on_resize ((long) on_resize, 0);
	ui_fill (0, 0, ui.w, ui.h, jet[TJ_FACE / 4] & 0xFFFFFF);
	lay_out (ui.w, ui.h);
	long volsub = 0;		/* les montages et démontages : le bus (comme Disques) */
	if (buskit_kit_open ())
	{
		long s = bus_subscribe ((long) "korin.storage.volume.*", 0);
		if (s > 0)
			volsub = s;
	}
	refresh ();
	ui_w_draw (0);
	ui_update_all ();
	for (int i = 1; i < argc; i++)		/* imgmount FICHIER... : ouvert et monté */
		if (argv[i][0] && argv[i][0] != '-')
		{
			char ap[464];
			absolute (argv[i], ap, sizeof ap);
			if (argc == 2 && game_disc (ap))	/* (un disque de console seul : à l'émulateur, et rien ici) */
				return 0;
			open_path (argv[i], 1);
		}
	int idle = 0;
	for (;;)
	{
		long t = ui_event (1000);
		if (t == WEV_CLOSE)
			break;
		long id = -1;
		if (t == WEV_MENU)
			id = ui_ev_field (&ui, EV_CODE);
		else if (t == WEV_BUS)
		{
			if (ui_ev_field (&ui, BEV_SUB) == volsub)
				refresh ();
		}
		else if (t > 0)
		{
			long code = 0, taken = 0;
			long w = uikit_w_event (&code, &taken);
			if (w == w_list && code == UN_CHANGE)
				show_details ();
			else if (w == w_list && code == UN_ACTIVATE)
			{
				int r = sel_row ();
				if (r >= 0)
				{
					int tg[DP_PARTS], nt = targets (r, tg), mounted = 0;
					for (int k = 0; k < nt; k++)
						mounted |= imgs[rows[r].img].vol[tg[k]][0] != 0;
					id = mounted ? 4 : 2;
				}
			}
			else if (code == UN_ACTIVATE && w == w_open) id = 1;
			else if (code == UN_ACTIVATE && w == w_mount) id = 2;
			else if (code == UN_ACTIVATE && w == w_umount) id = 3;
			else if (code == UN_ACTIVATE && w == w_files) id = 4;
			else if (code == UN_ACTIVATE && w == w_forget) id = 5;
			else if (!taken && ui_ev_field (&ui, EV_TYPE) == WEV_KEY)
				id = ui_menu_key (0);
		}
		else
		{
			ui_w_idle ();
			if (++idle >= 2)		/* (une image libérée par imgblk : pas d'avis sur le bus) */
			{
				idle = 0;
				int before[IMG_MAX];
				for (int i = 0; i < IMG_MAX; i++)
					before[i] = served[i].on;
				scan_served ();
				for (int i = 0; i < IMG_MAX; i++)
					if (before[i] != served[i].on)
					{
						refresh ();
						break;
					}
			}
		}
		switch (id)
		{
		case 1: on_open (); break;
		case 2: do_mount (); break;
		case 3: { int r = sel_row (); if (r >= 0) do_unmount (r, 1); break; }
		case 4: do_files (); break;
		case 5: do_forget (); break;
		case 6: refresh (); status (""); break;
		default: break;
		}
	}
	return 0;
}
