/* ar_more.c - les méthodes de plus : Deflate64 (ZIP 9, 7z 0x40109) et BZip2 (ZIP 12,
 * 7z 0x40202), écrits ici d'après leurs descriptions (APPNOTE de PKWARE, format de
 * bzip2 1.0), décodés en flux vers un puits : rien n'est gardé en mémoire que la
 * fenêtre de 64 Ko de Deflate64 et un bloc de BZip2 (900 000 octets au plus).
 *
 * Simples plutôt que rapides (un bit à la fois) : ces méthodes sont rares ; le
 * Deflate ordinaire reste à ar_inflate.c. Rien n'est cru sans vérification : une
 * entrée abîmée rend AR_E_CORRUPT, jamais un accès hors des tampons. */
#include "ar.h"

#define MO_IN 65536
#define MO_HIST 65536 /* la fenêtre de Deflate64 */
#define MO_OUT 262144

/* ---- l'entrée, bit à bit ------------------------------------------------------------ */

struct bin {
	struct reader *a;
	u64 pos, left; /* ce qui reste dans la source */
	u8 *buf;
	u32 bi, bn;
	u64 bits;
	u32 nb;
	int eof; /* l'entrée a manqué */
};

static int bin_byte(struct bin *b)
{
	if (b->bi == b->bn) {
		u64 n = b->left < MO_IN ? b->left : MO_IN;
		if (!n || src_read(b->a, b->pos, b->buf, n)) {
			b->eof = 1;
			return -1;
		}
		b->pos += n;
		b->left -= n;
		b->bi = 0;
		b->bn = (u32)n;
	}
	return b->buf[b->bi++];
}

/* Deflate : les bits de poids faible d'abord (n <= 32) */
static u32 lsb(struct bin *b, u32 n)
{
	while (b->nb < n) {
		int c = bin_byte(b);
		if (c < 0)
			return 0;
		b->bits |= (u64)c << b->nb;
		b->nb += 8;
	}
	u32 v = (u32)(b->bits & (((u64)1 << n) - 1));
	b->bits >>= n;
	b->nb -= n;
	return v;
}

/* BZip2 : les bits de poids fort d'abord (n <= 32) */
static u32 msb(struct bin *b, u32 n)
{
	while (b->nb < n) {
		int c = bin_byte(b);
		if (c < 0)
			return 0;
		b->bits = b->bits << 8 | (u64)c;
		b->nb += 8;
	}
	b->nb -= n;
	return (u32)(b->bits >> b->nb & (((u64)1 << n) - 1));
}

/* ---- la sortie : un tampon, sa fenêtre gardée, le puits ---------------------------------- */

struct bout {
	struct sink *k;
	u8 *buf;
	u64 pos;  /* octets dans buf */
	u64 fl;   /* buf[fl, pos) pas encore passés au puits */
	u64 hist; /* ce que le glissement garde */
	u64 total, size;
	u32 crc;
	long err; /* AR_STOP, ou une erreur du puits */
};

static long bout_flush(struct bout *o)
{
	u64 c = o->pos - o->fl;
	if (c) {
		o->crc = crc32_upd(o->crc, o->buf + o->fl, c);
		long r = sink_write(o->k, o->buf + o->fl, c);
		o->fl = o->pos;
		if (r)
			return o->err = r;
	}
	if (o->pos > o->hist) { /* ne garder que la fenêtre */
		ar_memcpy(o->buf, o->buf + (o->pos - o->hist), o->hist);
		o->pos = o->fl = o->hist;
	}
	return 0;
}

/* un octet de plus -> 0, 1 : arrêt (o->err, ou plus que la taille annoncée) */
static inline int bout_put(struct bout *o, u8 c)
{
	if (o->total >= o->size) {
		o->err = AR_E_CORRUPT;
		return 1;
	}
	if (o->pos == o->hist + MO_OUT && bout_flush(o))
		return 1;
	o->buf[o->pos++] = c;
	o->total++;
	return 0;
}

/* ---- Deflate64 --------------------------------------------------------------------------------- */

struct huff {
	u16 count[16];
	u16 sym[320];
};

/* longueurs de n symboles -> 0, 1 : code impossible (trop de codes) */
static int huff_build(struct huff *h, const u8 *len, u32 n)
{
	u16 offs[16];
	for (int i = 0; i < 16; i++)
		h->count[i] = 0;
	for (u32 i = 0; i < n; i++)
		h->count[len[i]]++;
	long left = 1;
	for (int i = 1; i < 16; i++) {
		left = (left << 1) - h->count[i];
		if (left < 0)
			return 1;
	}
	offs[1] = 0;
	for (int i = 1; i < 15; i++)
		offs[i + 1] = (u16)(offs[i] + h->count[i]);
	for (u32 i = 0; i < n; i++)
		if (len[i])
			h->sym[offs[len[i]]++] = (u16)i;
	return 0;
}

/* -> symbole, -1 : code inconnu ou entrée finie */
static int huff_dec(struct bin *b, const struct huff *h)
{
	int code = 0, first = 0, index = 0;
	for (int l = 1; l < 16; l++) {
		code |= (int)lsb(b, 1);
		int c = h->count[l];
		if (code - c < first)
			return h->sym[index + (code - first)];
		index += c;
		first = (first + c) << 1;
		code <<= 1;
		if (b->eof)
			return -1;
	}
	return -1;
}

static const u16 d64_lbase[29] = {3,  4,  5,  6,  7,  8,  9,  10,  11,  13,  15,  17,  19,  23, 27,
				  31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 3};
static const u8 d64_lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 16};
static const u16 d64_dbase[32] = {1,    2,    3,    4,    5,    7,     9,     13,    17,    25,   33,
				  49,   65,   97,   129,  193,  257,   385,   513,   769,   1025, 1537,
				  2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577, 32769, 49153};
static const u8 d64_dext[32] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14};
static const u8 d64_clorder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

struct d64 {
	struct huff lit, dist;
	u8 lens[320];
};

/* les codes d'un bloc (type 1 : fixes, 2 : dans le flux) -> 0, erreur */
static long d64_codes(struct bin *b, struct d64 *s, u32 type)
{
	u32 nl = 288, nd = 32;
	if (type == 1) {
		u32 i = 0;
		for (; i < 144; i++)
			s->lens[i] = 8;
		for (; i < 256; i++)
			s->lens[i] = 9;
		for (; i < 280; i++)
			s->lens[i] = 7;
		for (; i < 288; i++)
			s->lens[i] = 8;
		for (i = 0; i < 32; i++)
			s->lens[288 + i] = 5;
	} else {
		nl = lsb(b, 5) + 257;
		nd = lsb(b, 5) + 1;
		u32 nc = lsb(b, 4) + 4;
		if (nl > 286 || b->eof)
			return AR_E_CORRUPT;
		u8 cl[19];
		for (int i = 0; i < 19; i++)
			cl[i] = 0;
		for (u32 i = 0; i < nc; i++)
			cl[d64_clorder[i]] = (u8)lsb(b, 3);
		struct huff h;
		if (huff_build(&h, cl, 19))
			return AR_E_CORRUPT;
		u32 i = 0;
		while (i < nl + nd) {
			int sym = huff_dec(b, &h);
			if (sym < 0)
				return AR_E_CORRUPT;
			if (sym < 16) {
				s->lens[i++] = (u8)sym;
				continue;
			}
			u8 v = 0;
			u32 rep;
			if (sym == 16) {
				if (!i)
					return AR_E_CORRUPT;
				v = s->lens[i - 1];
				rep = 3 + lsb(b, 2);
			} else if (sym == 17) {
				rep = 3 + lsb(b, 3);
			} else {
				rep = 11 + lsb(b, 7);
			}
			if (i + rep > nl + nd)
				return AR_E_CORRUPT;
			while (rep--)
				s->lens[i++] = v;
		}
		if (!s->lens[256])
			return AR_E_CORRUPT; /* (pas de fin de bloc) */
		/* les distances suivent les littéraux dans lens : à leur place (à rebours : les deux
		 * zones peuvent se recouvrir) */
		for (u32 j = nd; j--;)
			s->lens[288 + j] = s->lens[nl + j];
		for (u32 j = nl; j < 288; j++)
			s->lens[j] = 0;
		for (u32 j = nd; j < 32; j++)
			s->lens[288 + j] = 0;
	}
	if (huff_build(&s->lit, s->lens, 288) || huff_build(&s->dist, s->lens + 288, 32))
		return AR_E_CORRUPT;
	return 0;
}

static long d64_run(struct bin *b, struct bout *o)
{
	struct d64 *s = ar_alloc(sizeof(struct d64));
	if (!s)
		return AR_E_NOMEM;
	long r = 0;
	u32 last;
	do {
		last = lsb(b, 1);
		u32 type = lsb(b, 2);
		if (b->eof) {
			r = AR_E_CORRUPT;
			break;
		}
		if (type == 0) { /* stocké */
			b->bits >>= b->nb & 7;
			b->nb -= b->nb & 7;
			u32 len = lsb(b, 16), nlen = lsb(b, 16);
			if (b->eof || (len ^ 0xFFFF) != nlen) {
				r = AR_E_CORRUPT;
				break;
			}
			while (len--) {
				u32 c = lsb(b, 8);
				if (b->eof) {
					r = AR_E_CORRUPT;
					break;
				}
				if (bout_put(o, (u8)c)) {
					r = o->err;
					break;
				}
			}
			if (r)
				break;
			continue;
		}
		if (type == 3 || (r = d64_codes(b, s, type)))
			break;
		for (;;) {
			int sym = huff_dec(b, &s->lit);
			if (sym < 0) {
				r = AR_E_CORRUPT;
				break;
			}
			if (sym < 256) {
				if (bout_put(o, (u8)sym)) {
					r = o->err;
					break;
				}
				continue;
			}
			if (sym == 256)
				break;
			sym -= 257;
			if (sym >= 29) {
				r = AR_E_CORRUPT;
				break;
			}
			u32 len = d64_lbase[sym] + lsb(b, d64_lext[sym]);
			int ds = huff_dec(b, &s->dist);
			if (ds < 0 || ds >= 32) {
				r = AR_E_CORRUPT;
				break;
			}
			u32 dist = d64_dbase[ds] + lsb(b, d64_dext[ds]);
			if (b->eof || dist > o->pos) { /* (la fenêtre garde 64 Ko : dist <= 65536) */
				r = AR_E_CORRUPT;
				break;
			}
			while (len--) {
				if (o->pos == o->hist + MO_OUT && bout_flush(o)) {
					r = o->err;
					break;
				}
				if (o->total >= o->size) {
					r = AR_E_CORRUPT;
					break;
				}
				o->buf[o->pos] = o->buf[o->pos - dist];
				o->pos++;
				o->total++;
			}
			if (r)
				break;
		}
	} while (!r && !last);
	ar_mfree(s);
	return r;
}

/* ---- BZip2 ---------------------------------------------------------------------------------- */

#define BZ_GROUPS 6
#define BZ_ALPHA 258
#define BZ_SELMAX 18002 /* (comme bzip2 1.0.8 : les sélecteurs de plus sont lus, puis oubliés) */

struct bzh { /* le code d'un groupe : comme BZ2_hbCreateDecodeTables */
	int limit[22], base[22], perm[BZ_ALPHA];
	int minl;
};

struct bz {
	u32 crctab[256];
	u8 seq[256];
	u8 mtf[256];
	u32 cnt[256], cf[256];
	u8 sel[BZ_SELMAX];
	u8 len[BZ_GROUPS][BZ_ALPHA];
	struct bzh h[BZ_GROUPS];
	u32 *tt;
	u32 ttcap;
};

static void bz_table(struct bzh *t, const u8 *len, int n)
{
	int minl = 32, maxl = 0;
	for (int i = 0; i < n; i++) {
		if (len[i] < minl)
			minl = len[i];
		if (len[i] > maxl)
			maxl = len[i];
	}
	int pp = 0;
	for (int l = minl; l <= maxl; l++)
		for (int j = 0; j < n; j++)
			if (len[j] == l)
				t->perm[pp++] = j;
	for (int i = 0; i < 22; i++)
		t->base[i] = t->limit[i] = 0;
	for (int i = 0; i < n; i++)
		t->base[len[i] + 1]++;
	for (int i = 1; i < 22; i++)
		t->base[i] += t->base[i - 1];
	int vec = 0;
	for (int i = minl; i <= maxl; i++) {
		vec += t->base[i + 1] - t->base[i];
		t->limit[i] = vec - 1;
		vec <<= 1;
	}
	for (int i = minl + 1; i <= maxl; i++)
		t->base[i] = ((t->limit[i - 1] + 1) << 1) - t->base[i];
	t->minl = minl;
}

/* -> symbole, -1 : code inconnu ou entrée finie */
static int bz_sym(struct bin *b, const struct bzh *t, int n)
{
	int zn = t->minl;
	int zv = (int)msb(b, (u32)zn);
	for (;;) {
		if (b->eof || zn > 20)
			return -1;
		if (zv <= t->limit[zn])
			break;
		zn++;
		zv = zv << 1 | (int)msb(b, 1);
	}
	int i = zv - t->base[zn];
	if (i < 0 || i >= n)
		return -1;
	return t->perm[i];
}

/* un bloc : son CRC (bcrc) -> 0, erreur */
static long bz_block(struct bin *b, struct bout *o, struct bz *z, u32 bsz, u32 bcrc)
{
	if (msb(b, 1))
		return AR_E_METHOD; /* (bloc « randomisé » : bzip2 0.9.0, plus écrit depuis 1998) */
	u32 orig = msb(b, 24);
	u32 used = msb(b, 16), nin = 0;
	for (u32 i = 0; i < 16; i++)
		if (used & (0x8000u >> i)) {
			u32 u = msb(b, 16);
			for (u32 j = 0; j < 16; j++)
				if (u & (0x8000u >> j))
					z->seq[nin++] = (u8)(i * 16 + j);
		}
	if (!nin || b->eof)
		return AR_E_CORRUPT;
	int alpha = (int)nin + 2;
	u32 ng = msb(b, 3), nsel = msb(b, 15);
	if (ng < 2 || ng > BZ_GROUPS || !nsel || b->eof)
		return AR_E_CORRUPT;
	u8 pos[BZ_GROUPS];
	for (u32 i = 0; i < ng; i++)
		pos[i] = (u8)i;
	for (u32 i = 0; i < nsel; i++) {
		u32 j = 0;
		while (msb(b, 1)) {
			if (++j >= ng || b->eof)
				return AR_E_CORRUPT;
		}
		u8 v = pos[j];
		for (; j; j--)
			pos[j] = pos[j - 1];
		pos[0] = v;
		if (i < BZ_SELMAX)
			z->sel[i] = v;
	}
	if (nsel > BZ_SELMAX)
		nsel = BZ_SELMAX;
	for (u32 t = 0; t < ng; t++) {
		int c = (int)msb(b, 5);
		for (int i = 0; i < alpha; i++) {
			for (;;) {
				if (c < 1 || c > 20 || b->eof)
					return AR_E_CORRUPT;
				if (!msb(b, 1))
					break;
				c += msb(b, 1) ? -1 : 1;
			}
			z->len[t][i] = (u8)c;
		}
		bz_table(&z->h[t], z->len[t], alpha);
	}
	/* les symboles : MTF et séries de RUNA, RUNB */
	for (int i = 0; i < 256; i++) {
		z->mtf[i] = (u8)i;
		z->cnt[i] = 0;
	}
	u32 nb = 0, run = 0, w = 1, gs = 0, gp = 0;
	int eob = (int)nin + 1, g = -1;
	for (;;) {
		if (!gp) {
			if (gs >= nsel)
				return AR_E_CORRUPT;
			g = z->sel[gs++];
			gp = 50;
		}
		gp--;
		int sym = bz_sym(b, &z->h[g], alpha);
		if (sym < 0)
			return AR_E_CORRUPT;
		if (sym <= 1) { /* RUNA, RUNB */
			if (w > (1u << 21))
				return AR_E_CORRUPT;
			run += (u32)(sym + 1) * w;
			w <<= 1;
			if (run > bsz)
				return AR_E_CORRUPT;
			continue;
		}
		if (run) {
			u8 c = z->seq[z->mtf[0]];
			if (nb + run > bsz)
				return AR_E_CORRUPT;
			z->cnt[c] += run;
			while (run) {
				z->tt[nb++] = c;
				run--;
			}
			w = 1;
		}
		if (sym == eob)
			break;
		u32 k = (u32)sym - 1;
		u8 v = z->mtf[k];
		for (; k; k--)
			z->mtf[k] = z->mtf[k - 1];
		z->mtf[0] = v;
		u8 c = z->seq[v];
		if (nb >= bsz)
			return AR_E_CORRUPT;
		z->cnt[c]++;
		z->tt[nb++] = c;
	}
	if (orig >= nb)
		return AR_E_CORRUPT;
	/* la transformée inverse */
	u32 sum = 0;
	for (int i = 0; i < 256; i++) {
		z->cf[i] = sum;
		sum += z->cnt[i];
	}
	for (u32 i = 0; i < nb; i++) {
		u32 c = z->tt[i] & 0xFF;
		z->tt[z->cf[c]++] |= i << 8;
	}
	/* les séries de 4 (RLE1), le CRC du bloc */
	u32 tp = z->tt[orig] >> 8, crc = 0xFFFFFFFFu;
	int last = -1, rl = 0;
	for (u32 i = 0; i < nb; i++) {
		tp = z->tt[tp];
		u32 ch = tp & 0xFF;
		tp >>= 8;
		if (rl == 4) {
			for (u32 x = 0; x < ch; x++) {
				crc = crc << 8 ^ z->crctab[(crc >> 24 ^ (u32)last) & 0xFF];
				if (bout_put(o, (u8)last))
					return o->err;
			}
			rl = 0;
			continue;
		}
		if ((int)ch == last) {
			rl++;
		} else {
			rl = 1;
			last = (int)ch;
		}
		crc = crc << 8 ^ z->crctab[(crc >> 24 ^ ch) & 0xFF];
		if (bout_put(o, (u8)ch))
			return o->err;
	}
	if (~crc != bcrc)
		return AR_E_CRC;
	return 0;
}

static long bz_run(struct bin *b, struct bout *o)
{
	struct bz *z = ar_alloc(sizeof(struct bz));
	if (!z)
		return AR_E_NOMEM;
	for (u32 i = 0; i < 256; i++) {
		u32 c = i << 24;
		for (int k = 0; k < 8; k++)
			c = c & 0x80000000u ? c << 1 ^ 0x04C11DB7u : c << 1;
		z->crctab[i] = c;
	}
	long r = 0;
	for (int streams = 0;; streams++) {
		/* « BZh » et le niveau ; après le premier flux, la fin de l'entrée finit tout */
		b->bits = 0;
		b->nb = 0;
		if (streams && b->bi == b->bn && !b->left)
			break;
		u32 h = msb(b, 24), lv = msb(b, 8) - '0';
		if (b->eof || h != 0x425A68 || lv < 1 || lv > 9) {
			r = streams ? 0 : AR_E_CORRUPT; /* (des octets de bourrage après un flux : finis) */
			break;
		}
		u32 bsz = lv * 100000;
		if (bsz > z->ttcap) {
			ar_mfree(z->tt);
			z->tt = ar_alloc((u64)bsz * 4);
			z->ttcap = z->tt ? bsz : 0;
			if (!z->tt) {
				r = AR_E_NOMEM;
				break;
			}
		}
		u32 comb = 0;
		for (;;) {
			u32 m1 = msb(b, 24), m2 = msb(b, 24);
			if (b->eof) {
				r = AR_E_CORRUPT;
				break;
			}
			if (m1 == 0x177245 && m2 == 0x385090) { /* fin du flux */
				if (msb(b, 32) != comb || b->eof)
					r = AR_E_CRC;
				break;
			}
			if (m1 != 0x314159 || m2 != 0x265359) {
				r = AR_E_CORRUPT;
				break;
			}
			u32 bcrc = msb(b, 32);
			r = bz_block(b, o, z, bsz, bcrc);
			if (r)
				break;
			comb = (comb << 1 | comb >> 31) ^ bcrc;
		}
		if (r)
			break;
	}
	ar_mfree(z->tt);
	ar_mfree(z);
	return r;
}

/* ---- l'entrée ---------------------------------------------------------------------------- */

/* les octets compressés (off, pack dans la source), taille d'origine size, vers le puits k ;
 * *crc : CRC-32 de ce qui est sorti -> octets, AR_STOP (le puits a ce qu'il voulait), erreur */
long more_entry(struct reader *a, int method, u64 off, u64 pack, u64 size, struct sink *k, u32 *crc)
{
	struct bin b;
	struct bout o;
	memset(&b, 0, sizeof b);
	memset(&o, 0, sizeof o);
	b.a = a;
	b.pos = off;
	b.left = pack;
	b.buf = ar_alloc(MO_IN);
	o.k = k;
	o.hist = method == MO_DEFLATE64 ? MO_HIST : 0;
	o.buf = ar_alloc(MO_HIST + MO_OUT);
	o.size = size;
	long r = AR_E_NOMEM;
	if (b.buf && o.buf) {
		r = method == MO_DEFLATE64 ? d64_run(&b, &o) : bz_run(&b, &o);
		if (!r)
			r = bout_flush(&o);
		if (!r)
			r = o.total == size ? (long)size : AR_E_CORRUPT;
	}
	*crc = o.crc;
	ar_mfree(b.buf);
	ar_mfree(o.buf);
	return r;
}
