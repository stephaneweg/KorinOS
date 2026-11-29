/* diskprobe.c : voir diskprobe.h (memcmp, memcpy, memmove, memset : ceux du programme qui l'inclut). La table suit read_table et read_gpt de src/svc/common/blkserv.c (à garder
 * ensemble) ; le type FAT suit fat_mount de src/svc/fatfs/fat32.c. */
#include "diskprobe.h"

#define DP_LOG_MAX 8 /* partitions logiques (p5 à p12), comme blkserv */
#define DP_GPT_ENTRIES_MAX 1024

static uint32_t dp_le16(const unsigned char *p) { return (uint32_t)(p[0] | p[1] << 8); }
static uint32_t dp_le32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t dp_le64(const unsigned char *p) { return dp_le32(p) | (uint64_t)dp_le32(p + 4) << 32; }

static int dp_eq(const unsigned char *a, const char *b, unsigned n)
{
	for (unsigned i = 0; i < n; i++)
		if (a[i] != (unsigned char)b[i])
			return 0;
	return 1;
}

static void dp_note(struct dp_disk *d, const char *s)
{
	unsigned i = 0;
	for (; s[i] && i < sizeof d->note - 1; i++)
		d->note[i] = s[i];
	d->note[i] = 0;
}

/* UTF-16LE (n unités au plus, fin à 0) -> UTF-8 (max octets avec le 0) */
static void dp_utf16(char *o, unsigned max, const unsigned char *s, unsigned n)
{
	unsigned k = 0;
	for (unsigned i = 0; i < n; i++) {
		uint32_t u = dp_le16(s + 2 * i);
		if (!u)
			break;
		if ((u & 0xFC00) == 0xD800 && i + 1 < n && (dp_le16(s + 2 * i + 2) & 0xFC00) == 0xDC00) {
			u = 0x10000 + ((u & 0x3FF) << 10) + (dp_le16(s + 2 * i + 2) & 0x3FF);
			i++;
		}
		unsigned char b[4];
		unsigned m;
		if (u < 0x80) {
			b[0] = (unsigned char)u;
			m = 1;
		} else if (u < 0x800) {
			b[0] = (unsigned char)(0xC0 | u >> 6);
			b[1] = (unsigned char)(0x80 | (u & 0x3F));
			m = 2;
		} else if (u < 0x10000) {
			b[0] = (unsigned char)(0xE0 | u >> 12);
			b[1] = (unsigned char)(0x80 | ((u >> 6) & 0x3F));
			b[2] = (unsigned char)(0x80 | (u & 0x3F));
			m = 3;
		} else {
			b[0] = (unsigned char)(0xF0 | u >> 18);
			b[1] = (unsigned char)(0x80 | ((u >> 12) & 0x3F));
			b[2] = (unsigned char)(0x80 | ((u >> 6) & 0x3F));
			b[3] = (unsigned char)(0x80 | (u & 0x3F));
			m = 4;
		}
		if (k + m >= max)
			break;
		for (unsigned j = 0; j < m; j++)
			o[k++] = (char)b[j];
	}
	o[k] = 0;
}

/* un champ d'octets à blancs (étiquette FAT, ISO) -> texte sans les blancs de la fin ; octets de contrôle : '_' */
static void dp_blank(char *o, unsigned max, const unsigned char *s, unsigned n)
{
	unsigned len = 0;
	for (unsigned i = 0; i < n && i < max - 1; i++) {
		unsigned char c = s[i];
		if (!c)
			break;
		o[i] = (char)(c < 0x20 || c == 0x7F ? '_' : c);
		if (c != ' ')
			len = i + 1;
	}
	o[len] = 0;
}

/* ---- systèmes de fichiers */

static int dp_fat(const unsigned char *b, struct dp_part *p)
{
	if (dp_le16(b + 510) != 0xAA55 && b[0] != 0xEB && b[0] != 0xE9)
		return 0;
	uint32_t bps = dp_le16(b + 11), spc = b[13];
	if (bps < 512 || bps > 4096 || (bps & (bps - 1)) || !spc || (spc & (spc - 1)))
		return 0;
	uint64_t rsvd = dp_le16(b + 14), nfats = b[16], rootents = dp_le16(b + 17);
	uint64_t total = dp_le16(b + 19);
	if (!total)
		total = dp_le32(b + 32);
	uint64_t fatsz = dp_le16(b + 22);
	int bits = 0;
	if (!fatsz) {
		fatsz = dp_le32(b + 36);
		bits = 32;
		rootents = 0;
	}
	if (!rsvd || !nfats || nfats > 4 || !fatsz || !total)
		return 0;
	uint64_t data = rsvd + nfats * fatsz + (rootents * 32 + bps - 1) / bps;
	if (total <= data)
		return 0;
	uint64_t nclust = (total - data) / spc;
	if (!nclust)
		return 0;
	if (!bits) {
		if (!rootents || nclust > 65524)
			return 0;
		bits = nclust < 4085 ? 12 : 16;
	}
	p->fs_bytes = nclust * spc * bps;
	if (bps != 512) {
		p->fs = DP_FS_FAT_SECTOR;
		return 1;
	}
	p->fs = bits == 12 ? DP_FS_FAT12 : bits == 16 ? DP_FS_FAT16 : DP_FS_FAT32;
	unsigned at = bits == 32 ? 71 : 43, sig = bits == 32 ? 66 : 38;
	if (b[sig] == 0x29) {
		dp_blank(p->label, sizeof p->label, b + at, 11);
		if (dp_eq((const unsigned char *)p->label, "NO NAME", 8))
			p->label[0] = 0;
	}
	return 1;
}

/* exFAT : l'étiquette est une entrée (0x83) de la racine, lue dans son premier cluster (8 secteurs au plus) */
static void dp_exfat(dp_read_fn rd, void *ctx, uint64_t first, const unsigned char *b, struct dp_part *p)
{
	p->fs = DP_FS_EXFAT;
	unsigned bsh = b[108], csh = b[109];
	if (bsh != 9 || csh > 16)
		return;
	p->fs_bytes = (uint64_t)dp_le32(b + 92) << (bsh + csh);
	uint64_t heap = dp_le32(b + 88), root = dp_le32(b + 96);
	if (root < 2)
		return;
	uint64_t sec = first + heap + ((root - 2) << csh);
	unsigned n = (1u << csh) < 8 ? (1u << csh) : 8;
	unsigned char buf[8 * 512];
	if (rd(ctx, sec, n, buf) < 0)
		return;
	for (unsigned i = 0; i < n * 512 / 32; i++) {
		const unsigned char *e = buf + i * 32;
		if (!e[0])
			break;
		if (e[0] == 0x83) {
			dp_utf16(p->label, sizeof p->label, e + 2, e[1] > 11 ? 11 : e[1]);
			break;
		}
	}
}

/* ISO 9660 et UDF : la suite des descripteurs de volume depuis le bloc 16 de 2048 octets (CD001 : ISO 9660, Joliet ;
 * BEA01, NSR02, NSR03 : UDF) -> 1 si l'un d'eux ; UDF l'emporte (l'arbre qu'isofs lit), son étiquette est le nom du
 * volume logique ; Rock Ridge : la marque SP dans le « . » de la racine */
static int dp_optical(dp_read_fn rd, void *ctx, uint64_t first, uint64_t count, struct dp_part *p)
{
	unsigned char b[2048], pvd[2048];
	int iso = 0, joliet = 0, udf = 0;
	for (uint64_t s = 16; s < 48 && (s + 1) * 4 <= count; s++) {
		if (rd(ctx, first + s * 4, 4, b) < 0)
			break;
		if (dp_eq(b + 1, "CD001", 5)) {
			if (b[0] == 1 && !iso) {
				memcpy(pvd, b, 2048);
				iso = 1;
			} else if (b[0] == 2 && b[88] == '%' && b[89] == '/' && (b[90] == '@' || b[90] == 'C' || b[90] == 'E')) {
				joliet = 1;
			}
			continue;
		}
		if (dp_eq(b + 1, "NSR02", 5) || dp_eq(b + 1, "NSR03", 5)) {
			udf = 1;
			continue;
		}
		if (dp_eq(b + 1, "BEA01", 5) || dp_eq(b + 1, "TEA01", 5) || dp_eq(b + 1, "BOOT2", 5))
			continue;
		break;
	}
	if (!iso && !udf)
		return 0;
	int rr = 0;
	if (iso) {
		p->fs_bytes = (uint64_t)dp_le32(pvd + 80) * dp_le16(pvd + 128);
		dp_blank(p->label, 33, pvd + 40, 32);
		uint64_t root = dp_le32(pvd + 156 + 2); /* le « . » de la racine : SP (SUSP) -> Rock Ridge */
		if ((root + 1) * 4 <= count && rd(ctx, first + root * 4, 4, b) >= 0 && b[0] >= 34) {
			unsigned nl = b[32], su = 33 + nl + !(nl & 1);
			rr = su + 7 <= b[0] && b[su] == 'S' && b[su + 1] == 'P' && b[su + 4] == 0xBE && b[su + 5] == 0xEF;
		}
	}
	p->fs = udf ? DP_FS_UDF : DP_FS_ISO9660;
	char *e = p->extra;
	const char *parts[3] = {0, 0, 0};
	int n = 0;
	if (udf && iso)
		parts[n++] = "ISO 9660";
	if (joliet)
		parts[n++] = "Joliet";
	if (rr)
		parts[n++] = "Rock Ridge";
	for (int i = 0; i < n; i++) {
		const char *q = parts[i];
		if (i) {
			*e++ = ',';
			*e++ = ' ';
		}
		while (*q)
			*e++ = *q++;
	}
	*e = 0;
	if (udf) { /* l'ancre (bloc 256), la suite principale des descripteurs, le volume logique (6) : son nom */
		if (257 * 4 > count || rd(ctx, first + 256 * 4, 4, b) < 0 || dp_le16(b) != 2)
			return 1;
		uint64_t vds = dp_le32(b + 20), n2 = dp_le32(b + 16) / 2048;
		for (uint64_t i = 0; i < n2 && i < 32 && (vds + i + 1) * 4 <= count; i++) {
			if (rd(ctx, first + (vds + i) * 4, 4, b) < 0)
				break;
			unsigned tag = dp_le16(b);
			if (tag == 8)
				break;
			if (tag == 5 && !p->fs_bytes)
				p->fs_bytes = (uint64_t)dp_le32(b + 192) * 2048;
			if (tag == 6) {
				unsigned l = b[84 + 127];
				if (l > 127)
					l = 127;
				if (l > 1 && (b[84] == 8 || b[84] == 16)) {
					char lab[64];
					if (b[84] == 16) {
						unsigned char t16[128];
						for (unsigned k = 0; k + 1 < l; k += 2) { /* (UTF-16 grand-boutiste -> petit) */
							t16[k] = b[85 + k + 1];
							t16[k + 1] = b[85 + k];
						}
						dp_utf16(lab, sizeof lab, t16, (l - 1) / 2);
					} else {
						unsigned k = 0;
						for (; k + 1 < l && k < sizeof lab - 1; k++)
							lab[k] = (char)(b[85 + k] < 0x20 || b[85 + k] > 0x7E ? '_' : b[85 + k]);
						lab[k] = 0;
					}
					memcpy(p->label, lab, sizeof p->label < sizeof lab ? sizeof p->label : sizeof lab);
					p->label[sizeof p->label - 1] = 0;
				}
			}
		}
	}
	return 1;
}

int dp_detect(dp_read_fn rd, void *ctx, uint64_t first, uint64_t count, struct dp_part *p)
{
	unsigned char b[8 * 512];
	p->fs = DP_FS_UNKNOWN;
	p->label[0] = 0;
	p->fs_bytes = 0;
	if (rd(ctx, first, count >= 8 ? 8 : (unsigned)count, b) < 0)
		return p->fs;
	if (count < 8) /* (le reste à zéro : un très petit disque) */
		memset(b + count * 512, 0, (8 - count) * 512);
	if (count >= 72 && dp_optical(rd, ctx, first, count, p)) /* (d'abord : le MBR d'une ISO hybride n'est pas un FAT) */
		return p->fs;
	if (dp_eq(b + 3, "EXFAT   ", 8)) {
		dp_exfat(rd, ctx, first, b, p);
		return p->fs;
	}
	if (dp_eq(b + 3, "NTFS    ", 8)) {
		p->fs = DP_FS_NTFS;
		p->fs_bytes = dp_le64(b + 40) * dp_le16(b + 11);
		return p->fs;
	}
	if (dp_fat(b, p))
		return p->fs;
	/* ext2/3/4 : le superbloc à l'octet 1024, sa signature 0xEF53 en +56 */
	const unsigned char *sb = b + 1024;
	if (count >= 4 && dp_le16(sb + 56) == 0xEF53) {
		uint32_t incompat = dp_le32(sb + 96);
		p->fs = incompat & 0x40 ? DP_FS_EXT4 : DP_FS_EXT23; /* (INCOMPAT_EXTENTS) */
		uint64_t blocks = dp_le32(sb + 4) | (incompat & 0x80 ? (uint64_t)dp_le32(sb + 0x150) << 32 : 0);
		p->fs_bytes = blocks << (10 + dp_le32(sb + 24));
		dp_blank(p->label, 17, sb + 120, 16);
		return p->fs;
	}
	/* échange de Linux : « SWAPSPACE2 » à la fin de la première page */
	if (dp_eq(b + 4086, "SWAPSPACE2", 10) || dp_eq(b + 4086, "SWAP-SPACE", 10)) {
		p->fs = DP_FS_SWAP;
		return p->fs;
	}
	/* vide : le début n'est que des zéros */
	if (rd(ctx, first, count >= 8 ? 8 : (unsigned)count, b) >= 0) {
		int zero = 1;
		for (unsigned i = 0; i < 8 * 512 && i < count * 512 && zero; i++)
			zero = !b[i];
		if (zero)
			p->fs = DP_FS_EMPTY;
	}
	return p->fs;
}

/* ---- la table (comme blkserv) */

static struct dp_part *dp_add(struct dp_disk *d, uint64_t first, uint64_t count, unsigned type, int num)
{
	if (d->n >= DP_PARTS || !count || first >= d->sectors)
		return 0;
	if (first + count > d->sectors || first + count < first)
		count = d->sectors - first; /* (dépasse la fin : coupée) */
	struct dp_part *p = &d->p[d->n++];
	memset(p, 0, sizeof *p);
	p->num = num;
	p->first = first;
	p->count = count;
	p->type = type;
	return p;
}

static uint32_t dp_crc32(uint32_t crc, const unsigned char *p, uint64_t n)
{
	crc = ~crc;
	while (n--) {
		crc ^= *p++;
		for (int k = 0; k < 8; k++)
			crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1));
	}
	return ~crc;
}

static int dp_guid_is(const unsigned char *g, uint32_t a, uint16_t b, uint16_t c, const unsigned char *rest)
{
	return dp_le32(g) == a && dp_le16(g + 4) == b && dp_le16(g + 6) == c && !memcmp(g + 8, rest, 8);
}

static void dp_gpt(dp_read_fn rd, void *ctx, struct dp_disk *d)
{
	unsigned char h[512];
	if (rd(ctx, 1, 1, h) < 0 || !dp_eq(h, "EFI PART", 8)) {
		dp_note(d, "MBR protecteur sans en-tête GPT lisible");
		return;
	}
	uint32_t hsize = dp_le32(h + 12);
	if (hsize < 92 || hsize > 512) {
		dp_note(d, "en-tête GPT refusé");
		return;
	}
	uint32_t hcrc = dp_le32(h + 16);
	h[16] = h[17] = h[18] = h[19] = 0;
	int crc_ok = dp_crc32(0, h, hsize) == hcrc;
	uint64_t lba = dp_le64(h + 72);
	uint32_t count = dp_le32(h + 80), esz = dp_le32(h + 84), ecrc = dp_le32(h + 88);
	if (esz < 128 || esz > 512 || (512 % esz) || count > DP_GPT_ENTRIES_MAX || lba < 2 || lba >= d->sectors) {
		dp_note(d, "entrées GPT refusées");
		return;
	}
	d->table = DP_TABLE_GPT;
	unsigned per = 512 / esz;
	uint32_t crc = 0;
	unsigned char s[512];
	static const unsigned char efi[8] = {0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B};
	static const unsigned char basic[8] = {0x87, 0xC0, 0x68, 0xB6, 0xB7, 0x26, 0x99, 0xC7};
	static const unsigned char linux_[8] = {0x8E, 0x79, 0x3D, 0x69, 0xD8, 0x47, 0x7D, 0xE4};
	static const unsigned char msr[8] = {0x81, 0x7D, 0xF9, 0x2D, 0xF0, 0x02, 0x15, 0xAE};
	for (uint32_t i = 0; i < count; i++) {
		if (i % per == 0) {
			if (rd(ctx, lba + i / per, 1, s) < 0) {
				crc_ok = 0;
				break;
			}
			crc = dp_crc32(crc, s, 512 < (count - i) * esz ? 512 : (count - i) * esz);
		}
		const unsigned char *e = s + (i % per) * esz;
		int empty = 1;
		for (int k = 0; k < 16; k++)
			empty &= e[k] == 0;
		if (empty)
			continue;
		uint64_t first = dp_le64(e + 32), last = dp_le64(e + 40);
		if (last < first)
			continue;
		struct dp_part *p = dp_add(d, first, last - first + 1, 0xEE, (int)i + 1);
		if (!p)
			continue;
		p->gpt = 1;
		p->gpt_kind = dp_guid_is(e, 0xC12A7328, 0xF81F, 0x11D2, efi)		? 1
			      : dp_guid_is(e, 0xEBD0A0A2, 0xB9E5, 0x4433, basic)	? 2
			      : dp_guid_is(e, 0x0FC63DAF, 0x8483, 0x4772, linux_) ? 3
			      : dp_guid_is(e, 0xE3C9E316, 0x0B5C, 0x4DB8, msr)	? 4
										: 0;
		dp_utf16(p->name, sizeof p->name, e + 56, 36);
	}
	d->crc_ok = crc_ok && crc == ecrc;
	if (!d->crc_ok)
		dp_note(d, "GPT : CRC faux");
}

long dp_probe(dp_read_fn rd, void *ctx, uint64_t sectors, struct dp_disk *d)
{
	memset(d, 0, sizeof *d);
	d->sectors = sectors;
	unsigned char s0[512];
	if (!sectors || rd(ctx, 0, 1, s0) < 0)
		return -5;
	int table = 1;
	if (dp_le16(s0 + 510) != 0xAA55) {
		table = 0;
	} else if (s0[82] == 'F' || dp_eq(s0 + 3, "EXFAT   ", 8) || dp_eq(s0 + 54, "FAT1", 4)) {
		table = 0; /* un secteur de démarrage d'emblée */
	} else {
		int used = 0;
		for (int i = 0; i < 4; i++) {
			const unsigned char *e = s0 + 446 + 16 * i;
			if (e[0] != 0 && e[0] != 0x80)
				table = 0;
			used += e[4] != 0;
		}
		if (!used)
			table = 0;
	}
	if (table) {
		int prot = 0;
		for (int i = 0; i < 4; i++)
			prot |= s0[446 + 16 * i + 4] == 0xEE;
		if (prot) {
			dp_gpt(rd, ctx, d);
		} else {
			d->table = DP_TABLE_MBR;
			uint64_t ext = 0;
			for (int i = 0; i < 4; i++) {
				const unsigned char *e = s0 + 446 + 16 * i;
				unsigned type = e[4];
				if (!type)
					continue;
				if (type == 0x05 || type == 0x0F)
					ext = dp_le32(e + 8);
				else
					dp_add(d, dp_le32(e + 8), dp_le32(e + 12), type, i + 1);
			}
			uint64_t ebr = ext;
			unsigned char s[512];
			for (int n = 5; ext && n < 5 + DP_LOG_MAX; n++) {
				if (rd(ctx, ebr, 1, s) < 0 || dp_le16(s + 510) != 0xAA55)
					break;
				const unsigned char *e = s + 446;
				if (!e[4])
					break;
				dp_add(d, dp_le32(e + 8) + ebr, dp_le32(e + 12), e[4], n);
				e = s + 462;
				if (!e[4])
					break;
				uint64_t next = dp_le32(e + 8) + ext;
				if (next <= ext)
					break;
				ebr = next;
			}
		}
	}
	if (d->table == DP_TABLE_NONE) {
		struct dp_part *p = dp_add(d, 0, sectors, 0, 0);
		if (p)
			dp_detect(rd, ctx, 0, sectors, p);
		return 0;
	}
	for (int i = 0; i < d->n; i++)
		dp_detect(rd, ctx, d->p[i].first, d->p[i].count, &d->p[i]);
	/* une image hybride : un ISO 9660 ou un UDF sur le disque entier, la table devant lui (le disque entier, num 0, en
	   tête : il se monte sur /media/imgN) */
	struct dp_part whole;
	memset(&whole, 0, sizeof whole);
	if (dp_detect(rd, ctx, 0, sectors, &whole) == DP_FS_ISO9660 || whole.fs == DP_FS_UDF) {
		if (d->n == DP_PARTS)
			d->n--;
		memmove(&d->p[1], &d->p[0], (unsigned)d->n * sizeof d->p[0]);
		d->p[0] = whole;
		d->p[0].count = sectors;
		d->n++;
	}
	return 0;
}

const char *dp_fs_name(int fs)
{
	switch (fs) {
	case DP_FS_EMPTY: return "vide";
	case DP_FS_FAT12: return "FAT12";
	case DP_FS_FAT16: return "FAT16";
	case DP_FS_FAT32: return "FAT32";
	case DP_FS_EXFAT: return "exFAT";
	case DP_FS_EXT4: return "ext4";
	case DP_FS_EXT23: return "ext2/ext3";
	case DP_FS_NTFS: return "NTFS";
	case DP_FS_ISO9660: return "ISO 9660";
	case DP_FS_UDF: return "UDF";
	case DP_FS_FAT_SECTOR: return "FAT (grands secteurs)";
	case DP_FS_SWAP: return "échange Linux";
	default: return "inconnu";
	}
}

int dp_optical_fs(int fs)
{
	return fs == DP_FS_ISO9660 || fs == DP_FS_UDF;
}

int dp_redundant(const struct dp_disk *d, int i)
{
	return d->n && d->p[0].num == 0 && i > 0 && d->p[i].first == 0 && dp_optical_fs(d->p[i].fs) && dp_optical_fs(d->p[0].fs);
}

const char *dp_fs_service(int fs)
{
	switch (fs) {
	case DP_FS_FAT12:
	case DP_FS_FAT16:
	case DP_FS_FAT32:
	case DP_FS_EXFAT: return "fatfs";
	case DP_FS_EXT4: return "ext4fs";
	case DP_FS_ISO9660:
	case DP_FS_UDF: return "isofs";
	default: return 0;
	}
}

const char *dp_type_name(const struct dp_part *p)
{
	if (!p->num)
		return "disque entier";
	if (p->gpt) {
		switch (p->gpt_kind) {
		case 1: return "EFI (GPT)";
		case 2: return "données (GPT)";
		case 3: return "Linux (GPT)";
		case 4: return "réservée Microsoft (GPT)";
		default: return "GPT";
		}
	}
	switch (p->type) {
	case 0x01: return "FAT12 (0x01)";
	case 0x04: return "FAT16 < 32 Mo (0x04)";
	case 0x06: return "FAT16 (0x06)";
	case 0x0E: return "FAT16 LBA (0x0E)";
	case 0x0B: return "FAT32 (0x0B)";
	case 0x0C: return "FAT32 LBA (0x0C)";
	case 0x07: return "NTFS/exFAT (0x07)";
	case 0x83: return "Linux (0x83)";
	case 0x82: return "échange Linux (0x82)";
	case 0xEF: return "EFI (0xEF)";
	case 0x17: return "cachée (0x17)";
	case 0x00: return "vide (0x00)";
	default: return "MBR";
	}
}
