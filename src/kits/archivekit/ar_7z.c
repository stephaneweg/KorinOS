/* ar_7z.c - lire une archive 7z (en lecture seulement) : l'en-tête est lu
 * par le LZMA SDK (lzma/, domaine public, repris tel quel), les blocs sont
 * décodés ici en flux, par morceaux, sans tout mettre en mémoire.
 *
 * Un bloc (« folder ») est une suite de fichiers compressés ensemble (archive
 * solide). Pour lire un fichier, on décode son bloc depuis le début jusqu'à
 * lui ; l'état reste ouvert : le fichier suivant du même bloc continue de là
 * (ar_extract_all décode donc chaque bloc une seule fois).
 *
 * Méthodes : copie, LZMA, LZMA2, PPMd, suivies ou non d'un filtre (BCJ x86,
 * ARM, ARMT, ARM64, PPC, SPARC, IA64, RISC-V, Delta) ; BCJ2 (quatre flux) par
 * le SDK, le bloc entier en mémoire. Le reste (AES, BZip2, Deflate, Zstd...) :
 * AR_E_CRYPT ou AR_E_METHOD à la lecture, la liste reste lisible. */
#include "ar.h"
#include "lzma_conf.h"
#include "lzma/7z.h"
#include "lzma/7zCrc.h"
#include "lzma/Bra.h"
#include "lzma/CpuArch.h"
#include "lzma/Delta.h"
#include "lzma/Lzma2Dec.h"
#include "lzma/LzmaDec.h"
#include "lzma/Ppmd7.h"

#define Z7_LOOK 16384    /* tampon de lecture de l'en-tête */
#define Z7_IBUF 65536    /* entrée compressée */
#define Z7_OBUF 262144   /* sortie d'un morceau (et ce que le filtre garde) */
#define Z7_NONE 0xFFFFFFFFu

/* identifiants des méthodes (DOC/Methods.txt du SDK) */
#define M_COPY 0
#define M_DELTA 3
#define M_ARM64 0xA
#define M_RISCV 0xB
#define M_LZMA2 0x21
#define M_LZMA 0x30101
#define M_BCJ 0x3030103
#define M_BCJ2 0x303011B
#define M_PPC 0x3030205
#define M_IA64 0x3030401
#define M_ARM 0x3030501
#define M_ARMT 0x3030701
#define M_SPARC 0x3030805
#define M_PPMD 0x30401
#define M_AES 0x6F10701
#define M_DEFLATE 0x40108
#define M_DEFLATE64 0x40109
#define M_BZIP2 0x40202

/* ce qui produit les octets du bloc */
enum { K_COPY = 1, K_LZMA, K_LZMA2, K_PPMD, K_WHOLE };
/* le filtre derrière */
enum { F_NONE = 0, F_X86, F_RISC, F_DELTA };

struct z7;

struct z7in {
	IByteIn vt; /* (en premier : PPMd lit par lui) */
	struct z7 *z;
};

struct z7 {
	ISzAlloc alloc;
	ISeekInStream seek;
	CLookToRead2 look;
	struct reader *a;
	u64 spos; /* position de lecture de l'en-tête */
	CSzArEx db;
	u64 maxname; /* plus long nom, en caractères UTF-16 */

	/* le bloc en cours (Z7_NONE : aucun) */
	u32 folder;
	int kind, filt;
	long err;      /* erreur du bloc : il faut le reprendre */
	u64 funpack;   /* octets du bloc */
	u64 mout;      /* octets déjà produits par la méthode */
	u64 ppos;      /* prochain octet compressé dans la source */
	u64 pleft;     /* octets compressés restants */
	u8 *ib;        /* entrée */
	u64 ipos, iend;
	u8 *ob;        /* sortie : [0, conv) prêts, [conv, fill) attendent le filtre */
	u64 ooff, conv, fill;
	u64 cpos;      /* position dans le bloc de ob[ooff] */
	u64 done;      /* octets du bloc passés par le filtre */
	u32 fcrc;      /* CRC du bloc, au fil du décodage */
	int fcrc_on;
	/* méthodes */
	CLzmaDec lz;
	CLzma2Dec lz2;
	u8 *dic;
	CPpmd7 *ppmd;
	struct z7in bin;
	int bin_eof; /* l'entrée de PPMd a manqué */
	u8 *whole; /* BCJ2 : le bloc entier */
	/* filtre */
	z7_Func_BranchConv bra;
	u32 pc, x86;
	unsigned delta;
	Byte dstate[DELTA_STATE_SIZE];
};

/* la somme du SDK : celle du kit */
UInt32 Z7_FASTCALL CrcCalc(const void *data, size_t size)
{
	return crc32_upd(0, data, size);
}

static void *z_alloc(ISzAllocPtr p, size_t n)
{
	(void)p;
	return ar_alloc(n ? n : 1);
}

static void z_free(ISzAllocPtr p, void *q)
{
	(void)p;
	ar_mfree(q);
}

static struct z7 *z_of_seek(ISeekInStreamPtr p)
{
	return (struct z7 *)((u8 *)p - __builtin_offsetof(struct z7, seek));
}

static SRes z_read(ISeekInStreamPtr p, void *buf, size_t *size)
{
	struct z7 *z = z_of_seek(p);
	u64 n = *size, len = z->a->len;
	if (z->spos >= len)
		n = 0;
	else if (n > len - z->spos)
		n = len - z->spos;
	*size = 0;
	if (n) {
		if (src_read(z->a, z->spos, buf, n))
			return SZ_ERROR_READ;
		z->spos += n;
		*size = n;
	}
	return SZ_OK;
}

static SRes z_seek(ISeekInStreamPtr p, Int64 *pos, ESzSeek origin)
{
	struct z7 *z = z_of_seek(p);
	Int64 base = origin == SZ_SEEK_SET ? 0 : origin == SZ_SEEK_CUR ? (Int64)z->spos : (Int64)z->a->len;
	Int64 np = base + *pos;
	if (np < 0)
		return SZ_ERROR_PARAM;
	z->spos = (u64)np;
	*pos = np;
	return SZ_OK;
}

/* résultat du SDK -> erreur du kit */
static long z_err(SRes r)
{
	switch (r) {
	case SZ_OK:
		return 0;
	case SZ_ERROR_MEM:
		return AR_E_NOMEM;
	case SZ_ERROR_CRC:
		return AR_E_CRC;
	case SZ_ERROR_UNSUPPORTED:
		return AR_E_METHOD;
	case SZ_ERROR_NO_ARCHIVE:
		return AR_E_FORMAT;
	case SZ_ERROR_READ:
		return AR_E_IO;
	default:
		return AR_E_CORRUPT;
	}
}

/* --- le bloc en cours ------------------------------------------------------------- */

static void z_stop(struct z7 *z)
{
	if (z->kind == K_LZMA)
		LzmaDec_FreeProbs(&z->lz, &z->alloc);
	else if (z->kind == K_LZMA2)
		Lzma2Dec_FreeProbs(&z->lz2, &z->alloc);
	if (z->ppmd) {
		Ppmd7_Free(z->ppmd, &z->alloc);
		ar_mfree(z->ppmd);
		z->ppmd = 0;
	}
	ar_mfree(z->dic);
	z->dic = 0;
	ar_mfree(z->whole);
	z->whole = 0;
	z->kind = 0;
	z->folder = Z7_NONE;
}

/* le tampon d'entrée : encore des octets compressés -> 0, erreur */
static long z_refill(struct z7 *z)
{
	u64 n = z->pleft < Z7_IBUF ? z->pleft : Z7_IBUF;
	if (!n)
		return AR_E_CORRUPT;
	long r = src_read(z->a, z->ppos, z->ib, n);
	if (r)
		return r;
	z->ppos += n;
	z->pleft -= n;
	z->ipos = 0;
	z->iend = n;
	return 0;
}

static Byte z_byte(IByteInPtr p)
{
	struct z7 *z = ((const struct z7in *)p)->z;
	if (z->ipos == z->iend) {
		if (!z->pleft || z_refill(z)) {
			z->bin_eof = 1;
			return 0;
		}
	}
	return z->ib[z->ipos++];
}

static u32 z_le32(const u8 *p)
{
	return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24;
}

/* méthode d'un codeur (identifiant tronqué à 32 bits par le SDK) */
static u32 z_method(const CSzFolder *f, u32 c)
{
	return f->Coders[c].MethodID;
}

/* décrit le bloc fo : f rempli, -> 0, erreur */
static long z_folder(struct z7 *z, u32 fo, CSzFolder *f)
{
	const CSzAr *p = &z->db.db;
	CSzData sd;
	sd.Data = p->CodersData + p->FoCodersOffsets[fo];
	sd.Size = p->FoCodersOffsets[fo + 1] - p->FoCodersOffsets[fo];
	if (SzGetNextFolderItem(f, &sd) != SZ_OK)
		return AR_E_CORRUPT;
	return 0;
}

/* bloc fo -> 1 : chiffré (AES) */
static int z_crypted(struct z7 *z, u32 fo)
{
	CSzFolder f;
	if (z_folder(z, fo, &f))
		return 0;
	for (u32 c = 0; c < f.NumCoders; c++)
		if (z_method(&f, c) == M_AES)
			return 1;
	return 0;
}

/* le filtre du codeur 1 -> 0, AR_E_METHOD */
static long z_filter(struct z7 *z, const CSzFolder *f)
{
	const CSzCoderInfo *c = &f->Coders[1];
	const u8 *pr = z->db.db.CodersData + z->db.db.FoCodersOffsets[z->folder] + c->PropsOffset;
	u32 m = c->MethodID;
	z->pc = 0;
	z->x86 = Z7_BRANCH_CONV_ST_X86_STATE_INIT_VAL;
	if (m == M_DELTA) {
		if (c->PropsSize != 1)
			return AR_E_METHOD;
		z->delta = (unsigned)pr[0] + 1;
		Delta_Init(z->dstate);
		z->filt = F_DELTA;
		return 0;
	}
	if (m == M_BCJ) {
		if (c->PropsSize)
			return AR_E_METHOD;
		z->filt = F_X86;
		return 0;
	}
	if (m == M_ARM64 || m == M_RISCV) {
		if (c->PropsSize == 4) {
			z->pc = z_le32(pr);
			if (z->pc & (m == M_ARM64 ? 3 : 1))
				return AR_E_METHOD;
		} else if (c->PropsSize) {
			return AR_E_METHOD;
		}
		z->bra = m == M_ARM64 ? z7_BranchConv_ARM64_Dec : z7_BranchConv_RISCV_Dec;
		z->filt = F_RISC;
		return 0;
	}
	if (c->PropsSize)
		return AR_E_METHOD;
	switch (m) {
	case M_PPC:
		z->bra = z7_BranchConv_PPC_Dec;
		break;
	case M_IA64:
		z->bra = z7_BranchConv_IA64_Dec;
		break;
	case M_ARM:
		z->bra = z7_BranchConv_ARM_Dec;
		break;
	case M_ARMT:
		z->bra = z7_BranchConv_ARMT_Dec;
		break;
	case M_SPARC:
		z->bra = z7_BranchConv_SPARC_Dec;
		break;
	default:
		return AR_E_METHOD;
	}
	z->filt = F_RISC;
	return 0;
}

/* reprend le bloc fo depuis son début -> 0, erreur */
static long z_start(struct z7 *z, u32 fo)
{
	const CSzAr *p = &z->db.db;
	CSzFolder f;
	long r;
	z_stop(z);
	z->err = 0;
	r = z_folder(z, fo, &f);
	if (r)
		return r;
	if (z_crypted(z, fo))
		return AR_E_CRYPT;
	z->folder = fo;
	z->funpack = SzAr_GetFolderUnpackSize(p, fo);
	z->mout = 0;
	z->ipos = z->iend = 0;
	z->ooff = z->conv = z->fill = 0;
	z->cpos = z->done = 0;
	z->fcrc = 0;
	z->fcrc_on = SzBitWithVals_Check(&p->FolderCRCs, fo);
	z->filt = F_NONE;
	u32 ps = p->FoStartPackStreamIndex[fo];
	z->ppos = z->db.dataPos + p->PackPositions[ps];
	z->pleft = p->PackPositions[ps + 1] - p->PackPositions[ps];
	if (z->ppos > z->a->len || z->pleft > z->a->len - z->ppos)
		return AR_E_CORRUPT;

	/* BCJ2 (quatre flux) : le SDK décode le bloc entier */
	if (f.NumCoders == 4) {
		if (z_method(&f, 3) != M_BCJ2)
			return AR_E_METHOD;
		if (z->funpack != (size_t)z->funpack)
			return AR_E_NOMEM;
		z->whole = ar_alloc(z->funpack ? z->funpack : 1);
		if (!z->whole)
			return AR_E_NOMEM;
		z->kind = K_WHOLE;
		z->fcrc_on = 0; /* (vérifié par le SDK) */
		LookToRead2_INIT(&z->look);
		r = z_err(SzAr_DecodeFolder(p, fo, &z->look.vt, z->db.dataPos, z->whole, (size_t)z->funpack, &z->alloc));
		if (r) {
			z_stop(z);
			return r;
		}
		z->folder = fo;
		z->kind = K_WHOLE;
		return 0;
	}
	if (f.NumCoders < 1 || f.NumCoders > 2 || f.Coders[0].NumStreams != 1 || f.NumPackStreams != 1 ||
	    f.PackStreams[0] != 0)
		return AR_E_METHOD;
	if (f.NumCoders == 2) {
		if (f.NumBonds != 1 || f.Bonds[0].InIndex != 1 || f.Bonds[0].OutIndex != 0 ||
		    f.Coders[1].NumStreams != 1)
			return AR_E_METHOD;
		r = z_filter(z, &f);
		if (r)
			return r;
	} else if (f.NumBonds) {
		return AR_E_METHOD;
	}

	const CSzCoderInfo *c = &f.Coders[0];
	const u8 *pr = p->CodersData + p->FoCodersOffsets[fo] + c->PropsOffset;
	u64 dsz;
	switch (c->MethodID) {
	case M_COPY:
		if (z->pleft != z->funpack)
			return AR_E_CORRUPT;
		z->kind = K_COPY;
		return 0;
	case M_LZMA: {
		CLzmaProps lp;
		if (LzmaProps_Decode(&lp, pr, c->PropsSize) != SZ_OK)
			return AR_E_METHOD;
		LzmaDec_CONSTRUCT(&z->lz)
		if (LzmaDec_AllocateProbs(&z->lz, pr, c->PropsSize, &z->alloc) != SZ_OK)
			return AR_E_NOMEM;
		z->kind = K_LZMA;
		dsz = lp.dicSize;
		break;
	}
	case M_LZMA2: {
		if (c->PropsSize != 1 || pr[0] > 40)
			return AR_E_METHOD;
		Lzma2Dec_CONSTRUCT(&z->lz2)
		if (Lzma2Dec_AllocateProbs(&z->lz2, pr[0], &z->alloc) != SZ_OK)
			return AR_E_NOMEM;
		z->kind = K_LZMA2;
		dsz = pr[0] == 40 ? 0xFFFFFFFFu : (u64)(2 | (pr[0] & 1)) << (pr[0] / 2 + 11);
		break;
	}
	case M_DEFLATE:
	case M_DEFLATE64:
	case M_BZIP2: { /* tout le flux en mémoire (ar_inflate.c, ar_more.c), le filtre par-dessus */
		if (z->funpack != (size_t)z->funpack)
			return AR_E_NOMEM;
		z->whole = ar_alloc(z->funpack ? z->funpack : 1);
		if (!z->whole)
			return AR_E_NOMEM;
		struct sink k = {SKK_FIXED, (u64)z->whole, 0, z->funpack};
		long r2;
		if (c->MethodID == M_DEFLATE) {
			struct infl *s = ar_alloc(sizeof(struct infl));
			if (!s)
				return AR_E_NOMEM;
			rd_ifbegin(z->a, s, z->ppos, z->pleft, 0, 0, &k, AR_RAW);
			r2 = if_run(s);
			ar_mfree(s);
		} else {
			u32 crc;
			r2 = more_entry(z->a, c->MethodID == M_BZIP2 ? MO_BZIP2 : MO_DEFLATE64, z->ppos, z->pleft,
					z->funpack, &k, &crc);
		}
		if (r2 < 0)
			return r2 == AR_E_SPACE ? AR_E_CORRUPT : r2;
		if ((u64)r2 != z->funpack)
			return AR_E_CORRUPT;
		z->kind = K_WHOLE;
		return 0;
	}
	case M_PPMD: {
		if (c->PropsSize < 5) /* (comme 7-Zip : 5 octets ou plus ; py7zr en écrit 7) */
			return AR_E_METHOD;
		unsigned order = pr[0];
		u32 mem = z_le32(pr + 1);
		if (order < PPMD7_MIN_ORDER || order > PPMD7_MAX_ORDER || mem < PPMD7_MIN_MEM_SIZE ||
		    mem > PPMD7_MAX_MEM_SIZE)
			return AR_E_METHOD;
		z->ppmd = ar_alloc(sizeof(CPpmd7));
		if (!z->ppmd)
			return AR_E_NOMEM;
		Ppmd7_Construct(z->ppmd);
		if (!Ppmd7_Alloc(z->ppmd, mem, &z->alloc)) {
			ar_mfree(z->ppmd);
			z->ppmd = 0;
			return AR_E_NOMEM;
		}
		z->kind = K_PPMD;
		Ppmd7_Init(z->ppmd, order);
		z->bin.vt.Read = z_byte;
		z->bin.z = z;
		z->bin_eof = 0;
		z->ppmd->rc.dec.Stream = &z->bin.vt;
		if (!Ppmd7z_RangeDec_Init(&z->ppmd->rc.dec) || z->bin_eof)
			return AR_E_CORRUPT;
		return 0;
	}
	default:
		return AR_E_METHOD;
	}
	/* LZMA, LZMA2 : un dictionnaire, pas plus grand que le bloc */
	if (dsz > z->funpack)
		dsz = z->funpack;
	if (dsz < 4096)
		dsz = 4096;
	if (dsz != (size_t)dsz)
		return AR_E_NOMEM;
	z->dic = ar_alloc(dsz);
	if (!z->dic)
		return AR_E_NOMEM;
	if (z->kind == K_LZMA) {
		z->lz.dic = z->dic;
		z->lz.dicBufSize = (SizeT)dsz;
		LzmaDec_Init(&z->lz);
	} else {
		z->lz2.decoder.dic = z->dic;
		z->lz2.decoder.dicBufSize = (SizeT)dsz;
		Lzma2Dec_Init(&z->lz2);
	}
	return 0;
}

/* la méthode : jusqu'à want octets (want > 0) dans dst -> octets (> 0), erreur */
static long z_produce(struct z7 *z, u8 *dst, u64 want)
{
	if (z->kind == K_WHOLE) {
		ar_memcpy(dst, z->whole + z->mout, want);
		return (long)want;
	}
	if (z->kind == K_PPMD) {
		for (u64 i = 0; i < want; i++) {
			int s = Ppmd7z_DecodeSymbol(z->ppmd);
			if (s < 0 || z->bin_eof)
				return AR_E_CORRUPT;
			dst[i] = (u8)s;
		}
		return (long)want;
	}
	for (;;) {
		if (z->ipos == z->iend) {
			long r = z_refill(z);
			if (r)
				return r;
		}
		if (z->kind == K_COPY) {
			u64 n = z->iend - z->ipos;
			if (n > want)
				n = want;
			ar_memcpy(dst, z->ib + z->ipos, n);
			z->ipos += n;
			return (long)n;
		}
		SizeT outl = (SizeT)want, inl = (SizeT)(z->iend - z->ipos);
		ELzmaStatus st;
		SRes res;
		if (z->kind == K_LZMA)
			res = LzmaDec_DecodeToBuf(&z->lz, dst, &outl, z->ib + z->ipos, &inl, LZMA_FINISH_ANY, &st);
		else
			res = Lzma2Dec_DecodeToBuf(&z->lz2, dst, &outl, z->ib + z->ipos, &inl, LZMA_FINISH_ANY, &st);
		z->ipos += inl;
		if (res != SZ_OK)
			return AR_E_CORRUPT;
		if (outl)
			return (long)outl;
		/* rien de produit : fini trop tôt, ou plus rien ne bouge */
		if (st == LZMA_STATUS_FINISHED_WITH_MARK || (!inl && (z->ipos < z->iend || !z->pleft)))
			return AR_E_CORRUPT;
	}
}

/* -> octets prêts à ob + ooff (0 : fin du bloc), erreur */
static long z_pull(struct z7 *z)
{
	if (z->ooff < z->conv)
		return (long)(z->conv - z->ooff);
	/* ce qui attend le filtre, au début du tampon */
	u64 tail = z->fill - z->conv;
	if (tail && z->conv)
		memmove(z->ob, z->ob + z->conv, tail);
	z->fill = tail;
	z->ooff = z->conv = 0;
	for (;;) {
		if (z->mout < z->funpack && z->fill < Z7_OBUF) {
			u64 want = Z7_OBUF - z->fill;
			if (want > z->funpack - z->mout)
				want = z->funpack - z->mout;
			long g = z_produce(z, z->ob + z->fill, want);
			if (g < 0)
				return g;
			z->fill += (u64)g;
			z->mout += (u64)g;
		}
		u64 c = z->fill;
		if (z->filt == F_X86)
			c = (u64)(z7_BranchConvSt_X86_Dec(z->ob, (SizeT)z->fill, z->pc, &z->x86) - z->ob);
		else if (z->filt == F_RISC)
			c = (u64)(z->bra(z->ob, (SizeT)z->fill, z->pc) - z->ob);
		else if (z->filt == F_DELTA)
			Delta_Decode(z->dstate, z->delta, z->ob, (SizeT)z->fill);
		z->pc += (u32)c;
		if (z->mout == z->funpack)
			c = z->fill; /* la fin du bloc reste telle quelle */
		if (c) {
			z->conv = c;
			z->done += c;
			if (z->fcrc_on) {
				z->fcrc = crc32_upd(z->fcrc, z->ob, c);
				if (z->done == z->funpack && z->fcrc != z->db.db.FolderCRCs.Vals[z->folder])
					return AR_E_CRC;
			}
			return (long)c;
		}
		if (z->mout == z->funpack)
			return 0;
	}
}

/* --- ouvrir, lire ------------------------------------------------------------------- */

/* FILETIME (100 ns depuis 1601) -> secondes UTC depuis 1970, 0 : aucune */
static u64 z_time(const CNtfsFileTime *t)
{
	u64 v = (u64)t->High << 32 | t->Low;
	const u64 epoch = 116444736000000000ULL;
	if (v < epoch)
		return 0;
	return (v - epoch) / 10000000;
}

/* UTF-16 (0 final) -> UTF-8 dans d (place : 3 octets par unité + 1) ; octets */
static u64 z_utf8(const u16 *s, u8 *d)
{
	u8 *w = d;
	for (;;) {
		u32 c = *s++;
		if (!c)
			break;
		if (c >= 0xD800 && c < 0xDC00 && *s >= 0xDC00 && *s < 0xE000) {
			c = 0x10000 + ((c - 0xD800) << 10) + (*s++ - 0xDC00);
		} else if (c >= 0xD800 && c < 0xE000) {
			c = 0xFFFD;
		}
		if (c < 0x80) {
			*w++ = (u8)c;
		} else if (c < 0x800) {
			*w++ = (u8)(0xC0 | c >> 6);
			*w++ = (u8)(0x80 | (c & 0x3F));
		} else if (c < 0x10000) {
			*w++ = (u8)(0xE0 | c >> 12);
			*w++ = (u8)(0x80 | (c >> 6 & 0x3F));
			*w++ = (u8)(0x80 | (c & 0x3F));
		} else {
			*w++ = (u8)(0xF0 | c >> 18);
			*w++ = (u8)(0x80 | (c >> 12 & 0x3F));
			*w++ = (u8)(0x80 | (c >> 6 & 0x3F));
			*w++ = (u8)(0x80 | (c & 0x3F));
		}
	}
	*w = 0;
	return (u64)(w - d);
}

long z7_open(struct reader *a)
{
	struct z7 *z = ar_alloc(sizeof(struct z7));
	if (!z)
		return AR_E_NOMEM;
	a->z7 = z;
	z->a = a;
	z->folder = Z7_NONE;
	z->alloc.Alloc = z_alloc;
	z->alloc.Free = z_free;
	z->seek.Read = z_read;
	z->seek.Seek = z_seek;
	z->look.buf = ar_alloc(Z7_LOOK);
	z->ib = ar_alloc(Z7_IBUF);
	z->ob = ar_alloc(Z7_OBUF);
	if (!z->look.buf || !z->ib || !z->ob)
		return AR_E_NOMEM;
	z->look.bufSize = Z7_LOOK;
	z->look.realStream = &z->seek;
	LookToRead2_CreateVTable(&z->look, False);
	LookToRead2_INIT(&z->look);
	SzArEx_Init(&z->db);
	long r = z_err(SzArEx_Open(&z->db, &z->look.vt, &z->alloc, &z->alloc));
	if (r)
		return r == AR_E_METHOD ? AR_E_CRYPT : r; /* (en-tête compressé autrement : chiffré, -mhe) */

	const CSzArEx *db = &z->db;
	for (u32 i = 0; i < db->NumFiles; i++) {
		u64 l = SzArEx_GetFileNameUtf16(db, i, 0);
		if (l > z->maxname)
			z->maxname = l;
	}
	u16 *n16 = ar_alloc((z->maxname + 1) * 2);
	u8 *n8 = ar_alloc((z->maxname + 1) * 4);
	r = 0;
	if (!n16 || !n8) {
		r = AR_E_NOMEM;
		goto out;
	}
	for (u32 i = 0; i < db->NumFiles; i++) {
		struct entry *e = rd_add(a);
		if (!e) {
			r = AR_E_NOMEM;
			goto out;
		}
		n16[0] = 0;
		SzArEx_GetFileNameUtf16(db, i, n16);
		u64 l = z_utf8(n16, n8);
		int sl;
		e->name = rd_name(a, n8, l, 1, &sl);
		if (!e->name) {
			r = AR_E_NOMEM;
			goto out;
		}
		e->off = i;
		e->size = SzArEx_GetFileSize(db, i);
		if (SzArEx_IsDir(db, i) || sl)
			e->flags |= 1;
		if (SzBitWithVals_Check(&db->MTime, i))
			e->time = z_time(&db->MTime.Vals[i]);
		if (SzBitWithVals_Check(&db->CRCs, i))
			e->crc = db->CRCs.Vals[i];
		u32 fo = db->FileToFolder[i];
		if (fo != Z7_NONE) {
			CSzFolder f;
			if (!z_folder(z, fo, &f))
				e->method = f.Coders[0].MethodID;
			if (z_crypted(z, fo))
				e->flags |= 2;
			/* part du fichier dans le bloc compressé */
			const CSzAr *ar = &db->db;
			u64 fu = SzAr_GetFolderUnpackSize(ar, fo);
			u64 fp = ar->PackPositions[ar->FoStartPackStreamIndex[fo + 1]] -
				 ar->PackPositions[ar->FoStartPackStreamIndex[fo]];
			u64 sz = e->size, d = fu;
			while (sz >> 32) {
				sz >>= 1;
				d >>= 1;
			}
			while (fp >> 32) {
				fp >>= 1;
				d >>= 1;
			}
			if (d)
				e->pack = sz * fp / d;
		}
	}
out:
	ar_mfree(n16);
	ar_mfree(n8);
	return r;
}

void z7_close(struct reader *a)
{
	struct z7 *z = a->z7;
	if (!z)
		return;
	z_stop(z);
	SzArEx_Free(&z->db, &z->alloc);
	ar_mfree(z->look.buf);
	ar_mfree(z->ib);
	ar_mfree(z->ob);
	ar_mfree(z);
	a->z7 = 0;
}

/* le fichier de l'entrée e vers le puits k -> octets, erreur */
long z7_entry(struct reader *a, struct entry *e, struct sink *k)
{
	struct z7 *z = a->z7;
	const CSzArEx *db = &z->db;
	u32 i = (u32)e->off;
	u32 fo = db->FileToFolder[i];
	u64 size = e->size;
	if (fo == Z7_NONE) {
		if (size)
			return AR_E_CORRUPT;
		return 0;
	}
	if (e->flags & 2)
		return AR_E_CRYPT;
	u64 start = db->UnpackPositions[i] - db->UnpackPositions[db->FolderToFile[fo]];
	long r;
	if (z->folder != fo || z->err || z->cpos > start) {
		r = z_start(z, fo);
		if (r) {
			z_stop(z);
			return r;
		}
	}
	if (start + size > z->funpack || start + size < start)
		return AR_E_CORRUPT;
	/* jusqu'au fichier */
	while (z->cpos < start) {
		r = z_pull(z);
		if (r <= 0)
			goto fail;
		u64 n = (u64)r;
		if (n > start - z->cpos)
			n = start - z->cpos;
		z->ooff += n;
		z->cpos += n;
	}
	/* le fichier */
	u32 crc = 0;
	for (u64 left = size; left;) {
		r = z_pull(z);
		if (r <= 0)
			goto fail;
		u64 n = (u64)r;
		if (n > left)
			n = left;
		const u8 *p = z->ob + z->ooff;
		crc = crc32_upd(crc, p, n);
		z->ooff += n;
		z->cpos += n;
		left -= n;
		r = sink_write(k, p, n);
		if (r == AR_STOP)
			return (long)size;
		if (r)
			return r; /* (le bloc reste bon : l'erreur vient du puits) */
	}
	if (SzBitWithVals_Check(&db->CRCs, i) && crc != db->CRCs.Vals[i])
		return AR_E_CRC;
	return (long)size;
fail:
	if (!r)
		r = AR_E_CORRUPT;
	z->err = r;
	return r;
}

/* --- ZIP, méthode 14 (LZMA, APPNOTE 5.8) ---------------------------------------------- */

/* les octets compressés d'une entrée ZIP (off, pack dans la source), taille d'origine size, vers le
 * puits k ; *crc : la somme de ce qui est sorti -> octets, erreur. Devant le flux LZMA : version (2
 * octets), taille des propriétés (2, ici 5), propriétés ; le drapeau 1 de l'entrée dit qu'une marque de
 * fin le termine, sinon la taille le borne. */
long zip_lzma(struct reader *a, u64 off, u64 pack, u64 size, struct sink *k, u32 *crc)
{
	u8 h[9];
	*crc = 0;
	if (pack < 9)
		return AR_E_CORRUPT;
	long r = src_read(a, off, h, 9);
	if (r)
		return r;
	if (h[2] != 5 || h[3])
		return AR_E_METHOD;
	CLzmaProps lp;
	if (LzmaProps_Decode(&lp, h + 4, 5) != SZ_OK)
		return AR_E_METHOD;
	off += 9;
	pack -= 9;
	ISzAlloc al;
	al.Alloc = z_alloc;
	al.Free = z_free;
	CLzmaDec lz;
	LzmaDec_CONSTRUCT(&lz)
	if (LzmaDec_AllocateProbs(&lz, h + 4, 5, &al) != SZ_OK)
		return AR_E_NOMEM;
	u64 dsz = lp.dicSize; /* (pas plus grand que l'entrée) */
	if (dsz > size)
		dsz = size;
	if (dsz < 4096)
		dsz = 4096;
	u8 *dic = dsz == (size_t)dsz ? ar_alloc(dsz) : 0;
	u8 *ib = ar_alloc(Z7_IBUF);
	u8 *ob = ar_alloc(Z7_OBUF);
	if (!dic || !ib || !ob) {
		r = AR_E_NOMEM;
		goto out;
	}
	lz.dic = dic;
	lz.dicBufSize = (SizeT)dsz;
	LzmaDec_Init(&lz);
	u64 ipos = 0, iend = 0, done = 0;
	int marked = 0;
	for (;;) {
		if (ipos == iend && pack) {
			u64 n = pack < Z7_IBUF ? pack : Z7_IBUF;
			r = src_read(a, off, ib, n);
			if (r)
				goto out;
			off += n;
			pack -= n;
			ipos = 0;
			iend = n;
		}
		/* une sortie de plus que prévu : la marque de fin, ou des octets en trop */
		u64 want = size - done < Z7_OBUF ? size - done + 1 : Z7_OBUF;
		SizeT outl = (SizeT)want, inl = (SizeT)(iend - ipos);
		ELzmaStatus st;
		if (LzmaDec_DecodeToBuf(&lz, ob, &outl, ib + ipos, &inl, LZMA_FINISH_ANY, &st) != SZ_OK) {
			r = AR_E_CORRUPT;
			goto out;
		}
		ipos += inl;
		if (outl > size - done) {
			r = AR_E_CORRUPT; /* plus long que la taille annoncée */
			goto out;
		}
		if (outl) {
			*crc = crc32_upd(*crc, ob, outl);
			done += outl;
			r = sink_write(k, ob, outl);
			if (r == AR_STOP) {
				r = (long)size;
				goto out;
			}
			if (r)
				goto out;
		}
		if (st == LZMA_STATUS_FINISHED_WITH_MARK) {
			marked = 1;
			break;
		}
		if (done == size && (st == LZMA_STATUS_MAYBE_FINISHED_WITHOUT_MARK || (ipos == iend && !pack)))
			break;
		if (!outl && !inl && ipos == iend && !pack) {
			r = AR_E_CORRUPT; /* tronquée */
			goto out;
		}
	}
	(void)marked;
	r = done == size ? (long)size : AR_E_CORRUPT;
out:
	LzmaDec_FreeProbs(&lz, &al);
	ar_mfree(dic);
	ar_mfree(ib);
	ar_mfree(ob);
	return r;
}
