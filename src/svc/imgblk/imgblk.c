/* imgblk - périphérique bloc sur un fichier image (docs/MICRO-NOYAU.md, section 4),
 * traduction de imgblk.asm : blk.<nom> et ses partitions, en lecture et écriture.
 * Sert à essayer les services de fichiers sans toucher à la carte (« img0
 * /test.img »), et à monter une image disque (l'app Images disque, la commande
 * imgmount : docs/FICHIERS.md, « Images disque »).
 *
 * Arguments : « [-r] [-t] <nom> <fichier> ».
 *  * -r : lecture seule (le fichier est ouvert en lecture ; une image qu'on ne
 *    peut pas ouvrir en écriture l'est aussi d'elle-même) ;
 *  * -t : temporaire (29/11/2026) : imgblk s'arrête de lui-même quand plus
 *    aucun service de fichiers n'est attaché à l'image ni à ses partitions
 *    depuis IDLE_S secondes (démontée de partout : Fichiers, eject, imgmount -u),
 *    ou si personne ne s'y attache dans ce délai ;
 *  * le fichier : le reste de la ligne tel quel (un nom avec des espaces passe),
 *    ou entre guillemets, avec \" et \\ (la ligne que libposix fait de argv).
 * BLK_STATS (ouvert à tous, comme BLK_INFO) rend a = 1 en lecture seule, b = 1
 * s'il est temporaire, c = la taille du fichier en octets, et le chemin de
 * l'image dans les données : l'app et la commande y retrouvent ce qui est servi.
 * Le fichier est un client ordinaire de vfs (AppKit, file_sys), ouvert avant
 * que blk.<nom> ne soit servi : ses lectures et écritures vont directement au
 * service du volume qui le porte, jamais par vfs (un montage en cours n'attend
 * pas sur lui-même). Une image sur le volume qu'elle sert est impossible : le
 * volume n'existe pas avant elle. */
#include "blkserv.h"

#define IDLE_S 10

static long fd;
static char path[464];
static long ro, temp;
static u64 bytes;

/* secteur, nombre, adresse -> 0 ou erreur (E_IO : transfert incomplet) */
static long transfer(u64 sector, u64 count, void *addr, int write)
{
	long r = sys_seek(fd, (long)(sector << 9), 0);
	if (r < 0)
		return r;
	r = write ? sys_write(fd, addr, count << 9) : sys_read(fd, addr, count << 9);
	if (r < 0)
		return r;
	return (u64)r == count << 9 ? 0 : E_IO;
}

static long img_read(void *ctx, u64 sector, u64 count, void *addr, u64 phys)
{
	(void)ctx;
	(void)phys;
	return transfer(sector, count, addr, 0);
}

static long img_write(void *ctx, u64 sector, u64 count, const void *addr, u64 phys)
{
	(void)ctx;
	(void)phys;
	return transfer(sector, count, (void *)addr, 1);
}

static long img_stats(void *ctx, long busy_us, struct msg *m)
{
	(void)ctx;
	(void)busy_us;
	m->a = ro;
	m->b = temp;
	m->c = (i64)bytes;
	m->d = 0;
	u64 n = strlen(path) + 1;
	memcpy(m->data, path, n);
	m->len = (u32)n;
	return 0;
}

static long img_stop(void *ctx)
{
	(void)ctx;
	sys_close(fd);
	return 0;
}

static void img_log(void *ctx, const char *line)
{
	(void)ctx;
	ak_puts("imgblk : ");
	ak_puts(line);
}

int main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	if (!krt_line)
		SVC_QUIT();
	const char *p = krt_line;
	for (;;) { /* les options */
		while (*p == ' ')
			p++;
		if (p[0] == '-' && (p[1] == 'r' || p[1] == 't') && (p[2] == ' ' || !p[2])) {
			if (p[1] == 'r')
				ro = 1;
			else
				temp = 1;
			p += 2;
			continue;
		}
		break;
	}
	static char name[16];
	u64 n = 0;
	while (*p && *p != ' ' && n < sizeof name - 1)
		name[n++] = *p++;
	name[n] = 0;
	while (*p == ' ')
		p++;
	if (!n || !*p)
		SVC_QUIT();
	n = 0;
	if (*p == '"') { /* entre guillemets : \" et \\ */
		for (p++; *p && *p != '"' && n < sizeof path - 1; p++) {
			if (*p == '\\' && (p[1] == '"' || p[1] == '\\'))
				p++;
			path[n++] = *p;
		}
	} else {
		while (*p && n < sizeof path - 1)
			path[n++] = *p++;
		while (n && (path[n - 1] == ' ' || path[n - 1] == '\n' || path[n - 1] == '\r'))
			n--;
	}
	path[n] = 0;
	if (!n)
		SVC_QUIT();
	long st[2];
	if (sys_stat(path, st) < 0 || (st[1] & ATTR_DIR)) /* taille de l'image */
		SVC_QUIT();
	bytes = (u64)st[0];
	fd = ro ? E_PERM : sys_open(path, O_READ | O_WRITE);
	if (fd < 0) { /* (lecture seule demandée, ou pas le droit d'écrire : en lecture) */
		ro = 1;
		fd = sys_open(path, O_READ);
	}
	if (fd < 0)
		SVC_QUIT();
	static struct blk_driver d; /* le pilote (src/svc/common/blkserv.h) */
	d.version = BLK_DRIVER_V4;
	d.name = name;
	d.sectors = bytes >> 9;
	d.read_only = ro;
	d.read = img_read;
	d.write = ro ? 0 : img_write;
	d.stats = img_stats;
	d.stop = img_stop;
	d.log = temp ? img_log : 0; /* (une image d'essai de services.txt reste muette, comme avant) */
	d.idle_exit_s = temp ? IDLE_S : 0;
	blk_serve(&d);
}
