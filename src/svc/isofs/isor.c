/* isor.c : voir isor.h. Références : ECMA-119 (ISO 9660), la note Joliet de Microsoft, IEEE P1282 (Rock Ridge,
 * RRIP 1.12) et P1281 (SUSP 1.12), ECMA-167 et OSTA UDF 2.60. memcpy, memset et memcmp : ceux du programme (korinrt
 * dans Korin, la libc sur l'hôte). */
#include <stddef.h>
#include "isor.h"

void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);

#define E_IO -5
#define E_NOENT -2
#define E_NOTDIR -20
#define E_INVAL -22
#define ISOR_IFLNK 0120000
#define ISOR_IFMT 0170000

static uint32_t le16(const uint8_t *p) { return (uint32_t)(p[0] | p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t le64(const uint8_t *p) { return le32(p) | (uint64_t)le32(p + 4) << 32; }

/* ---- lecture du périphérique : n'importe quels octets */

static long read_bytes(struct isor *fs, uint64_t pos, void *dst, uint64_t len)
{
	uint8_t *d = dst;
	uint8_t sec[512];
	while (len) {
		uint64_t s = pos >> 9, off = pos & 511;
		if (s >= fs->sectors)
			return E_IO;
		if (!off && len >= 512) { /* secteurs entiers : tout droit dans la destination */
			uint64_t n = len >> 9;
			if (n > 128)
				n = 128;
			if (s + n > fs->sectors)
				n = fs->sectors - s;
			if (fs->rd(fs->ctx, s, (uint32_t)n, d) < 0)
				return E_IO;
			n <<= 9;
			d += n;
			pos += n;
			len -= n;
			continue;
		}
		if (fs->rd(fs->ctx, s, 1, sec) < 0)
			return E_IO;
		uint64_t k = 512 - off;
		if (k > len)
			k = len;
		memcpy(d, sec + off, k);
		d += k;
		pos += k;
		len -= k;
	}
	return 0;
}

long isor_read(struct isor *fs, const struct isor_node *n, uint64_t off, void *dst, uint64_t len)
{
	if (off >= n->size)
		return 0;
	if (len > n->size - off)
		len = n->size - off;
	uint64_t done = 0, base = 0;
	uint8_t *d = dst;
	for (uint32_t i = 0; i < n->nx && done < len; i++) {
		const struct isor_ext *x = &n->x[i];
		uint64_t end = base + x->len;
		if (off + done < end) {
			uint64_t in = off + done - base, k = x->len - in;
			if (k > len - done)
				k = len - done;
			if (x->zero)
				memset(d + done, 0, k);
			else if (read_bytes(fs, x->pos + in, d + done, k))
				return E_IO;
			done += k;
		}
		base = end;
	}
	if (done < len) /* (des extents plus courts que la taille : des zéros) */
		memset(d + done, 0, len - done);
	return (long)len;
}

/* ---- noms et dates */

static uint32_t put_utf8(char *o, uint32_t cp)
{
	if (cp < 0x80) {
		o[0] = (char)cp;
		return 1;
	}
	if (cp < 0x800) {
		o[0] = (char)(0xC0 | cp >> 6);
		o[1] = (char)(0x80 | (cp & 0x3F));
		return 2;
	}
	if (cp < 0x10000) {
		o[0] = (char)(0xE0 | cp >> 12);
		o[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
		o[2] = (char)(0x80 | (cp & 0x3F));
		return 3;
	}
	o[0] = (char)(0xF0 | cp >> 18);
	o[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
	o[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
	o[3] = (char)(0x80 | (cp & 0x3F));
	return 4;
}

/* UTF-16 grand-boutiste (Joliet, UDF 16 bits), n unités -> UTF-8 (ISOR_NAME octets avec le 0) */
static void utf16be(char *o, const uint8_t *s, uint32_t n)
{
	uint32_t k = 0;
	for (uint32_t i = 0; i < n; i++) {
		uint32_t u = (uint32_t)(s[2 * i] << 8 | s[2 * i + 1]);
		if (!u)
			break;
		if ((u & 0xFC00) == 0xD800 && i + 1 < n) {
			uint32_t lo = (uint32_t)(s[2 * i + 2] << 8 | s[2 * i + 3]);
			if ((lo & 0xFC00) == 0xDC00) {
				u = 0x10000 + ((u & 0x3FF) << 10) + (lo & 0x3FF);
				i++;
			}
		}
		if (k + 4 >= ISOR_NAME)
			break;
		k += put_utf8(o + k, u);
	}
	o[k] = 0;
}

/* OSTA CS0 (UDF : un octet de compression, 8 ou 16, puis les caractères) -> UTF-8 */
static void cs0(char *o, const uint8_t *s, uint32_t n)
{
	o[0] = 0;
	if (!n)
		return;
	uint32_t c = s[0];
	if (c == 16 || c == 255) {
		utf16be(o, s + 1, (n - 1) / 2);
		return;
	}
	if (c != 8 && c != 254)
		return;
	uint32_t k = 0;
	for (uint32_t i = 1; i < n && k + 3 < ISOR_NAME; i++)
		k += put_utf8(o + k, s[i]);
	o[k] = 0;
}

static int64_t days_civil(int64_t y, uint32_t m, uint32_t d)
{
	y -= m <= 2;
	int64_t era = (y >= 0 ? y : y - 399) / 400;
	uint32_t yoe = (uint32_t)(y - era * 400);
	uint32_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + doe - 719468;
}

static int64_t civil(int64_t y, uint32_t mo, uint32_t d, uint32_t h, uint32_t mi, uint32_t s)
{
	if (mo < 1 || mo > 12 || d < 1 || d > 31)
		return 0;
	return days_civil(y, mo, d) * 86400 + h * 3600 + mi * 60 + s;
}

/* date d'un enregistrement de dossier ISO (7 octets) -> secondes UTC */
static int64_t iso_date7(const uint8_t *b)
{
	int64_t t = civil(1900 + b[0], b[1], b[2], b[3], b[4], b[5]);
	return t ? t - (int64_t)(int8_t)b[6] * 15 * 60 : 0;
}

/* date longue ISO (17 octets, « AAAAMMJJhhmmsscc » + fuseau) -> secondes UTC */
static int64_t iso_date17(const uint8_t *b)
{
	uint32_t v[7];
	for (int i = 0, k = 0; i < 7; i++) {
		int w = i == 0 ? 4 : 2;
		v[i] = 0;
		for (int j = 0; j < w; j++, k++)
			v[i] = v[i] * 10 + (uint32_t)(b[k] >= '0' && b[k] <= '9' ? b[k] - '0' : 0);
	}
	int64_t t = civil(v[0], v[1], v[2], v[3], v[4], v[5]);
	return t ? t - (int64_t)(int8_t)b[16] * 15 * 60 : 0;
}

/* horodatage UDF (12 octets) -> secondes UTC */
static int64_t udf_time(const uint8_t *b)
{
	uint32_t tt = le16(b);
	int64_t t = civil(le16(b + 2), b[4], b[5], b[6], b[7], b[8]);
	if (!t)
		return 0;
	int32_t tz = (int32_t)(tt & 0xFFF);
	if (tz & 0x800)
		tz -= 0x1000;
	if ((tt >> 12) == 1 && tz != -2047)
		t -= (int64_t)tz * 60;
	return t;
}

/* un nom venu du disque : « / » et les caractères de contrôle remplacés par « _ » (un disque piégé faisait sortir un
 * chemin d'un dossier, ou piégeait le terminal) ; « . », « .. » et le nom vide : sautés (0) */
static int clean_name(char *n)
{
	for (char *c = n; *c; c++)
		if ((uint8_t)*c < 0x20 || *c == '/' || *c == 0x7F)
			*c = '_';
	return n[0] && !(n[0] == '.' && (!n[1] || (n[1] == '.' && !n[2])));
}

/* ---- ISO 9660 */

struct rr {
	char name[ISOR_NAME];
	uint32_t nlen, has_name, name_done;
	uint32_t mode, has_mode;
	int64_t mtime;
	uint32_t re, sl, cl_set;
	uint64_t cl;
	uint32_t sp, skip, er;
};

/* la zone système d'un enregistrement (SUSP) : NM, PX, TF, SL, RE, CL, CE (suite ailleurs), SP, ER */
static void rr_parse(struct isor *fs, const uint8_t *a, uint32_t len, struct rr *r, int depth)
{
	uint32_t i = 0;
	uint64_t ce_pos = 0, ce_len = 0;
	while (i + 4 <= len) {
		const uint8_t *e = a + i;
		uint32_t l = e[2];
		if (l < 4 || i + l > len)
			break;
		uint32_t sig = (uint32_t)(e[0] << 8 | e[1]);
		if (sig == ('S' << 8 | 'P') && l >= 7 && e[4] == 0xBE && e[5] == 0xEF) {
			r->sp = 1;
			r->skip = e[6];
		} else if (sig == ('E' << 8 | 'R')) {
			r->er = 1;
		} else if (sig == ('N' << 8 | 'M') && l >= 5) {
			uint32_t fl = e[4];
			if (!r->name_done && !(fl & 6)) { /* (CURRENT, PARENT : « . », « .. ») */
				for (uint32_t k = 5; k < l && r->nlen + 1 < ISOR_NAME; k++)
					r->name[r->nlen++] = (char)e[k];
				r->name[r->nlen] = 0;
				r->has_name = 1;
				if (!(fl & 1)) /* (pas de CONTINUE : le nom est complet) */
					r->name_done = 1;
			}
		} else if (sig == ('P' << 8 | 'X') && l >= 12) {
			r->mode = le32(e + 4);
			r->has_mode = 1;
		} else if (sig == ('T' << 8 | 'F') && l >= 5) {
			uint32_t fl = e[4], w = fl & 0x80 ? 17 : 7, k = 5;
			if (fl & 1)
				k += w; /* (création) */
			if ((fl & 2) && k + w <= l)
				r->mtime = w == 17 ? iso_date17(e + k) : iso_date7(e + k);
		} else if (sig == ('S' << 8 | 'L')) {
			r->sl = 1;
		} else if (sig == ('R' << 8 | 'E')) {
			r->re = 1;
		} else if (sig == ('C' << 8 | 'L') && l >= 12) {
			r->cl = le32(e + 4);
			r->cl_set = 1;
		} else if (sig == ('C' << 8 | 'E') && l >= 28) {
			ce_pos = (uint64_t)le32(e + 4) * fs->lbs + le32(e + 12);
			ce_len = le32(e + 20);
		} else if (sig == ('S' << 8 | 'T')) {
			break;
		}
		i += l;
	}
	if (ce_len && depth < 8 && ce_len <= 2048) { /* la suite (CE) : une zone d'un autre bloc */
		uint8_t buf[2048];
		if (!read_bytes(fs, ce_pos, buf, ce_len))
			rr_parse(fs, buf, (uint32_t)ce_len, r, depth + 1);
	}
}

/* le nœud d'un enregistrement de dossier rec (à la position key) : son extent, sa date, son genre */
static void iso_node(struct isor *fs, const uint8_t *rec, uint64_t key, struct isor_node *n)
{
	memset(n, 0, sizeof *n - sizeof n->x);
	n->key = key;
	n->dir = (rec[25] & 2) != 0;
	n->mtime = iso_date7(rec + 18);
	uint64_t len = le32(rec + 10);
	n->size = len;
	n->nx = 1;
	n->x[0].pos = ((uint64_t)le32(rec + 2) + rec[1]) * fs->lbs; /* (après l'enregistrement étendu : rec[1] blocs) */
	n->x[0].len = len;
	n->x[0].zero = 0;
}

/* le bloc de dossier qui contient l'octet off du dossier dir (dans fs->dbuf) -> 0 */
static long iso_dir_block(struct isor *fs, const struct isor_node *dir, uint64_t off)
{
	uint64_t b = off & ~(uint64_t)2047;
	if (fs->dvalid && fs->dkey == dir->key && fs->doff == b)
		return 0;
	fs->dvalid = 0;
	uint64_t n = dir->size - b < 2048 ? dir->size - b : 2048;
	if (isor_read(fs, dir, b, fs->dbuf, n) != (long)n)
		return E_IO;
	if (n < 2048)
		memset(fs->dbuf + n, 0, 2048 - n);
	fs->dkey = dir->key;
	fs->doff = b;
	fs->dvalid = 1;
	return 0;
}

/* le nom d'un enregistrement, sans Rock Ridge : ISO 9660 (« NOM.EXT;1 » -> « nom.ext ») ou Joliet (UCS-2) */
static void iso_name(struct isor *fs, const uint8_t *rec, char *o)
{
	uint32_t l = rec[32];
	const uint8_t *s = rec + 33;
	if (fs->kind == ISOR_JOLIET) {
		utf16be(o, s, l / 2);
	} else {
		uint32_t k = 0;
		for (uint32_t i = 0; i < l && k + 1 < ISOR_NAME; i++) {
			uint8_t c = s[i];
			if (c == ';')
				break;
			o[k++] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c); /* (en minuscules, comme Linux) */
		}
		o[k] = 0;
		if (k && o[k - 1] == '.') /* (« NOM. » : sans extension) */
			o[k - 1] = 0;
		return;
	}
	uint32_t k = 0; /* Joliet : sans « ;1 » */
	while (o[k])
		k++;
	if (k >= 2 && o[k - 2] == ';' && o[k - 1] == '1')
		o[k - 2] = 0;
}

static struct isor_node cl_tmp;

static long iso_readdir(struct isor *fs, const struct isor_node *dir, uint64_t *pos, char *name,
			struct isor_node *child)
{
	static struct rr r;
	for (;;) {
		if (*pos >= dir->size)
			return 0;
		if (iso_dir_block(fs, dir, *pos))
			return E_IO;
		uint32_t off = (uint32_t)(*pos & 2047);
		const uint8_t *rec = fs->dbuf + off;
		uint32_t len = rec[0];
		if (!len || off + len > 2048 || len < 34) { /* (fin du bloc : le suivant) */
			*pos = (*pos | 2047) + 1;
			continue;
		}
		uint64_t key = dir->x[0].pos + *pos; /* (la position de l'enregistrement, unique) */
		*pos += len;
		uint32_t nl = rec[32];
		if (33 + nl > len)
			continue;
		if (nl == 1 && (rec[33] == 0 || rec[33] == 1))
			continue; /* « . », « .. » */
		iso_node(fs, rec, key, child);
		memset(&r, 0, sizeof r);
		if (fs->kind == ISOR_RR) {
			uint32_t su = 33 + nl + !(nl & 1);
			if (su + fs->susp_skip < len)
				rr_parse(fs, rec + su + fs->susp_skip, len - su - fs->susp_skip, &r, 0);
		}
		if (r.has_name)
			memcpy(name, r.name, r.nlen + 1);
		else
			iso_name(fs, rec, name);
		/* un fichier en plusieurs extents : les enregistrements suivants, jusqu'à celui sans le drapeau 0x80 */
		uint32_t flags = rec[25];
		while (flags & 0x80) {
			if (*pos >= dir->size)
				break;
			if (iso_dir_block(fs, dir, *pos))
				return E_IO;
			off = (uint32_t)(*pos & 2047);
			const uint8_t *nx = fs->dbuf + off;
			if (!nx[0] || off + nx[0] > 2048) {
				*pos = (*pos | 2047) + 1;
				continue;
			}
			*pos += nx[0];
			if (child->nx >= ISOR_EXT_MAX)
				return E_IO;
			struct isor_ext *x = &child->x[child->nx++];
			x->len = le32(nx + 10);
			x->pos = ((uint64_t)le32(nx + 2) + nx[1]) * fs->lbs;
			x->zero = 0;
			child->size += x->len;
			flags = nx[25];
		}
		if (fs->kind == ISOR_RR) {
			if (r.re || r.sl) /* déplacé (sa vraie place est sous CL) ; lien symbolique : Korin n'en a pas */
				continue;
			if (r.has_mode)
				child->mode = r.mode;
			if (r.mtime)
				child->mtime = r.mtime;
			if (r.cl_set) { /* un dossier déplacé (au-delà de 8 niveaux) : son « . » à l'adresse CL */
				uint8_t b[2048];
				if (read_bytes(fs, r.cl * fs->lbs, b, 2048) || b[0] < 34)
					continue;
				iso_node(fs, b, r.cl * fs->lbs, &cl_tmp);
				child->key = cl_tmp.key;
				child->x[0] = cl_tmp.x[0];
				child->nx = 1;
				child->size = cl_tmp.size;
				child->dir = 1;
			}
			if (dir->key == fs->root.key && (!memcmp(name, "rr_moved", 9) || !memcmp(name, ".rr_moved", 10)))
				continue; /* (les dossiers déplacés : vus à leur place) */
		}
		if (!clean_name(name))
			continue;
		return 1;
	}
}

static long iso_mount(struct isor *fs, const uint8_t *pvd, const uint8_t *svd, int kind)
{
	const uint8_t *vd = kind == ISOR_JOLIET ? svd : pvd;
	if (le16(vd + 128) != 2048)
		return E_INVAL;
	fs->lbs = 2048;
	fs->kind = kind;
	fs->bytes = (uint64_t)le32(pvd + 80) * 2048;
	const uint8_t *root = vd + 156;
	iso_node(fs, root, 0, &fs->root);
	fs->root.key = fs->root.x[0].pos;
	fs->root.dir = 1;
	if (kind == ISOR_JOLIET) {
		utf16be(fs->label, vd + 40, 16);
		fs->label[sizeof fs->label - 1] = 0;
	} else {
		uint32_t k = 0, last = 0;
		for (uint32_t i = 0; i < 32 && k + 1 < sizeof fs->label; i++) {
			fs->label[k++] = (char)pvd[40 + i];
			if (pvd[40 + i] != ' ')
				last = k;
		}
		fs->label[last] = 0;
	}
	for (char *c = fs->label; *c; c++)
		if ((uint8_t)*c < 0x20)
			*c = '_';
	return 0;
}

/* Rock Ridge : le « . » de la racine porte SP (et ER) */
static void rr_detect(struct isor *fs)
{
	uint8_t b[2048];
	if (read_bytes(fs, fs->root.x[0].pos, b, 2048) || b[0] < 34)
		return;
	uint32_t nl = b[32], su = 33 + nl + !(nl & 1);
	if (su >= b[0])
		return;
	static struct rr r;
	memset(&r, 0, sizeof r);
	int saved = fs->kind;
	rr_parse(fs, b + su, b[0] - su, &r, 0);
	fs->kind = saved;
	if (r.sp) {
		fs->has_rr = 1;
		fs->susp_skip = r.skip;
	}
}

/* ---- UDF */

static uint64_t udf_pos(struct isor *fs, uint32_t part, uint64_t lb)
{
	if (part >= fs->nmaps)
		return (uint64_t)-1;
	if (fs->map_kind[part] == 1)
		return (fs->map_start[part] + lb) * fs->lbs;
	uint64_t off = lb * fs->lbs, base = 0; /* la partition des métadonnées : par les extents de son fichier */
	for (uint32_t i = 0; i < fs->meta.nx; i++) {
		const struct isor_ext *x = &fs->meta.x[i];
		if (off < base + x->len)
			return x->zero ? (uint64_t)-1 : x->pos + (off - base);
		base += x->len;
	}
	return (uint64_t)-1;
}

static long udf_block(struct isor *fs, uint32_t part, uint64_t lb, uint8_t *b)
{
	uint64_t p = udf_pos(fs, part, lb);
	if (p == (uint64_t)-1)
		return E_IO;
	return read_bytes(fs, p, b, fs->lbs);
}

/* un extent (partition, bloc, octets) au nœud ; à travers la partition des métadonnées, coupé à ses extents */
static long udf_add(struct isor *fs, struct isor_node *n, uint32_t part, uint64_t lb, uint64_t len, int zero)
{
	while (len) {
		uint64_t k = len, pos = 0;
		if (!zero) {
			pos = udf_pos(fs, part, lb);
			if (pos == (uint64_t)-1)
				return E_IO;
			if (part < fs->nmaps && fs->map_kind[part] == 2) { /* jusqu'à la fin de l'extent des métadonnées */
				uint64_t off = lb * fs->lbs, base = 0;
				for (uint32_t i = 0; i < fs->meta.nx; i++) {
					if (off < base + fs->meta.x[i].len) {
						uint64_t room = base + fs->meta.x[i].len - off;
						if (k > room)
							k = room;
						break;
					}
					base += fs->meta.x[i].len;
				}
			}
		}
		struct isor_ext *pv = n->nx ? &n->x[n->nx - 1] : 0;
		if (pv && pv->zero == (uint32_t)zero && (zero || pv->pos + pv->len == pos)) {
			pv->len += k; /* (à la suite du précédent) */
		} else {
			if (n->nx >= ISOR_EXT_MAX)
				return E_IO;
			struct isor_ext *x = &n->x[n->nx++];
			x->pos = pos;
			x->len = k;
			x->zero = (uint32_t)zero;
		}
		len -= k;
		lb += (k + fs->lbs - 1) / fs->lbs;
	}
	return 0;
}

/* les descripteurs d'allocation (type 0 court, 1 long, 2 étendu) -> 0 */
static long udf_ads(struct isor *fs, struct isor_node *n, const uint8_t *a, uint32_t len, uint32_t type,
		    uint32_t part, int depth)
{
	uint32_t sz = type == 0 ? 8 : type == 1 ? 16 : 20;
	for (uint32_t i = 0; i + sz <= len; i += sz) {
		const uint8_t *e = a + i;
		uint32_t l = le32(e), kind = l >> 30;
		uint64_t elen = l & 0x3FFFFFFF;
		uint64_t lb;
		uint32_t pr = part;
		if (type == 0) {
			lb = le32(e + 4);
		} else if (type == 1) {
			lb = le32(e + 4);
			pr = le16(e + 8);
		} else {
			lb = le32(e + 12);
			pr = le16(e + 16);
		}
		if (!elen)
			break;
		if (kind == 3) { /* la suite : un bloc de descripteurs (Allocation Extent Descriptor, 258) */
			uint8_t b[4096];
			if (depth > 64 || udf_block(fs, pr, lb, b) || le16(b) != 258)
				return E_IO;
			uint32_t l2 = le32(b + 20);
			if (24 + l2 > fs->lbs)
				return E_IO;
			return udf_ads(fs, n, b + 24, l2, type, part, depth + 1);
		}
		long r = udf_add(fs, n, pr, lb, elen, kind != 0);
		if (r)
			return r;
	}
	return 0;
}

/* le nœud de l'ICB (partition, bloc) : File Entry (261) ou Extended File Entry (266) -> 0 */
static long udf_node(struct isor *fs, uint32_t part, uint64_t lb, struct isor_node *n)
{
	uint8_t b[4096];
	if (udf_block(fs, part, lb, b))
		return E_IO;
	uint32_t tag = le16(b), hdr, ead, lad;
	memset(n, 0, sizeof *n - sizeof n->x);
	if (tag == 261) {
		hdr = 176;
		ead = le32(b + 168);
		lad = le32(b + 172);
		n->mtime = udf_time(b + 84);
	} else if (tag == 266) {
		hdr = 216;
		ead = le32(b + 208);
		lad = le32(b + 212);
		n->mtime = udf_time(b + 92);
	} else {
		return E_IO;
	}
	if (hdr + ead + lad > fs->lbs)
		return E_IO;
	n->key = (uint64_t)part << 40 | lb;
	n->part = part;
	n->size = le64(b + 56);
	uint32_t ftype = b[16 + 11];
	n->dir = ftype == 4;
	uint32_t p = le32(b + 44); /* droits UDF : autres (bits 0-4), groupe (5-9), propriétaire (10-14) */
	uint32_t m = 0;
	for (int c = 0; c < 3; c++) {
		uint32_t q = p >> (c * 5);
		m |= ((q & 1 ? 1 : 0) | (q & 2 ? 2 : 0) | (q & 4 ? 4 : 0)) << (c * 3);
	}
	n->mode = m | (ftype == 12 ? ISOR_IFLNK : ftype == 4 ? 0040000 : 0100000);
	uint32_t adt = le16(b + 16 + 18) & 7;
	if (adt == 3) { /* les données dans l'entrée même */
		uint64_t pos = udf_pos(fs, part, lb);
		n->nx = 1;
		n->x[0].pos = pos + hdr + ead;
		n->x[0].len = lad;
		n->x[0].zero = 0;
		return 0;
	}
	if (adt > 2)
		return E_IO;
	return udf_ads(fs, n, b + hdr + ead, lad, adt, part, 0);
}

static long udf_readdir(struct isor *fs, const struct isor_node *dir, uint64_t *pos, char *name,
			struct isor_node *child)
{
	uint8_t h[38], nb[256];
	for (;;) {
		if (*pos + 38 > dir->size)
			return 0;
		if (isor_read(fs, dir, *pos, h, 38) != 38)
			return E_IO;
		if (le16(h) != 257) /* (pas un File Identifier Descriptor : la fin) */
			return 0;
		uint32_t lfi = h[19], liu = le16(h + 36), chars = h[18];
		uint64_t at = *pos;
		*pos += (38 + liu + lfi + 3) & ~(uint64_t)3;
		if (chars & 0x0C) /* effacée (4), parent (8) */
			continue;
		if (lfi && isor_read(fs, dir, at + 38 + liu, nb, lfi) != (long)lfi)
			return E_IO;
		cs0(name, nb, lfi);
		if (udf_node(fs, le16(h + 28), le32(h + 24), child))
			continue; /* (une entrée illisible : sautée) */
		if ((child->mode & ISOR_IFMT) == ISOR_IFLNK)
			continue; /* (un lien symbolique : Korin n'en a pas) */
		if (!clean_name(name))
			continue;
		return 1;
	}
}

/* les descripteurs du volume (la VDS principale) depuis l'ancre (AVDP, bloc 256) -> 0 */
static long udf_mount(struct isor *fs)
{
	static const uint32_t sizes[] = {2048, 512, 4096, 1024};
	uint8_t b[4096];
	uint32_t lbs = 0;
	for (int i = 0; i < 4 && !lbs; i++) {
		uint64_t at = 256ull * sizes[i];
		if ((at >> 9) + sizes[i] / 512 > fs->sectors || read_bytes(fs, at, b, sizes[i]))
			continue;
		if (le16(b) == 2 && le32(b + 12) == 256)
			lbs = sizes[i];
	}
	if (!lbs)
		return E_INVAL;
	fs->lbs = lbs;
	uint64_t vds = le32(b + 20), vlen = le32(b + 16) / lbs;
	struct { uint32_t num; uint64_t start, len; } pd[ISOR_MAPS];
	uint32_t npd = 0, have_lvd = 0;
	uint8_t lvd[4096];
	for (uint64_t i = 0; i < vlen && i < 64; i++) {
		if (read_bytes(fs, (vds + i) * lbs, b, lbs))
			return E_IO;
		uint32_t tag = le16(b);
		if (tag == 8)
			break;
		if (tag == 5 && npd < ISOR_MAPS) {
			pd[npd].num = le16(b + 22);
			pd[npd].start = le32(b + 188);
			pd[npd].len = le32(b + 192);
			npd++;
		} else if (tag == 6 && !have_lvd) {
			memcpy(lvd, b, lbs);
			have_lvd = 1;
		}
	}
	if (!have_lvd || !npd || le32(lvd + 212) != lbs)
		return E_INVAL;
	fs->udf_rev = le16(lvd + 216 + 24);
	uint32_t nmaps = le32(lvd + 268), off = 440;
	uint32_t meta_loc = 0, meta_mirror = 0, meta_part = 0, meta_map = 0, has_meta = 0;
	fs->nmaps = 0;
	for (uint32_t i = 0; i < nmaps && i < ISOR_MAPS && off + 2 <= lbs; i++) {
		const uint8_t *m = lvd + off;
		uint32_t t = m[0], l = m[1];
		if (l < 6 || off + l > lbs)
			return E_INVAL;
		uint32_t num;
		if (t == 1) {
			num = le16(m + 4);
			fs->map_kind[i] = 1;
		} else if (t == 2 && l >= 64) {
			num = le16(m + 38);
			if (!memcmp(m + 5, "*UDF Metadata Partition", 23)) {
				fs->map_kind[i] = 2;
				has_meta = 1;
				meta_map = i;
				meta_part = num;
				meta_loc = le32(m + 40);
				meta_mirror = le32(m + 44);
			} else if (!memcmp(m + 5, "*UDF Sparable Partition", 23)) {
				fs->map_kind[i] = 1; /* (les blocs remplacés d'un disque réinscriptible : lus tels quels) */
			} else {
				return E_INVAL; /* (partition virtuelle d'un CD-R : non lue) */
			}
		} else {
			return E_INVAL;
		}
		uint32_t k = 0;
		while (k < npd && pd[k].num != num)
			k++;
		if (k == npd)
			return E_INVAL;
		fs->map_start[i] = pd[k].start;
		if (!fs->bytes || fs->map_kind[i] == 1)
			fs->bytes = pd[k].len * lbs;
		fs->nmaps = i + 1;
		off += l;
	}
	if (has_meta) { /* le fichier des métadonnées, dans la partition physique de même numéro */
		uint32_t phys = fs->nmaps;
		for (uint32_t i = 0; i < fs->nmaps; i++)
			if (fs->map_kind[i] == 1 && i != meta_map) {
				uint32_t k = 0;
				while (k < npd && pd[k].start != fs->map_start[i])
					k++;
				if (k < npd && pd[k].num == meta_part)
					phys = i;
			}
		if (phys == fs->nmaps)
			return E_INVAL;
		if (udf_node(fs, phys, meta_loc, &fs->meta) && udf_node(fs, phys, meta_mirror, &fs->meta))
			return E_IO;
		(void)meta_map;
	}
	/* la FSD (File Set Descriptor, 256), puis la racine */
	uint32_t fsd_lb = le32(lvd + 248 + 4), fsd_part = le16(lvd + 248 + 8);
	if (udf_block(fs, fsd_part, fsd_lb, b) || le16(b) != 256)
		return E_INVAL;
	if (udf_node(fs, le16(b + 400 + 8), le32(b + 400 + 4), &fs->root) || !fs->root.dir)
		return E_INVAL;
	uint32_t ln = lvd[84 + 127]; /* l'étiquette : le nom du volume logique (dstring) */
	if (ln > 127)
		ln = 127;
	char lab[ISOR_NAME];
	cs0(lab, lvd + 84, ln);
	uint32_t k = 0;
	for (; lab[k] && k + 1 < sizeof fs->label; k++)
		fs->label[k] = (char)((uint8_t)lab[k] < 0x20 ? '_' : lab[k]);
	fs->label[k] = 0;
	fs->kind = ISOR_UDF;
	return 0;
}

/* ---- l'interface */

long isor_mount(struct isor *fs, isor_read_fn rd, void *ctx, uint64_t sectors, int prefer)
{
	memset(fs, 0, sizeof *fs);
	fs->rd = rd;
	fs->ctx = ctx;
	fs->sectors = sectors;
	fs->lbs = 2048;
	static uint8_t pvd[2048], svd[2048], b[2048];
	/* la suite des descripteurs, depuis le bloc 16 de 2048 octets : ISO 9660 (CD001), puis celle d'UDF */
	for (uint64_t s = 16; s < 80; s++) {
		if ((s + 1) * 4 > sectors || read_bytes(fs, s * 2048, b, 2048))
			break;
		if (!memcmp(b + 1, "CD001", 5)) {
			if (b[0] == 1 && !fs->has_iso) {
				memcpy(pvd, b, 2048);
				fs->has_iso = 1;
			} else if (b[0] == 2 && !fs->has_joliet && b[88] == '%' && b[89] == '/' &&
				   (b[90] == '@' || b[90] == 'C' || b[90] == 'E')) {
				memcpy(svd, b, 2048);
				fs->has_joliet = 1;
			}
			continue;
		}
		if (!memcmp(b + 1, "NSR02", 5) || !memcmp(b + 1, "NSR03", 5)) {
			fs->has_udf = 1;
			continue;
		}
		if (!memcmp(b + 1, "BEA01", 5) || !memcmp(b + 1, "TEA01", 5) || !memcmp(b + 1, "BOOT2", 5) ||
		    !memcmp(b + 1, "CDW02", 5))
			continue;
		break;
	}
	if (fs->has_udf && (!prefer || prefer == ISOR_UDF)) {
		long r = udf_mount(fs);
		if (!r || prefer == ISOR_UDF)
			return r;
		fs->nmaps = 0; /* (UDF illisible : la partie ISO 9660, s'il y en a une) */
	}
	if (!fs->has_iso)
		return E_INVAL;
	long r = iso_mount(fs, pvd, svd, ISOR_ISO);
	if (r)
		return r;
	rr_detect(fs);
	int kind = prefer ? prefer : fs->has_rr ? ISOR_RR : fs->has_joliet ? ISOR_JOLIET : ISOR_ISO;
	if (kind == ISOR_JOLIET) {
		if (!fs->has_joliet)
			return E_INVAL;
		r = iso_mount(fs, pvd, svd, ISOR_JOLIET);
	} else if (kind == ISOR_RR) {
		if (!fs->has_rr)
			return E_INVAL;
		fs->kind = ISOR_RR;
	} else if (kind != ISOR_ISO) {
		return E_INVAL;
	}
	return r;
}

long isor_readdir(struct isor *fs, const struct isor_node *dir, uint64_t *pos, char *name, struct isor_node *child)
{
	if (!dir->dir)
		return E_NOTDIR;
	return fs->kind == ISOR_UDF ? udf_readdir(fs, dir, pos, name, child) : iso_readdir(fs, dir, pos, name, child);
}

static int same_ci(const char *a, const char *b, uint32_t n)
{
	for (uint32_t i = 0; i < n; i++) {
		uint8_t x = (uint8_t)a[i], y = (uint8_t)b[i];
		if (x >= 'A' && x <= 'Z')
			x += 32;
		if (y >= 'A' && y <= 'Z')
			y += 32;
		if (x != y)
			return 0;
	}
	return !b[n];
}

static struct isor_node look_cur, look_child, look_ci;

long isor_lookup(struct isor *fs, const char *p, struct isor_node *out)
{
	static char name[ISOR_NAME];
	memcpy(&look_cur, &fs->root, sizeof look_cur);
	for (;;) {
		while (*p == '/')
			p++;
		if (!*p)
			break;
		uint32_t n = 0;
		while (p[n] && p[n] != '/')
			n++;
		if (!look_cur.dir)
			return E_NOTDIR;
		uint64_t pos = 0;
		int found = 0, ci = 0;
		for (;;) {
			long r = isor_readdir(fs, &look_cur, &pos, name, &look_child);
			if (r < 0)
				return r;
			if (!r)
				break;
			if (!memcmp(name, p, n) && !name[n]) { /* la casse exacte d'abord, sinon sans la casse ASCII */
				found = 1;
				break;
			}
			if (!ci && same_ci(p, name, n)) {
				ci = 1;
				memcpy(&look_ci, &look_child, sizeof look_ci);
			}
		}
		if (found)
			memcpy(&look_cur, &look_child, sizeof look_cur);
		else if (ci)
			memcpy(&look_cur, &look_ci, sizeof look_cur);
		else
			return E_NOENT;
		p += n;
	}
	memcpy(out, &look_cur, sizeof *out);
	return 0;
}
