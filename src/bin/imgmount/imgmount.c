/* imgmount - monter une image disque (docs/FICHIERS.md, « Images disque » ; 29/11/2026) :
 *   imgmount                        les images servies (blk.img0…) : leur fichier, et leurs volumes montés
 *   imgmount -l IMAGE               ce qu'il y a dans l'image (table, partitions, systèmes de fichiers), sans la monter
 *   imgmount [-r] IMAGE [PARTITION] sert l'image (le service imgblk, sous un nom libre imgN) et monte ses volumes :
 *                                   sans table (une disquette, une ISO) sur /media/imgN, une partition K sur
 *                                   /media/imgNpK (PARTITION 0 : le disque entier d'une ISO hybride) ; sans PARTITION,
 *                                   chaque volume que Korin sait lire ; -r : en lecture seule (ISO 9660, UDF : toujours)
 *   imgmount -u [-f] POINT|imgN     démonte un volume (/media/img0p1, img0p1, /media/img0) ou tous ceux d'une image
 *                                   (img0 : aussi ses partitions) ;
 *                                   l'image est libérée d'elle-même dès qu'aucun volume ne s'en sert (imgblk -t)
 * « HOME:/a » devient le chemin du dossier personnel ($HOME). -s 2048 (essai) : imgblk présente l'image en secteurs de 2048 octets, comme
 * un lecteur de CD (le disque entier seulement : isofs, pas fatfs). Une image déjà servie (le même fichier) est reprise sous son nom. Le service imgblk se lance avec les droits
 * de l'administrateur (uid 0 : sudo imgmount …) ; monter et démonter, non (vfs permet blk.img* sous /media).
 * Codes : 0, 1 (refus, erreur), 2 (usage). */
#include "korinrt.h"
#include "../../lib/diskprobe/diskprobe.c"

#define BLK_STATS 7
#define IMG_MAX 10

/* ---- l'image : lecture pour diskprobe */
static long img_fd = -1;

static long rd(void *ctx, uint64_t sector, unsigned n, void *buf)
{
	(void)ctx;
	long r = sys_seek(img_fd, (long)(sector << 9), 0);
	if (r < 0)
		return r;
	r = sys_read(img_fd, buf, (u64)n << 9);
	if (r < 0)
		return r;
	if ((u64)r < (u64)n << 9) /* (la fin de l'image : des zéros) */
		memset((u8 *)buf + r, 0, ((u64)n << 9) - (u64)r);
	return 0;
}

static struct dp_disk disk;

/* chemin -> l'image sondée dans disk -> 0, < 0 (et le message) */
static long probe(const char *path, u64 *bytes)
{
	long st[2];
	if (sys_stat(path, st) < 0 || (st[1] & ATTR_DIR)) {
		err_puts(path);
		err_say(" : pas un fichier image\n");
		return E_NOENT;
	}
	*bytes = (u64)st[0];
	img_fd = sys_open(path, O_READ);
	if (img_fd < 0) {
		err_puts(path);
		err_say(" : illisible\n");
		return img_fd;
	}
	long r = dp_probe(rd, 0, (u64)st[0] >> 9, &disk);
	sys_close(img_fd);
	img_fd = -1;
	if (r < 0) {
		err_puts(path);
		err_say(" : illisible\n");
	}
	return r;
}

/* ---- les images servies : BLK_STATS d'imgblk (a lecture seule, b temporaire, c octets ; données : le fichier) */
struct served {
	int on;
	long ro, temp;
	u64 bytes;
	char path[464];
};
static struct served imgs[IMG_MAX];

/* v en décimal dans t (24 o) -> t */
static char *num(u64 v, char *t)
{
	fmt_dec(v, t);
	return t;
}

static void blk_name(char *o, int n, long part)
{
	char t[24];
	char *e = str_cat(str_cat(o, "blk.img"), num((u64)n, t));
	if (part > 0)
		str_cat(str_cat(e, "p"), num((u64)part, t));
}

static void served_scan(void)
{
	for (int n = 0; n < IMG_MAX; n++) {
		struct served *s = &imgs[n];
		s->on = 0;
		char name[32] = "";
		blk_name(name, n, 0);
		long ch = korin_sys2(SYS_SVC_OPEN, name, 0);
		if (ch < 0)
			continue;
		u8 m[MSG_SIZE] __attribute__((aligned(8)));
		memset(m, 0, sizeof m);
		*(u64 *)(m + MSG_OP) = BLK_STATS;
		*(i64 *)(m + MSG_A) = -1;
		s->on = 1;
		s->path[0] = 0;
		if (korin_sys2(SYS_SVC_CALL, ch, m) < 0 || *(i64 *)(m + MSG_OP) < 0)
			continue; /* (un imgblk plus ancien : pas de BLK_STATS) */
		s->ro = *(i64 *)(m + MSG_A);
		s->temp = *(i64 *)(m + MSG_B);
		s->bytes = *(u64 *)(m + MSG_C);
		m[MSG_SIZE - 1] = 0;
		str_cat(s->path, (const char *)m + MSG_DATA);
	}
}

/* un chemin absolu (le dossier courant devant un chemin relatif ; « ./ » et « ../ » résolus) */
static void absolute(const char *in, char *out, u64 max)
{
	char t[1024]; /* (str_cat copie à l'adresse donnée et rend la fin : on écrit à la suite par elle) */
	t[0] = 0;
	char *e = t;
	const char *home = getenv("HOME"); /* « HOME:/a » -> « /home/a » : imgblk tourne en uid 0, pour qui HOME: est « / » */
	int done = 0;
	if (!strncmp(in, "HOME:", 5) && home && home[0] == '/' && str_len(home) < 200) {
		e = str_cat(t, home);
		in += 5;
		if (*in != '/')
			e = str_cat(e, "/");
		done = 1;
	}
	if (!done && in[0] != '/' && !(in[0] == 'H' && !strncmp(in, "HOME:", 5))) {
		if (sys_getcwd(t, sizeof t - 2) < 0)
			t[0] = 0;
		e = t + str_len(t);
		if (t[0] && e[-1] != '/')
			e = str_cat(e, "/");
	}
	if ((e - t) + str_len(in) >= (long)sizeof t)
		e = t;
	str_cat(e, in);
	/* les composants : « . » sauté, « .. » retire le précédent */
	u64 o = 0;
	const char *p = t;
	if (!strncmp(p, "HOME:", 5)) { /* (l'alias gardé tel quel) */
		for (int k = 0; k < 5; k++)
			out[o++] = p[k];
		p += 5;
	}
	u64 base = o;
	while (*p && o < max - 2) {
		while (*p == '/')
			p++;
		if (!*p)
			break;
		const char *q = p;
		while (*q && *q != '/')
			q++;
		u64 len = (u64)(q - p);
		if (len == 1 && p[0] == '.') {
		} else if (len == 2 && p[0] == '.' && p[1] == '.') {
			while (o > base && out[o - 1] != '/')
				o--;
			if (o > base)
				o--;
		} else if (o + len + 1 < max) {
			out[o++] = '/';
			memcpy(out + o, p, len);
			o += len;
		}
		p = q;
	}
	if (o == base)
		out[o++] = '/';
	out[o] = 0;
}

/* ---- les volumes montés d'une image : sources « blk.imgN » ou « blk.imgNpK » */
static int src_of_img(const char *src, int n, long *part)
{
	char b[32] = "";
	blk_name(b, n, 0);
	long l = str_len(b);
	if (strncmp(src, b, (size_t)l))
		return 0;
	if (!src[l]) {
		*part = 0;
		return 1;
	}
	if (src[l] != 'p' || src[l + 1] < '1' || src[l + 1] > '9')
		return 0;
	*part = (long)parse_dec(src + l + 1);
	return 1;
}

static void size_txt(u64 b)
{
	vu_size(b);
}

static void list_disk(void)
{
	if (disk.table == DP_TABLE_NONE)
		out_say("sans table de partitions\n");
	else {
		out_say(disk.table == DP_TABLE_GPT ? "table GPT" : "table MBR");
		if (disk.note[0]) {
			out_puts(" (");
			out_say(disk.note);
			out_putc(')');
		}
		out_nl();
	}
	for (int i = 0; i < disk.n; i++) {
		struct dp_part *p = &disk.p[i];
		out_puts("  ");
		if (p->num) {
			out_say("partition ");
			out_putn((u64)p->num);
		} else
			out_say(disk.table == DP_TABLE_NONE ? "disque entier" : "disque entier (image hybride)");
		out_puts(" : ");
		out_say(dp_fs_name(p->fs));
		if (p->extra[0]) {
			out_puts(" (");
			out_say(p->extra);
			out_putc(')');
		}
		if (p->label[0]) {
			out_puts(" « ");
			out_puts(p->label);
			out_puts(" »");
		}
		out_puts(", ");
		size_txt(p->count << 9);
		if (p->num) {
			out_puts(", ");
			out_say(dp_type_name(p));
			if (p->name[0]) {
				out_puts(" « ");
				out_puts(p->name);
				out_puts(" »");
			}
		}
		if (!dp_fs_service(p->fs))
			out_say(" (Korin ne sait pas le lire)");
		out_nl();
	}
}

static int list_served(void)
{
	served_scan();
	long nv = vu_list();
	static char copy[VU_MAX * VU_ENT];
	if (nv > 0)
		mem_move(copy, vu_msg + MSG_DATA, (u64)nv * VU_ENT);
	int any = 0;
	for (int n = 0; n < IMG_MAX; n++) {
		struct served *s = &imgs[n];
		if (!s->on)
			continue;
		any = 1;
		out_puts("img");
		out_putn((u64)n);
		out_puts("  ");
		out_puts(s->path[0] ? s->path : "?");
		if (s->ro)
			out_say(", lecture seule");
		out_nl();
		for (long k = 0; k < nv; k++) {
			char *e = copy + k * VU_ENT;
			long part;
			if (!src_of_img(e + VU_SRC, n, &part))
				continue;
			vu_name(e);
			out_puts("  ");
			out_puts(vu_aff);
			out_puts("  (");
			out_puts(e + VU_SRC);
			out_putc(' ');
			out_puts(e + VU_FS);
			out_puts(")\n");
		}
	}
	if (!any)
		out_say("(aucune image servie)\n");
	return 0;
}

/* ---- servir l'image */

/* une ligne d'arguments pour imgblk : le chemin entre guillemets, \" et \\ */
static void quote(char *o, const char *s)
{
	*o++ = '"';
	for (; *s; s++) {
		if (*s == '"' || *s == '\\')
			*o++ = '\\';
		*o++ = *s;
	}
	*o++ = '"';
	*o = 0;
}

/* -> le numéro N de blk.imgN qui sert path (le même fichier déjà servi, sinon un imgblk lancé), < 0 : erreur */
static long sector_opt; /* -s 2048 (essai) : imgblk présente des secteurs de cette taille, comme un lecteur de CD */

static long serve(const char *path, int ro, const char *arg)
{
	served_scan();
	for (int n = 0; n < IMG_MAX; n++)
		if (imgs[n].on && str_eq(imgs[n].path, path)) {
			if (ro && !imgs[n].ro) {
				out_say("(l'image est déjà servie en écriture, sous ce nom : ");
				out_puts("img");
				out_putn((u64)n);
				out_puts(")\n");
			}
			return n;
		}
	int n = 0;
	for (; n < IMG_MAX; n++) {
		char name[32] = "";
		blk_name(name, n, 0);
		if (!imgs[n].on && korin_sys2(SYS_SVC_OPEN, name, 0) < 0)
			break;
	}
	if (n == IMG_MAX) {
		err_say("imgmount : déjà dix images servies (img0 à img9)\n");
		return E_NOMEM;
	}
	static char args[1100];
	char t[24];
	args[0] = 0;
	char *e = str_cat(args, ro ? "-t -r " : "-t ");
	if (sector_opt) {
		e = str_cat(e, "-s ");
		e = str_cat(e, num((u64)sector_opt, t));
		e = str_cat(e, " ");
	}
	e = str_cat(e, "img");
	e = str_cat(e, num((u64)n, t));
	e = str_cat(e, " ");
	quote(e, path);
	long pid = f_spawn("/sys/svc/imgblk", args);
	if (pid < 0) {
		if (pid == E_PERM) {
			err_say("imgmount : le service imgblk demande les droits de l'administrateur : sudo imgmount ");
			err_puts(ro ? "-r " : "");
			err_puts(arg);
			err_puts("\n");
			return pid;
		}
		err_say("imgmount : le service imgblk ne se lance pas : ");
		vu_err(pid);
		err_puts("\n");
		return pid;
	}
	char name[32] = "";
	blk_name(name, n, 0);
	if (korin_sys2(SYS_SVC_OPEN, name, 3000) < 0) {
		err_puts(path);
		err_say(" : imgblk n'a pas servi l'image (fichier illisible ?)\n");
		return E_IO;
	}
	return n;
}

static int mount_part(int n, const struct dp_part *p)
{
	char src[32] = "", point[48], t[24];
	blk_name(src, n, p->num);
	char *e = str_cat(str_cat(point, "/media/img"), num((u64)n, t));
	if (p->num)
		str_cat(str_cat(e, "p"), num((u64)p->num, t));
	const char *svc = dp_fs_service(p->fs);
	if (korin_sys2(SYS_SVC_OPEN, src, 3000) < 0) { /* (la partition s'inscrit après le disque) */
		err_puts(src);
		err_say(" : pas servi\n");
		return 1;
	}
	if (vu_name(point) && vu_find(vu_vol)) {
		out_puts(point);
		out_say(" est déjà monté\n");
		return 0;
	}
	long r = vu_mount(point, src, svc);
	if (r < 0) {
		err_puts(point);
		err_say(" pas monté : ");
		if (r == E_NOMEM)
			err_say("plus de place pour un volume (vfs en tient 8 en tout)");
		else
			vu_err(r);
		err_puts("\n");
		return 1;
	}
	out_puts(point);
	out_say(" monté (");
	out_say(dp_fs_name(p->fs));
	if (p->label[0]) {
		out_puts(" « ");
		out_puts(p->label);
		out_puts(" »");
	}
	out_puts(", ");
	out_puts(src);
	out_putc(' ');
	out_puts(svc);
	out_puts(")\n");
	return 0;
}

static int do_mount(const char *arg, int ro, const char *partarg)
{
	static char path[464];
	absolute(arg, path, sizeof path);
	u64 bytes;
	if (probe(path, &bytes) < 0)
		return 1;
	long want = -1;
	if (partarg) {
		want = (long)parse_dec(partarg);
		if (partarg[0] == 'p')
			want = (long)parse_dec(partarg + 1);
	}
	int targets = 0, opt = 0;
	for (int i = 0; i < disk.n; i++)
		if (want < 0 ? dp_fs_service(disk.p[i].fs) && !dp_redundant(&disk, i)
			     : disk.p[i].num == want && dp_fs_service(disk.p[i].fs)) {
			targets++;
			opt |= dp_optical_fs(disk.p[i].fs);
		}
	if (!targets) {
		out_puts(path);
		out_say(" : rien à monter\n");
		list_disk();
		return 1;
	}
	if (opt) /* (un disque optique : toujours en lecture seule, toute l'image) */
		ro = 1;
	long n = serve(path, ro, arg);
	if (n < 0)
		return 1;
	int rc = 0;
	for (int i = 0; i < disk.n; i++)
		if (want < 0 ? dp_fs_service(disk.p[i].fs) && !dp_redundant(&disk, i)
			     : disk.p[i].num == want && dp_fs_service(disk.p[i].fs))
			rc |= mount_part((int)n, &disk.p[i]);
	return rc;
}

/* ---- démonter */

static int unmount_one(const char *vol, const char *aff, int force)
{
	long r = vu_sync(vol);
	if (r > 0 && !force) {
		char t[32];
		err_puts(aff);
		err_say(" pas démonté : fichiers ouverts : ");
		fmt_dec((u64)r, t);
		err_puts(t);
		err_say(" (fermez-les, ou imgmount -u -f)\n");
		return 1;
	}
	r = vu_unmount(vol);
	if (r < 0) {
		err_puts(aff);
		err_say(" pas démonté : ");
		vu_err(r);
		err_puts("\n");
		return 1;
	}
	out_puts(aff);
	out_say(" démonté\n");
	return 0;
}

static int do_unmount(const char *arg, int force)
{
	if (!vu_name(arg))
		return 2;
	char vol[16], aff[64];
	vol[0] = aff[0] = 0;
	str_cat(vol, vu_vol);
	str_cat(aff, vu_aff);
	int image = !strncmp(vol, "img", 3) && vol[3] >= '0' && vol[3] <= '9' && !vol[4] && arg[0] != '/';
	char *e = image ? 0 : vu_find(vol); /* (« img2 » : l'image, tous ses volumes ; « /media/img2 » : ce volume) */
	if (e) { /* un volume */
		long part;
		int n;
		for (n = 0; n < IMG_MAX; n++)
			if (src_of_img(e + VU_SRC, n, &part))
				break;
		if (n == IMG_MAX) {
			err_puts(aff);
			err_say(" n'est pas le volume d'une image (eject pour une clé USB)\n");
			return 1;
		}
		return unmount_one(vol, aff, force);
	}
	/* « imgN » : tous ses volumes */
	if (strncmp(vol, "img", 3) || vol[3] < '0' || vol[3] > '9' || vol[4]) {
		err_puts(aff);
		err_say(" n'est pas monté\n");
		return 1;
	}
	int n = vol[3] - '0';
	long nv = vu_list();
	static char copy[VU_MAX * VU_ENT];
	if (nv > 0)
		mem_move(copy, vu_msg + MSG_DATA, (u64)nv * VU_ENT);
	int rc = 0, done = 0;
	for (long k = 0; k < nv; k++) {
		char *v = copy + k * VU_ENT;
		long part;
		if (!src_of_img(v + VU_SRC, n, &part))
			continue;
		vu_name(v);
		char a2[64] = "";
		str_cat(a2, vu_aff);
		rc |= unmount_one(v, a2, force);
		done++;
	}
	served_scan();
	if (!done && !imgs[n].on) {
		err_puts(vol);
		err_say(" : aucune image servie sous ce nom\n");
		return 1;
	}
	if (!rc) {
		out_puts(vol);
		out_say(imgs[n].on && !imgs[n].temp ? " : plus aucun volume monté (l'image reste servie : imgblk sans -t)\n"
						    : " : plus aucun volume monté, l'image est libérée dans quelques secondes\n");
	}
	return rc;
}

int main(int argc, char **argv)
{
	int ro = 0, un = 0, force = 0, lst = 0;
	const char *a[2] = {0, 0};
	int na = 0;
	for (int i = 1; i < argc; i++) {
		const char *s = argv[i];
		if (s[0] == '-' && s[1] && !s[2]) {
			if (s[1] == 'r')
				ro = 1;
			else if (s[1] == 'u')
				un = 1;
			else if (s[1] == 'f')
				force = 1;
			else if (s[1] == 'l')
				lst = 1;
			else if (s[1] == 's' && i + 1 < argc) { /* -s 2048 : essai, des secteurs de lecteur de CD */
				sector_opt = (long)parse_dec(argv[++i]);
				if (sector_opt != 512 && sector_opt != 2048 && sector_opt != 4096)
					goto usage;
			}
			else
				goto usage;
			continue;
		}
		if (na == 2)
			goto usage;
		a[na++] = s;
	}
	if (un) {
		if (na != 1 || ro || lst)
			goto usage;
		int r = do_unmount(a[0], force);
		if (r == 2)
			goto usage;
		return r;
	}
	if (force)
		goto usage;
	if (!na) {
		if (ro || lst)
			goto usage;
		return list_served();
	}
	if (lst) {
		if (na != 1 || ro)
			goto usage;
		static char path[464];
		absolute(a[0], path, sizeof path);
		u64 bytes;
		if (probe(path, &bytes) < 0)
			return 1;
		out_puts(path);
		out_say(" : ");
		size_txt(bytes);
		out_say(", ");
		list_disk();
		return 0;
	}
	return do_mount(a[0], ro, a[1]);
usage:
	err_say("usage : imgmount [-r] IMAGE [PARTITION] | imgmount -l IMAGE | imgmount -u [-f] POINT|imgN | imgmount\n");
	return 2;
}
