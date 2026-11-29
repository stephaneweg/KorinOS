/* isofs - service de fichiers des disques optiques, en lecture seule (29/11/2026, docs/FICHIERS.md 4.7) : ISO 9660
 * (niveaux 1 à 3, plus de 4 Go en plusieurs extents), Joliet, Rock Ridge, UDF 1.02 à 2.60 (lu par isor.c). Monté par
 * vfs comme les autres (« mount /media/img0 blk.img0 isofs » ; imgmount et l'app Images disque le choisissent pour une
 * image .iso), il s'enregistre sous « fs.<volume> » et répond au protocole de src/inc/fs.inc, comme ext4fs (fichiers
 * ouverts, propriétaires et tampons : fsowner.c).
 *  * L'arbre lu : UDF s'il y en a un (une image d'installation de Windows n'a qu'un README dans sa partie ISO 9660),
 *    sinon Rock Ridge (noms POSIX), sinon Joliet (noms longs), sinon ISO 9660 (noms 8.3 en minuscules). Les liens
 *    symboliques ne sont pas montrés (Korin n'en a pas).
 *  * Tout ce qui écrirait (ouvrir pour écrire, créer, effacer, renommer, dater) rend E_ROFS.
 *  * Il ne dépend que de l'interface bloc (BLK_INFO, BLK_ATTACH, BLK_READ), comme fatfs et ext4fs : une image servie par
 *    imgblk (blk.imgN, ou la partition d'une ISO hybride) aujourd'hui, un vrai lecteur demain (« cd0 = blk.cd0, isofs »
 *    dans /etc/mounts.txt), toujours en lecture seule. La taille des secteurs du périphérique vient de BLK_INFO (c) :
 *    512 (imgblk, clés, disques), 2048 (le secteur d'un CD), 4096 ; isor lit en secteurs de 512, isofs traduit.
 *  * Les secteurs : un cache de blocs de 2048 octets (le tampon partagé avec le service bloc) pour les dossiers et
 *    les descripteurs ; les lectures de fichiers de 8 Ko et plus passent à côté, par 64 Ko.
 *  * Les noms : la casse exacte, sinon sans la casse ASCII (les habitudes du FAT). */
#include "fsowner.h"
#include "isor.h"

#define OUV_MAX 64
#define SLOTS 512                      /* blocs de 2048 octets en cache (1 Mo) */
#define ZONE_SECT 128                  /* la zone de transfert direct : 64 Ko */
#define PARTAGE (SLOTS * 2048 + ZONE_SECT * 512)
#define E_ROFS -30
#define BLK_INFO 1
#define BLK_ATTACH 2
#define BLK_READ 3

struct ouvert {
	u64 owner; /* 0 : entrée libre */
	i64 pos;
	u64 dpos, drang; /* (dossier) la position de l'entrée de rang drang */
	struct isor_node n;
};

static char nom_svc[32], nom_blk[32];
static struct msg msg __attribute__((aligned(16)));
static struct msg msg_blk __attribute__((aligned(16)));
static long canal_blk, req_cour;
static struct ouvert ouverts[OUV_MAX];
static struct isor fs;
static u8 *cache;
static u64 tags[SLOTS]; /* bloc + 1 (0 : vide) */
static u64 secteurs; /* du périphérique, en secteurs de 512 octets */
static u64 ss = 512;  /* octets par secteur du périphérique (BLK_INFO c) : 512 (imgblk, clés), 2048 (un lecteur de CD) */
static struct isor_node tmp_node, dir_child;

/* ---- périphérique bloc et cache */

static long blk_request(long op, u64 sector, u64 count, void *addr)
{
	msg_blk.op = op;
	msg_blk.a = sector;
	msg_blk.b = count;
	msg_blk.c = (i64)addr;
	msg_blk.len = 0;
	return korin_sys2(SYS_SVC_CALL, canal_blk, &msg_blk);
}

/* secteur (512 octets) -> son secteur du périphérique ; un bloc de 2048 octets = 2048 / ss secteurs du périphérique */
#define DEV(s512) ((s512) / (ss >> 9))

/* secteurs de 512 octets -> 0 ; les petites lectures par le cache (blocs de 2048 octets), les grandes à côté (alignées
 * sur les secteurs du périphérique) */
static long rd(void *ctx, uint64_t sector, uint32_t n, void *buf)
{
	(void)ctx;
	u8 *d = buf;
	if (sector + n > secteurs)
		return E_IO;
	u64 per = ss >> 9; /* secteurs de 512 par secteur du périphérique */
	if (n >= 16 && !(sector % per) && !(n % per)) {
		u8 *zone = cache + SLOTS * 2048;
		while (n) {
			u32 k = n < ZONE_SECT ? n : ZONE_SECT; /* (64 Ko : un multiple de 2048 et de 4096) */
			k -= k % per;
			if (blk_request(BLK_READ, DEV(sector), k / per, zone))
				return E_IO;
			memcpy(d, zone, (u64)k << 9);
			d += (u64)k << 9;
			sector += k;
			n -= k;
		}
		return 0;
	}
	for (; n; n--, sector++, d += 512) {
		u64 block = sector >> 2, slot = block % SLOTS; /* (blocs de 2048 octets : 4 secteurs de 512) */
		u8 *p = cache + slot * 2048;
		if (tags[slot] != block + 1) {
			tags[slot] = 0;
			u64 first = block << 2, cnt = secteurs - first < 4 ? secteurs - first : 4;
			if (ss <= 2048) {
				if (blk_request(BLK_READ, DEV(first), (cnt + per - 1) / per, p))
					return E_IO;
			} else { /* (secteurs de 4096 : le secteur entier dans la zone, puis sa moitié) */
				u8 *zone = cache + SLOTS * 2048;
				if (blk_request(BLK_READ, DEV(first), 1, zone))
					return E_IO;
				memcpy(p, zone + ((first % per) << 9), 2048);
			}
			tags[slot] = block + 1;
		}
		memcpy(d, p + ((sector & 3) << 9), 512);
	}
	return 0;
}

/* ---- fichiers ouverts */

static long kerr(long r)
{
	return r == -2 ? E_NOENT : r == -20 ? E_NOTDIR : r == -22 ? E_INVAL : r < 0 ? E_IO : r;
}

static long ouvert_de(struct msg *m)
{
	u64 num = m->a;
	if (num >= OUV_MAX || !ouverts[num].owner)
		return E_INVAL;
	long r = fo_access(m, num);
	return r ? r : (long)num;
}

static long fichier_de(struct msg *m)
{
	long e = ouvert_de(m);
	if (e >= 0 && ouverts[e].n.dir)
		return E_INVAL;
	return e;
}

static void ouvert_liberer(long num)
{
	ouverts[num].owner = 0;
}

/* ---- opérations */

/* 1 ouvrir(a drapeaux, chemin) -> b numéro, c attributs, d taille ; pour écrire : E_ROFS */
static long op_ouvrir(struct msg *m)
{
	open_extras_take(m);
	if (m->a & (O_WRITE | O_CREATE | O_TRUNC | O_APPEND))
		return E_ROFS;
	long r = isor_lookup(&fs, (const char *)m->data, &tmp_node);
	if (r)
		return kerr(r);
	long e = -1;
	for (long i = 0; i < OUV_MAX && e < 0; i++)
		if (!ouverts[i].owner)
			e = i;
	if (e < 0)
		return E_MFILE;
	long owner = proprietaire(m);
	fo_own_clear(e);
	if (!fo_own_add(e, owner))
		return E_MFILE;
	struct ouvert *o = &ouverts[e];
	o->owner = owner;
	o->pos = 0;
	o->dpos = o->drang = 0;
	memcpy(&o->n, &tmp_node, sizeof o->n);
	m->b = e;
	m->c = tmp_node.dir ? ATTR_DIR : ATTR_FILE;
	m->d = tmp_node.dir ? 0 : tmp_node.size;
	open_extras_put(m);
	return 0;
}

/* 2 stat(chemin) -> b taille, c attributs, d date */
static long op_stat(struct msg *m)
{
	long r = isor_lookup(&fs, (const char *)m->data, &tmp_node);
	if (r)
		return kerr(r);
	m->b = tmp_node.dir ? 0 : tmp_node.size;
	m->c = tmp_node.dir ? ATTR_DIR : ATTR_FILE;
	m->d = tmp_node.mtime > 0 ? tmp_node.mtime : 0;
	return 0;
}

static i64 position_lire(struct msg *m, long e)
{
	return m->b == FS_POS_CUR ? ouverts[e].pos : m->b;
}

static void position_apres(struct msg *m, long e, long done, i64 pos)
{
	if (done < 0)
		return;
	pos += done;
	m->d = pos;
	if (m->b == FS_POS_CUR)
		ouverts[e].pos = pos;
}

static long lire(long e, i64 pos, void *dst, u64 n)
{
	if (pos < 0)
		return E_INVAL;
	long r = isor_read(&fs, &ouverts[e].n, (u64)pos, dst, n);
	return r < 0 ? E_IO : r;
}

/* 10 lire(a numéro, b position, c octets) -> octets (données), d position après */
static long op_lire(struct msg *m)
{
	long e = fichier_de(m);
	if (e < 0)
		return e;
	i64 pos = position_lire(m, e);
	u64 n = (u64)m->c > FS_DATA_MAX ? FS_DATA_MAX : (u64)m->c;
	long r = lire(e, pos, m->data, n);
	m->len = r > 0 ? (u32)r : 0;
	position_apres(m, e, r, pos);
	return r;
}

/* 15 lire_t(a numéro, b position, c octets) : au début du tampon de l'appelant */
static long op_lire_t(struct msg *m)
{
	long e = fichier_de(m);
	if (e < 0)
		return e;
	u8 *buf = tampon_de(m);
	if (!buf || (u64)m->c > FS_BUFFER_SIZE)
		return E_INVAL;
	i64 pos = position_lire(m, e);
	long r = lire(e, pos, buf, m->c);
	position_apres(m, e, r, pos);
	return r;
}

/* 17 lire_d(a numéro, b position, c octets, d adresse) : dans la mémoire de l'appelant */
static long op_lire_d(struct msg *m)
{
	long e = fichier_de(m);
	if (e < 0)
		return e;
	if ((u64)m->c > FS_DIRECT_MAX)
		return E_INVAL;
	long va = korin_sys4(SYS_SVC_MAP_CALLER, req_cour, m->d, m->c, MC_WRITE);
	if (va < 0)
		return va;
	i64 pos = position_lire(m, e);
	long r = lire(e, pos, (void *)va, m->c); /* (démappé par SVC_REPLY) */
	position_apres(m, e, r, pos);
	return r;
}

/* 26 position(a numéro, b décalage, c origine) -> position */
static long op_position(struct msg *m)
{
	long e = fichier_de(m);
	if (e < 0)
		return e;
	u64 org = m->c;
	if (org > 2)
		return E_INVAL;
	i64 base = org == 1 ? ouverts[e].pos : org == 2 ? (i64)ouverts[e].n.size : 0;
	i64 p = (i64)((u64)base + (u64)m->b);
	if (p < 0)
		return E_INVAL;
	ouverts[e].pos = p;
	m->b = p;
	return p;
}

/* 13 lire_rep(a numéro, b rang) -> 1 (données : nom[256], taille, attributs), 0 en fin */
static long op_lire_rep(struct msg *m)
{
	long e = ouvert_de(m);
	if (e < 0)
		return e;
	struct ouvert *o = &ouverts[e];
	if (!o->n.dir)
		return E_INVAL;
	u64 rang = m->b;
	if (rang < o->drang) /* (en arrière : depuis le début) */
		o->dpos = o->drang = 0;
	static char name[ISOR_NAME];
	for (;;) {
		long r = isor_readdir(&fs, &o->n, &o->dpos, name, &dir_child);
		if (r <= 0)
			return r < 0 ? E_IO : 0;
		if (o->drang++ == rang)
			break;
	}
	memset(m->data, 0, 272);
	u64 n = strlen(name);
	if (n > 255) /* (pas au milieu d'un caractère) */
		for (n = 255; n && ((u8)name[n] & 0xC0) == 0x80; n--)
			;
	memcpy(m->data, name, n);
	u64 *t = (u64 *)(m->data + 256);
	t[0] = dir_child.dir ? 0 : dir_child.size;
	t[1] = dir_child.dir ? ATTR_DIR : ATTR_FILE;
	m->len = 272;
	return 1;
}

/* 12 fermer(a numéro) */
static long op_fermer(struct msg *m)
{
	u64 num = m->a;
	if (num >= OUV_MAX || !ouverts[num].owner)
		return E_INVAL;
	long r = fo_access(m, num);
	if (r)
		return r;
	if (fo_own_close(m, num))
		ouverts[num].owner = 0;
	return 0;
}

/* 19 info -> a octets du volume, b libres (0), c octets par bloc, d FS_T_ISO9660 ou FS_T_UDF ; données : étiquette */
static long op_info(struct msg *m)
{
	m->a = fs.bytes;
	m->b = 0;
	m->c = fs.lbs;
	m->d = fs.kind == ISOR_UDF ? FS_T_UDF : FS_T_ISO9660;
	u64 n = strlen(fs.label);
	memcpy(m->data, fs.label, n + 1);
	m->len = (u32)(n + 1);
	return 0;
}

static long op_ro(struct msg *m)
{
	(void)m;
	return E_ROFS;
}

static long op_sync(struct msg *m)
{
	m->a = 0; /* (aucun fichier ouvert à écrire : eject ne demande rien) */
	return 0;
}

static const struct {
	long op;
	long (*fn)(struct msg *);
} ops[] = {
	{FS_OPEN, op_ouvrir},      {FS_STAT, op_stat},          {FS_MKDIR, op_ro},       {FS_UNLINK, op_ro},
	{FS_READ, op_lire},        {FS_WRITE, op_ro},           {FS_READDIR, op_lire_rep}, {FS_BUFFER, op_tampon},
	{FS_READ_BUF, op_lire_t},  {FS_WRITE_BUF, op_ro},       {FS_UTIME, op_ro},       {FS_RENAME, op_ro},
	{FS_INFO, op_info},        {FS_SEEK, op_position},      {FS_READ_DIRECT, op_lire_d}, {FS_SYNC, op_sync},
	{0, 0},
};

int main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	const char *p = krt_line; /* « <volume> <périphérique> [ro] » */
	if (!p)
		SVC_QUIT();
	char *o = str_cat(nom_svc, "fs.");
	while (*p && *p != ' ' && o < nom_svc + sizeof nom_svc - 1)
		*o++ = *p++;
	*o = 0;
	if (*p++ != ' ')
		SVC_QUIT();
	o = nom_blk;
	while (*p && *p != ' ' && o < nom_blk + sizeof nom_blk - 1)
		*o++ = *p++;
	*o = 0;
	canal_blk = korin_sys2(SYS_SVC_OPEN, nom_blk, 3000);
	if (canal_blk < 0)
		SVC_QUIT();
	if (blk_request(BLK_INFO, 0, 0, 0) < 0)
		SVC_QUIT();
	ss = msg_blk.c; /* octets par secteur : 512, 2048 ou 4096 (un ancien service bloc ne le dit pas : 512) */
	if (ss != 2048 && ss != 4096)
		ss = 512;
	secteurs = (u64)msg_blk.b * (ss >> 9);
	long blk_pid = msg_blk.d;
	long num = korin_sys1(SYS_BUF_CREATE, PARTAGE);
	if (num < 0)
		SVC_QUIT();
	cache = (u8 *)(BUF_VA_BASE + (u64)num * BUF_SLOT);
	korin_sys2(SYS_BUF_GRANT, num, blk_pid);
	msg_blk.op = BLK_ATTACH;
	msg_blk.a = num;
	msg_blk.b = PARTAGE;
	if (korin_sys2(SYS_SVC_CALL, canal_blk, &msg_blk) < 0)
		SVC_QUIT();
	long r = isor_mount(&fs, rd, 0, secteurs, 0);
	if (r) {
		ak_puts(nom_svc);
		ak_puts(r == -22 ? " : ni ISO 9660 ni UDF lisible\n" : " : lecture impossible\n");
		SVC_QUIT();
	}
	fs_canal = korin_sys2(SYS_SVC_REGISTER, nom_svc, SVF_ENDS | SVF_BIRTHS);
	if (fs_canal < 0)
		SVC_QUIT();
	for (;;) {
		long req = korin_sys3(SYS_SVC_NEXT, fs_canal, &msg, 60000);
		if (req < 0)
			SVC_QUIT();
		if (!req)
			continue;
		req_cour = req;
		u64 op = msg.op;
		if (op == SVC_OP_END) {
			fo_own_end(msg.a, ouvert_liberer);
			tampons_fin(msg.a);
			continue;
		}
		if (op == SVC_OP_FORK) {
			fo_own_fork(msg.a, msg.b);
			continue;
		}
		if (op == SVC_OP_BIRTH)
			continue;
		long res;
		if (op == FS_CLOSE) {
			res = op_fermer(&msg);
			if (!msg.pid) /* avis du noyau : sans réponse */
				continue;
		} else {
			res = E_INVAL;
			for (int i = 0; ops[i].op; i++)
				if ((u64)ops[i].op == op) {
					res = fs_path_ok(req, &msg) ? ops[i].fn(&msg) : FS_E_ACCES;
					break;
				}
		}
		msg.op = res;
		korin_sys2(SYS_SVC_REPLY, req, &msg);
	}
}
