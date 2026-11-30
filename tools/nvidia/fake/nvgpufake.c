/* nvgpufake : un faux service « nvgpu » pour essayer le client (le backend nvkmd_korin de NVK, ou « nvgpu test »)
 * sans la NVIDIA : sous QEMU, ou sur un PC sans le GPU. docs/etude/NVIDIA-T1200.md, étape 5.
 *
 *	nvgpufake [-d ms] [-g entrées] [-r] [commande arguments...]
 *
 * Il s'inscrit comme service « nvgpu » du compte (SVC_REGISTER sans droits : seuls les process du même compte le
 * trouvent ; refusé si le vrai service a tourné depuis le démarrage), lance la commande (posix_spawn), la sert
 * jusqu'à sa fin, puis dit ce qu'il a vu et rend le code de la commande (1 s'il a vu une faute). Sans commande :
 * il sert jusqu'à NVG_OP_STOP.
 *
 * Il répond au protocole de nvgpu_proto.h avec les mêmes vérifications que le vrai service (svc.h) : morceaux
 * (BUF_MAP), appareils et leurs tables de pages (ici une liste de liaisons adresse du GPU -> mémoire), VRAM (de
 * la RAM du faux service, invisible du client comme la vraie), contextes, lots (NVG_EXEC_MORE), barrières, attentes
 * différées (NVG_OP_WAIT, CTX_DESTROY), GPFIFO pleine (E_AGAIN, -g), et un « GPU » qui lit vraiment les commandes,
 * en ordre, par contexte, -d ms après leur soumission (2 par défaut ; -r : les contextes pris du dernier au premier,
 * pour qu'une attente entre deux canaux bloque vraiment) :
 *   - l'hôte : SET_OBJECT (un sous-canal non lié qui reçoit une méthode de classe est une faute), les sémaphores
 *     (RELEASE 32/64 bits, horodaté ; ACQUIRE, ACQ_STRICT_GEQ, ACQ_CIRC_GEQ : le contexte attend vraiment) ;
 *   - la copie (TURING_DMA_COPY_A) : LAUNCH_DMA en « pitch », lignes multiples, remap (constantes, composantes),
 *     son sémaphore ;
 *   - l'écriture en ligne (M2MF, et les mêmes méthodes de la 3D et du calcul) en « pitch » ;
 *   - les sémaphores de rapport de la 3D et du calcul (RELEASE).
 * Le reste (les shaders : calcul, dessin, 2D) n'est pas exécuté, seulement compté. Toute adresse lue ou écrite
 * doit être liée : sinon, comme une faute de la MMU, le contexte est perdu (NVG_LOST_MMU) et la faute dite. */
#include <errno.h>
#include <pthread.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <armpi/syscall.h>
#include "nvgpu_proto.h"

#define SYS_BUF_MAP 0x03
#define SYS_BUF_INFO 0x0D
#define SYS_GETPID 0x11
#define SYS_SVC_REGISTER 0x30
#define SYS_SVC_NEXT 0x33
#define SYS_SVC_REPLY 0x34
#define BUF_VA_BASE 0x6800000000ull
#define BUF_SLOT (64ull << 20)
#define E_PERM (-1)
#define E_IO (-5)
#define E_AGAIN (-11)
#define E_NOMEM (-12)
#define E_BUSY (-16)
#define E_EXIST (-17)
#define E_INVAL (-22)
#define E_TIMEDOUT (-110)
#define DEFER 1

#define CHUNK_MAX 64 /* par client, comme le service */
#define DEV_MAX 32
#define CTX_MAX 64
#define CTX_PER_DEV 16
#define MEM_MAX 4096
#define DEFER_MAX 128
#define HEAP_BYTES (3900ull << 20)
/* les classes du TU117 (celles que donne le vrai service) */
#define TURING_DMA_COPY_A 0xc5b5
#define FERMI_TWOD_A 0x902d
#define TURING_A 0xc597
#define KEPLER_INLINE_TO_MEMORY_B 0xa140
#define TURING_COMPUTE_A 0xc5c0
#define TURING_CHANNEL_GPFIFO_A 0xc46f

extern char **environ;

typedef uint64_t u64;
typedef uint32_t u32;
typedef uint8_t u8;
typedef uint16_t u16;

static pthread_mutex_t L = PTHREAD_MUTEX_INITIALIZER;
static long chan;
static int stop, delay_ms = 2, gp_entries = 1024, reverse;

static struct {
	u64 lots, entries, words, copies, copy_bytes, remaps, sems, acq, acq_waits, i2m_bytes, reports, dispatches,
		draws, unsupported, faults, unbound, binds, vram_allocs, chunks, full;
} st;

static long now_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}

static u64 now_ns(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (u64)t.tv_sec * 1000000000ull + (u64)t.tv_nsec;
}

/* ---- l'état */
struct chunk {
	int used, pid;
	long buf;
	u8 *cpu;
	u64 bytes;
};
static struct chunk chunks[CHUNK_MAX * 4];

enum { M_GART = 1, M_VRAM = 2 };
struct map {
	u64 va, bytes;
	u8 *host;
	int kind;
	u32 pte;
};

struct dev {
	int used, pid;
	u16 gen;
	struct map *m;
	int n, cap, nctx;
};
static struct dev devs[DEV_MAX];

struct vmem {
	int used, pid, dev;
	u16 gen;
	u8 *p;
	u64 size;
	int dead; /* rendue, en attente des lots */
};
static struct vmem vmems[MEM_MAX];
static u64 vram_used;

struct lot {
	struct nvg_exec *e;
	u32 n;
	u64 value;
	long t_ready;
};

struct ctx {
	int used, pid, dev;
	u16 gen;
	u32 eng, chid;
	volatile struct nvg_fence *fence;
	long fence_buf;
	struct lot *lots;
	u32 head, nlots, caplots;
	struct nvg_exec *open;
	u32 nopen, capopen;
	u64 submitted, completed;
	u32 lost;
	/* la lecture des commandes */
	u32 ent, dw;
	u32 h_mthd, h_subc, h_left, h_op;
	u32 cls[8];
	u32 reg[8][0x800 / 4];
	u32 rs[8][3];
	u64 i2m_dst;
	u32 i2m_len, i2m_lines, i2m_pitch, i2m_pos, i2m_total;
	int i2m_on, i2m_skip;
	long blocked_since;
	const char *why;
};
static struct ctx ctxs[CTX_MAX];

struct defer {
	int used, kind; /* 1 : WAIT ; 2 : CTX_DESTROY */
	long req;
	int ci;
	u16 gen;
	u64 value;
	long deadline;
};
static struct defer defers[DEFER_MAX];

static u32 handle_of(int i, u16 gen) { return (u32)gen << 16 | (u32)i; }

static struct dev *dev_get(u64 h, int pid, int *idx)
{
	const u32 i = (u32)(h & 0xffff);
	if (h >> 32 || i >= DEV_MAX || !devs[i].used || devs[i].gen != (u16)(h >> 16) || devs[i].pid != pid)
		return NULL;
	if (idx)
		*idx = (int)i;
	return &devs[i];
}

static struct ctx *ctx_get(u64 h, int pid)
{
	const u32 i = (u32)(h & 0xffff);
	if (h >> 32 || i >= CTX_MAX || !ctxs[i].used || ctxs[i].gen != (u16)(h >> 16) || ctxs[i].pid != pid)
		return NULL;
	return &ctxs[i];
}

static struct vmem *vmem_get(u64 h, int pid, int dev)
{
	const u32 i = (u32)(h & 0xffff);
	if (h >> 32 || i >= MEM_MAX || !vmems[i].used || vmems[i].dead || vmems[i].gen != (u16)(h >> 16) ||
	    vmems[i].pid != pid || vmems[i].dev != dev)
		return NULL;
	return &vmems[i];
}

static struct chunk *chunk_of(int pid, long buf)
{
	for (int i = 0; i < CHUNK_MAX * 4; i++)
		if (chunks[i].used && chunks[i].pid == pid && chunks[i].buf == buf)
			return &chunks[i];
	return NULL;
}

/* ---- les tables de pages : des liaisons triées, sans recouvrement */
static void map_cut(struct dev *d, u64 va, u64 n)
{
	const u64 end = va + n;
	for (int i = 0; i < d->n; i++) {
		struct map *m = &d->m[i];
		const u64 me = m->va + m->bytes;
		if (me <= va || m->va >= end)
			continue;
		if (m->va < va && me > end) { /* coupée en deux */
			if (d->n == d->cap) {
				d->cap = d->cap ? d->cap * 2 : 64;
				d->m = realloc(d->m, d->cap * sizeof(*d->m));
				m = &d->m[i];
			}
			memmove(&d->m[i + 2], &d->m[i + 1], (d->n - i - 1) * sizeof(*m));
			d->n++;
			struct map r = *m;
			r.va = end;
			r.bytes = me - end;
			r.host = m->host + (end - m->va);
			m->bytes = va - m->va;
			d->m[i + 1] = r;
			return;
		}
		if (m->va < va) {
			m->bytes = va - m->va;
		} else if (me > end) {
			m->host += end - m->va;
			m->bytes = me - end;
			m->va = end;
		} else {
			memmove(m, m + 1, (d->n - i - 1) * sizeof(*m));
			d->n--;
			i--;
		}
	}
}

static void map_add(struct dev *d, u64 va, u64 n, u8 *host, int kind, u32 pte)
{
	map_cut(d, va, n);
	if (d->n == d->cap) {
		d->cap = d->cap ? d->cap * 2 : 64;
		d->m = realloc(d->m, d->cap * sizeof(*d->m));
	}
	int i = d->n;
	while (i > 0 && d->m[i - 1].va > va)
		i--;
	memmove(&d->m[i + 1], &d->m[i], (d->n - i) * sizeof(*d->m));
	d->m[i] = (struct map){va, n, host, kind, pte};
	d->n++;
}

/* les liaisons qui mènent dans [p, p + n) (de la mémoire rendue) */
static void map_drop_host(struct dev *d, const u8 *p, u64 n)
{
	for (int i = 0; i < d->n; i++)
		if (d->m[i].host >= p && d->m[i].host < p + n) {
			memmove(&d->m[i], &d->m[i + 1], (d->n - i - 1) * sizeof(*d->m));
			d->n--;
			i--;
		}
}

static struct map *map_find(struct dev *d, u64 va)
{
	int lo = 0, hi = d->n - 1;
	while (lo <= hi) {
		const int mid = (lo + hi) / 2;
		struct map *m = &d->m[mid];
		if (va < m->va)
			hi = mid - 1;
		else if (va >= m->va + m->bytes)
			lo = mid + 1;
		else
			return m;
	}
	return NULL;
}

/* ---- la mémoire vue du GPU */
static u64 fault_va;

static int gpu_rw(struct dev *d, u64 va, void *buf, u64 n, int write)
{
	u8 *b = buf;
	while (n) {
		struct map *m = map_find(d, va);
		if (!m) {
			fault_va = va;
			return -1;
		}
		const u64 off = va - m->va, k = n < m->bytes - off ? n : m->bytes - off;
		if (write)
			memcpy(m->host + off, b, k);
		else
			memcpy(b, m->host + off, k);
		va += k;
		b += k;
		n -= k;
	}
	return 0;
}

static int gpu_copy(struct dev *d, u64 dst, u64 src, u64 n)
{
	while (n) {
		struct map *ms = map_find(d, src), *md = map_find(d, dst);
		if (!ms || !md) {
			fault_va = !ms ? src : dst;
			return -1;
		}
		u64 k = n;
		if (k > ms->bytes - (src - ms->va))
			k = ms->bytes - (src - ms->va);
		if (k > md->bytes - (dst - md->va))
			k = md->bytes - (dst - md->va);
		memmove(md->host + (dst - md->va), ms->host + (src - ms->va), k);
		src += k;
		dst += k;
		n -= k;
	}
	return 0;
}

static int gpu_w32(struct dev *d, u64 va, u32 v) { return gpu_rw(d, va, &v, 4, 1); }
static int gpu_w64(struct dev *d, u64 va, u64 v) { return gpu_rw(d, va, &v, 8, 1); }

/* ---- le « GPU » */
static void ctx_lose(struct ctx *c, u32 why, const char *what)
{
	if (c->lost)
		return;
	c->lost = why;
	c->fence->lost = why;
	if (why >> 16 == NVG_LOST_MMU)
		st.faults++;
	printf("nvgpufake : contexte %u PERDU (%s ; adresse %#llx ; lot %llu, entrée %u, mot %u)\n", c->chid, what,
	       (unsigned long long)fault_va, (unsigned long long)c->completed + 1, c->ent, c->dw);
}

static int sem_release(struct ctx *c, struct dev *d, u64 va, u64 payload, int size64, int ts)
{
	st.sems++;
	if ((size64 ? gpu_w64(d, va, payload) : gpu_w32(d, va, (u32)payload)) < 0 || (ts && gpu_w64(d, va + 8, now_ns()) < 0)) {
		ctx_lose(c, NVG_LOST_MMU << 16, "sémaphore hors des liaisons");
		return -1;
	}
	return 0;
}

static int host_method(struct ctx *c, struct dev *d, u32 subc, u32 mthd, u32 v)
{
	u32 *r = c->reg[0]; /* (les méthodes de l'hôte : un seul jeu, quel que soit le sous-canal) */
	switch (mthd) {
	case 0x0000: { /* SET_OBJECT */
		const u32 cls = v & 0xffff;
		const int ok = (cls == TURING_DMA_COPY_A && (c->eng & NVG_ENGINE_COPY)) ||
			       (cls == FERMI_TWOD_A && (c->eng & NVG_ENGINE_2D)) || (cls == TURING_A && (c->eng & NVG_ENGINE_3D)) ||
			       (cls == KEPLER_INLINE_TO_MEMORY_B && (c->eng & NVG_ENGINE_M2MF)) ||
			       (cls == TURING_COMPUTE_A && (c->eng & NVG_ENGINE_COMPUTE));
		if (!ok) {
			fault_va = cls;
			ctx_lose(c, NVG_LOST_RC << 16 | 13, "SET_OBJECT d'une classe que ce canal n'a pas");
			return -1;
		}
		c->cls[subc] = cls;
		return 0;
	}
	case 0x005c: case 0x0060: case 0x0064: case 0x0068:
		r[mthd / 4] = v;
		return 0;
	case 0x006c: { /* SEM_EXECUTE */
		const u64 va = (u64)(r[0x60 / 4] & 0xff) << 32 | (r[0x5c / 4] & ~3u);
		const u64 pay = (u64)r[0x68 / 4] << 32 | r[0x64 / 4];
		const int s64 = (v >> 24) & 1, op = v & 7;
		if (op == 1)
			return sem_release(c, d, va, s64 ? pay : (u32)pay, s64, (v >> 25) & 1);
		if (op == 0 || op == 2 || op == 3) {
			u64 m = 0;
			if (gpu_rw(d, va, &m, s64 ? 8 : 4, 0) < 0) {
				ctx_lose(c, NVG_LOST_MMU << 16, "attente sur un sémaphore hors des liaisons");
				return -1;
			}
			const u64 want = s64 ? pay : (u32)pay;
			const int ok = op == 0 ? m == want : op == 2 ? m >= want : (int32_t)((u32)m - (u32)want) >= 0;
			if (!ok)
				return 1; /* (bloqué : la même méthode au tour suivant) */
			st.acq++;
			return 0;
		}
		st.unsupported++;
		return 0;
	}
	default:
		return 0; /* (MEM_OP, WFI, NON_STALL_INTERRUPT... : rien à faire ici) */
	}
}

static int ce_launch(struct ctx *c, struct dev *d, u32 subc, u32 v)
{
	const u32 *r = c->reg[subc];
	const u32 xfer = v & 3, sem = (v >> 3) & 3;
	if (xfer) {
		const int src_pitch = (v >> 7) & 1, dst_pitch = (v >> 8) & 1, multi = (v >> 9) & 1, remap = (v >> 10) & 1;
		const int phys = (v >> 12) & 3;
		const u64 src = (u64)(r[0x400 / 4] & 0x1ffff) << 32 | r[0x404 / 4];
		const u64 dst = (u64)(r[0x408 / 4] & 0x1ffff) << 32 | r[0x40c / 4];
		const u64 pin = r[0x410 / 4], pout = r[0x414 / 4], len = r[0x418 / 4], lines = multi ? r[0x41c / 4] : 1;
		if (!src_pitch || !dst_pitch || phys) {
			st.unsupported++; /* (pavé « block linear », ou adresses physiques : pas ici) */
		} else if (!remap) {
			for (u64 l = 0; l < lines; l++)
				if (gpu_copy(d, dst + l * pout, src + l * pin, len) < 0) {
					ctx_lose(c, NVG_LOST_MMU << 16, "copie hors des liaisons");
					return -1;
				}
			st.copies++;
			st.copy_bytes += len * lines;
		} else {
			const u32 rc = r[0x708 / 4], cs = ((rc >> 16) & 3) + 1, ns = ((rc >> 20) & 3) + 1, nd = ((rc >> 24) & 3) + 1;
			const u32 ca = r[0x700 / 4], cb = r[0x704 / 4];
			for (u64 l = 0; l < lines; l++)
				for (u64 e = 0; e < len; e++) {
					u8 sv[16] = {0}, dv[16];
					int need_src = 0;
					for (u32 i = 0; i < nd; i++)
						need_src |= ((rc >> (4 * i)) & 7) < 4;
					if (need_src && gpu_rw(d, src + l * pin + e * cs * ns, sv, cs * ns, 0) < 0)
						goto fault;
					for (u32 i = 0; i < nd; i++) {
						const u32 sel = (rc >> (4 * i)) & 7;
						if (sel == 6)
							continue;
						const u8 *from = sel < 4 ? sv + sel * cs : sel == 4 ? (const u8 *)&ca : (const u8 *)&cb;
						memcpy(dv, from, cs);
						if (gpu_rw(d, dst + l * pout + e * cs * nd + i * cs, dv, cs, 1) < 0)
							goto fault;
					}
				}
			st.remaps++;
			st.copy_bytes += len * lines * cs * nd;
		}
	}
	if (sem) {
		const u64 va = (u64)(r[0x240 / 4] & 0x1ffff) << 32 | r[0x244 / 4];
		if ((v >> 19) & 1)
			st.unsupported++; /* (réduction : pas ici) */
		if (sem == 1)
			return sem_release(c, d, va, r[0x248 / 4], 0, 0);
		if (sem == 2)
			return sem_release(c, d, va, r[0x248 / 4], 0, 1);
		st.unsupported++;
	}
	return 0;
fault:
	ctx_lose(c, NVG_LOST_MMU << 16, "copie (remap) hors des liaisons");
	return -1;
}

static int class_method(struct ctx *c, struct dev *d, u32 subc, u32 mthd, u32 v)
{
	const u32 cls = c->cls[subc];
	if (!cls) {
		st.unbound++;
		fault_va = (u64)subc << 16 | mthd;
		ctx_lose(c, NVG_LOST_RC << 16 | 0x45, "méthode d'un sous-canal non lié (SET_OBJECT manquant)");
		return -1;
	}
	if (mthd < 0x800)
		c->reg[subc][mthd / 4] = v;
	if (cls == TURING_DMA_COPY_A) {
		if (mthd == 0x300)
			return ce_launch(c, d, subc, v);
		return 0;
	}
	const int i2m = cls == KEPLER_INLINE_TO_MEMORY_B || cls == TURING_A || cls == TURING_COMPUTE_A;
	if (i2m && mthd == 0x1b0) { /* LAUNCH_DMA de l'écriture en ligne */
		const u32 *r = c->reg[subc];
		c->i2m_dst = (u64)(r[0x188 / 4] & 0x1ffff) << 32 | r[0x18c / 4];
		c->i2m_len = r[0x180 / 4];
		c->i2m_lines = r[0x184 / 4];
		c->i2m_pitch = r[0x190 / 4];
		c->i2m_total = c->i2m_len * c->i2m_lines;
		c->i2m_pos = 0;
		c->i2m_on = 1;
		c->i2m_skip = !(v & 1); /* (pavé : les données lues, pas écrites) */
		if (c->i2m_skip || ((v >> 4) & 3) == 2)
			st.unsupported++;
		return 0;
	}
	if (i2m && mthd == 0x1b4) { /* LOAD_INLINE_DATA */
		if (!c->i2m_on)
			return 0;
		for (u32 b = 0; b < 4 && c->i2m_pos < c->i2m_total; b++, c->i2m_pos++) {
			const u32 line = c->i2m_len ? c->i2m_pos / c->i2m_len : 0, col = c->i2m_len ? c->i2m_pos % c->i2m_len : 0;
			u8 x = (u8)(v >> (8 * b));
			if (!c->i2m_skip && gpu_rw(d, c->i2m_dst + (u64)line * c->i2m_pitch + col, &x, 1, 1) < 0) {
				ctx_lose(c, NVG_LOST_MMU << 16, "écriture en ligne hors des liaisons");
				return -1;
			}
			st.i2m_bytes++;
		}
		return 0;
	}
	if ((cls == TURING_A || cls == TURING_COMPUTE_A) && mthd >= 0x1b00 && mthd <= 0x1b0c) {
		if (mthd < 0x1b0c) {
			c->rs[subc][(mthd - 0x1b00) / 4] = v;
			return 0;
		}
		const u64 va = (u64)(c->rs[subc][0] & 0xff) << 32 | c->rs[subc][1];
		if ((v & 3) != 0) {
			st.unsupported++;
			return 0;
		}
		st.reports++;
		return sem_release(c, d, va, c->rs[subc][2], 0, !((v >> 28) & 1));
	}
	if (cls == TURING_COMPUTE_A && (mthd == 0x2b4 || mthd == 0x2bc))
		st.dispatches++;
	if (cls == TURING_A && (mthd == 0x1614 || mthd == 0x1618)) /* (BEGIN/END : des dessins) */
		st.draws++;
	return 0;
}

static int method(struct ctx *c, struct dev *d, u32 subc, u32 mthd, u32 v)
{
	if (mthd < 0x100)
		return host_method(c, d, subc, mthd, v);
	return class_method(c, d, subc, mthd, v);
}

/* un mot des commandes -> 0, 1 bloqué (rien de pris), -1 perdu */
static int word(struct ctx *c, struct dev *d, u32 w)
{
	if (c->h_left == 0) {
		const u32 op = w >> 29, n = (w >> 16) & 0x1fff, subc = (w >> 13) & 7, mthd = (w & 0x1fff) << 2;
		switch (op) {
		case 1: case 3: case 5:
			c->h_op = op;
			c->h_left = n;
			c->h_subc = subc;
			c->h_mthd = mthd;
			return 0;
		case 4: /* IMMD : la donnée dans l'en-tête */
			return method(c, d, subc, mthd, n);
		case 0:
			if (w)
				st.unsupported++;
			return 0;
		default:
			st.unsupported++;
			fault_va = w;
			ctx_lose(c, NVG_LOST_RC << 16 | 0x2c, "en-tête de commande inconnu");
			return -1;
		}
	}
	const int r = method(c, d, c->h_subc, c->h_mthd, w);
	if (r)
		return r;
	c->h_left--;
	if (c->h_op == 1)
		c->h_mthd += 4;
	else if (c->h_op == 5) {
		c->h_mthd += 4;
		c->h_op = 3; /* (un seul incrément, puis la même méthode) */
	}
	return 0;
}

/* un lot -> 0 fini, 1 bloqué, -1 perdu */
static int lot_run(struct ctx *c, struct dev *d, struct lot *l)
{
	while (c->ent < l->n) {
		const struct nvg_exec *e = &l->e[c->ent];
		const u32 words = e->bytes / 4;
		while (c->dw < words) {
			u32 w;
			if (gpu_rw(d, e->va + c->dw * 4ull, &w, 4, 0) < 0) {
				ctx_lose(c, NVG_LOST_MMU << 16, "commandes hors des liaisons");
				return -1;
			}
			const int r = word(c, d, w);
			if (r)
				return r;
			c->dw++;
			st.words++;
		}
		c->ent++;
		c->dw = 0;
		st.entries++;
	}
	c->ent = c->dw = 0;
	if (c->h_left) {
		st.unsupported++;
		c->h_left = 0; /* (une méthode coupée en fin de lot : NVG_EXEC_MORE oublié) */
	}
	return 0;
}

static void lot_done(struct ctx *c)
{
	struct lot *l = &c->lots[c->head % c->caplots];
	free(l->e);
	l->e = NULL;
	c->head++;
}

static u32 lots_pending(const struct ctx *c) { return c->nlots - c->head; }

static int ctx_step(struct ctx *c, long now)
{
	int progress = 0;
	struct dev *d = &devs[c->dev];
	while (lots_pending(c)) {
		struct lot *l = &c->lots[c->head % c->caplots];
		if (c->lost) {
			lot_done(c); /* (un contexte perdu ne fait plus rien ; la barrière reste) */
			progress = 1;
			continue;
		}
		if (now < l->t_ready)
			break;
		const int r = lot_run(c, d, l);
		if (r == 1) {
			if (!c->blocked_since)
				c->blocked_since = now;
			if (now - c->blocked_since > 10000) {
				fault_va = 0;
				ctx_lose(c, NVG_LOST_TIMEOUT << 16 | 10, "un lot attend un sémaphore depuis 10 s");
			}
			break;
		}
		if (c->blocked_since) {
			st.acq_waits++;
			c->blocked_since = 0;
		}
		progress = 1;
		if (r == 0) {
			c->completed = l->value;
			__sync_synchronize();
			c->fence->value = l->value;
			st.lots++;
		}
		lot_done(c);
	}
	return progress;
}

static void reply(long req, long res, u64 a, u64 b, u64 c)
{
	u64 m[64];
	memset(m, 0, 48);
	m[0] = (u64)res;
	m[1] = a;
	m[2] = b;
	m[3] = c;
	armpi_syscall(SYS_SVC_REPLY, req, (long)m, 0, 0, 0, 0);
}

static void ctx_free(int ci)
{
	struct ctx *c = &ctxs[ci];
	while (lots_pending(c))
		lot_done(c);
	free(c->lots);
	free(c->open);
	devs[c->dev].nctx--;
	const u16 gen = c->gen;
	memset(c, 0, sizeof *c);
	c->gen = gen;
}

static int dev_idle(int di)
{
	for (int i = 0; i < CTX_MAX; i++)
		if (ctxs[i].used && ctxs[i].dev == di && !ctxs[i].lost && lots_pending(&ctxs[i]))
			return 0;
	return 1;
}

static void defers_run(long now)
{
	for (int i = 0; i < DEFER_MAX; i++) {
		struct defer *f = &defers[i];
		if (!f->used)
			continue;
		struct ctx *c = &ctxs[f->ci];
		const int gone = !c->used || c->gen != f->gen;
		if (f->kind == 1) {
			if (gone)
				reply(f->req, E_IO, 0, 0, 0);
			else if (c->completed >= f->value)
				reply(f->req, 0, 0, 0, 0);
			else if (c->lost)
				reply(f->req, E_IO, 0, c->lost, 0);
			else if (now > f->deadline)
				reply(f->req, E_TIMEDOUT, 0, 0, 0);
			else
				continue;
		} else {
			if (!gone && !c->lost && lots_pending(c) && now <= f->deadline)
				continue;
			if (!gone)
				ctx_free(f->ci);
			reply(f->req, 0, 0, 0, 0);
		}
		f->used = 0;
	}
	for (int i = 0; i < MEM_MAX; i++)
		if (vmems[i].used && vmems[i].dead && dev_idle(vmems[i].dev)) {
			free(vmems[i].p);
			vram_used -= vmems[i].size;
			vmems[i].used = 0;
		}
}

static void *gpu_thread(void *arg)
{
	(void)arg;
	while (!stop) {
		pthread_mutex_lock(&L);
		const long now = now_ms();
		int progress = 0;
		for (int k = 0; k < CTX_MAX; k++) {
			const int i = reverse ? CTX_MAX - 1 - k : k;
			if (ctxs[i].used)
				progress |= ctx_step(&ctxs[i], now);
		}
		defers_run(now);
		pthread_mutex_unlock(&L);
		if (!progress) {
			struct timespec t = {0, 200000};
			nanosleep(&t, NULL);
		}
	}
	return NULL;
}

static int defer_add(int kind, long req, int ci, u64 value, long ms)
{
	for (int i = 0; i < DEFER_MAX; i++)
		if (!defers[i].used) {
			defers[i] = (struct defer){1, kind, req, ci, ctxs[ci].gen, value, now_ms() + ms};
			return 0;
		}
	return -1;
}

static u32 gp_used(const struct ctx *c)
{
	u32 n = c->nopen;
	for (u32 i = c->head; i < c->nlots; i++)
		n += c->lots[i % c->caplots].n + 1;
	return n;
}

#define MSG32(m, off) (*(u32 *)((u8 *)(m) + (off)))

static long handle(long req, u64 *m)
{
	const int pid = (int)MSG32(m, 44);
	const u64 op = m[0], a = m[1], b = m[2], c = m[3], dd = m[4];
	u8 *data = (u8 *)m + NVG_MSG_DATA;
	MSG32(m, 40) = 0;
	switch (op) {
	case NVG_OP_INFO: {
		struct nvg_info *in = (struct nvg_info *)data;
		memset(in, 0, sizeof *in);
		in->version = NVG_VERSION;
		in->state = 1;
		in->pid = (u32)armpi_syscall(SYS_GETPID, 0, 0, 0, 0, 0, 0);
		in->pci_addr = 0x100;
		in->vendor = 0x10de;
		in->device = 0x1fbc;
		in->revision = 0xa1;
		in->boot0 = 0x167000a1;
		in->chipset = 0x167;
		in->sm = 75;
		in->gpc_count = 2;
		in->tpc_count = 8;
		in->mp_per_tpc = 2;
		in->max_warps_per_mp = 32;
		in->cls_copy = TURING_DMA_COPY_A;
		in->cls_2d = FERMI_TWOD_A;
		in->cls_3d = TURING_A;
		in->cls_m2mf = KEPLER_INLINE_TO_MEMORY_B;
		in->cls_compute = TURING_COMPUTE_A;
		in->cls_gpfifo = TURING_CHANNEL_GPFIFO_A;
		in->bind_align = 0x1000;
		in->l2_kb = 1024;
		in->fb_bus_width = 128;
		in->vram_size = HEAP_BYTES;
		in->vram_total = 4096ull << 20;
		in->bar_size = 0;
		in->va_start = NVG_VA_START;
		in->va_end = NVG_VA_END;
		snprintf(in->name, sizeof in->name, "NVIDIA T1200 Laptop GPU (faux service)");
		MSG32(m, 40) = sizeof *in;
		return 0;
	}
	case NVG_OP_VRAM_USED: {
		u64 mine = 0;
		for (int i = 0; i < MEM_MAX; i++)
			if (vmems[i].used && vmems[i].pid == pid)
				mine += vmems[i].size;
		m[1] = vram_used;
		m[2] = HEAP_BYTES;
		m[3] = mine;
		return 0;
	}
	case NVG_OP_TIMESTAMP:
		m[1] = now_ns();
		return 0;
	case NVG_OP_STATUS:
		snprintf((char *)data, NVG_DATA_MAX, "faux service nvgpu : %llu lots, %llu copies\n",
			 (unsigned long long)st.lots, (unsigned long long)st.copies);
		MSG32(m, 40) = (u32)strlen((char *)data);
		return 0;
	case NVG_OP_STOP:
		stop = 1;
		return 0;
	case NVG_OP_DEV_CREATE:
		for (int i = 0; i < DEV_MAX; i++)
			if (!devs[i].used) {
				const u16 gen = (u16)(devs[i].gen + 1 ? devs[i].gen + 1 : 1);
				memset(&devs[i], 0, sizeof devs[i]);
				devs[i].used = 1;
				devs[i].gen = gen;
				devs[i].pid = pid;
				m[1] = handle_of(i, gen);
				return 0;
			}
		return E_NOMEM;
	case NVG_OP_DEV_DESTROY: {
		int di;
		struct dev *d = dev_get(a, pid, &di);
		if (!d)
			return E_INVAL;
		if (d->nctx)
			return E_BUSY;
		for (int i = 0; i < MEM_MAX; i++)
			if (vmems[i].used && vmems[i].dev == di && !vmems[i].dead) {
				free(vmems[i].p);
				vram_used -= vmems[i].size;
				vmems[i].used = 0;
			}
		free(d->m);
		d->m = NULL;
		d->used = 0;
		return 0;
	}
	case NVG_OP_CHUNK: {
		int n = 0, slot = -1;
		for (int i = 0; i < CHUNK_MAX * 4; i++) {
			n += chunks[i].used && chunks[i].pid == pid;
			if (!chunks[i].used && slot < 0)
				slot = i;
		}
		if (chunk_of(pid, (long)a))
			return E_EXIST;
		if (n >= CHUNK_MAX || slot < 0)
			return E_NOMEM;
		u64 bi[4];
		if (armpi_syscall(SYS_BUF_INFO, (long)a, (long)bi, 0, 0, 0, 0) < 0 || (int)bi[2] != pid || !bi[1])
			return E_PERM;
		long va = armpi_syscall(SYS_BUF_MAP, (long)a, 0, 0, 0, 0, 0);
		if (va < 0)
			return va;
		if (va == 1) /* (déjà projeté ici) */
			va = (long)(BUF_VA_BASE + a * BUF_SLOT);
		chunks[slot] = (struct chunk){1, pid, (long)a, (u8 *)va, bi[1]};
		st.chunks++;
		m[2] = bi[1];
		return 0;
	}
	case NVG_OP_CHUNK_FREE: {
		struct chunk *k = chunk_of(pid, (long)a);
		if (!k)
			return E_INVAL;
		for (int i = 0; i < CTX_MAX; i++)
			if (ctxs[i].used && ctxs[i].pid == pid &&
			    (ctxs[i].fence_buf == k->buf || (lots_pending(&ctxs[i]) && !ctxs[i].lost)))
				return E_BUSY;
		for (int i = 0; i < DEV_MAX; i++)
			if (devs[i].used && devs[i].pid == pid)
				map_drop_host(&devs[i], k->cpu, k->bytes);
		/* (le faux service garde la projection : le client a la même, dans le même espace s'il est lui-même) */
		k->used = 0;
		return 0;
	}
	case NVG_OP_VRAM_ALLOC: {
		int di;
		if (!dev_get(a, pid, &di))
			return E_INVAL;
		const u64 align = c ? c : 0x1000;
		if (!b || b > HEAP_BYTES || (align & (align - 1)) || align > (1ull << 30))
			return E_INVAL;
		const u64 size = (b + 0xfff) & ~0xfffull;
		if (vram_used + size > HEAP_BYTES)
			return E_NOMEM;
		for (int i = 0; i < MEM_MAX; i++)
			if (!vmems[i].used) {
				u8 *p = calloc(1, size); /* (remise à zéro, comme le service) */
				if (!p)
					return E_NOMEM;
				const u16 gen = (u16)(vmems[i].gen + 1 ? vmems[i].gen + 1 : 1);
				vmems[i] = (struct vmem){1, pid, di, gen, p, size, 0};
				vram_used += size;
				st.vram_allocs++;
				m[1] = handle_of(i, gen);
				m[2] = size;
				return 0;
			}
		return E_NOMEM;
	}
	case NVG_OP_VRAM_FREE: {
		int di;
		struct dev *d = dev_get(a, pid, &di);
		struct vmem *x = d ? vmem_get(b, pid, di) : NULL;
		if (!x)
			return E_INVAL;
		map_drop_host(d, x->p, x->size);
		x->dead = 1; /* (rendue quand les lots de l'appareil sont finis : defers_run) */
		return 0;
	}
	case NVG_OP_BIND: {
		int di;
		struct dev *d = dev_get(a, pid, &di);
		if (!d || b == 0 || b > NVG_BIND_MAX)
			return E_INVAL;
		struct nvg_bind e[NVG_BIND_MAX];
		memcpy(e, data, b * sizeof e[0]);
		u8 *host[NVG_BIND_MAX];
		for (u64 i = 0; i < b; i++) {
			const u64 va = e[i].va, n = e[i].bytes;
			if (!n || (va | n | e[i].offset) & 0xfff || va < NVG_VA_START || va > NVG_VA_END || n > NVG_VA_END - va ||
			    (e[i].flags & ~NVG_BIND_RO) || e[i].pte_kind > 0xff)
				return E_INVAL;
			if (e[i].op == NVG_BIND_VRAM) {
				struct vmem *x = vmem_get(e[i].handle, pid, di);
				if (!x || e[i].offset > x->size || n > x->size - e[i].offset)
					return E_INVAL;
				host[i] = x->p + e[i].offset;
			} else if (e[i].op == NVG_BIND_GART) {
				struct chunk *k = chunk_of(pid, (long)e[i].handle);
				if (!k || e[i].offset > k->bytes || n > k->bytes - e[i].offset || e[i].pte_kind)
					return E_INVAL;
				host[i] = k->cpu + e[i].offset;
			} else if (e[i].op != NVG_UNBIND)
				return E_INVAL;
		}
		for (u64 i = 0; i < b; i++) {
			if (e[i].op == NVG_UNBIND)
				map_cut(d, e[i].va, e[i].bytes);
			else
				map_add(d, e[i].va, e[i].bytes, host[i], e[i].op == NVG_BIND_VRAM ? M_VRAM : M_GART, e[i].pte_kind);
			st.binds++;
		}
		return 0;
	}
	case NVG_OP_CTX_CREATE: {
		int di;
		struct dev *d = dev_get(a, pid, &di);
		if (!d)
			return E_INVAL;
		const u32 eng = (u32)b;
		struct chunk *k = chunk_of(pid, (long)c);
		if (!eng || (eng & ~NVG_ENGINE_ALL) || b >> 32 || !k || (dd & 15) || dd + 16 > k->bytes)
			return E_INVAL;
		if (d->nctx >= CTX_PER_DEV)
			return E_NOMEM;
		for (int i = 0; i < CTX_MAX; i++)
			if (!ctxs[i].used) {
				struct ctx *x = &ctxs[i];
				const u16 gen = (u16)(x->gen + 1 ? x->gen + 1 : 1);
				memset(x, 0, sizeof *x);
				x->used = 1;
				x->gen = gen;
				x->pid = pid;
				x->dev = di;
				x->eng = eng;
				x->chid = (u32)i + 1;
				x->fence = (volatile struct nvg_fence *)(k->cpu + dd);
				x->fence_buf = k->buf;
				x->fence->value = 0;
				x->fence->lost = 0;
				d->nctx++;
				m[1] = handle_of(i, gen);
				m[2] = eng;
				m[3] = x->chid;
				printf("nvgpufake : contexte %u (%s, moteurs %#x) pour le client %d\n", x->chid,
				       eng == NVG_ENGINE_COPY ? "copie" : "GR", eng, pid);
				return 0;
			}
		return E_NOMEM;
	}
	case NVG_OP_CTX_DESTROY: {
		struct ctx *x = ctx_get(a, pid);
		if (!x)
			return E_INVAL;
		const int ci = (int)(a & 0xffff);
		if (x->lost || !lots_pending(x)) {
			ctx_free(ci);
			return 0;
		}
		if (defer_add(2, req, ci, 0, 5000) < 0)
			return E_NOMEM;
		return DEFER;
	}
	case NVG_OP_EXEC: {
		struct ctx *x = ctx_get(a, pid);
		if (!x || b == 0 || b > NVG_EXEC_MAX || (c & ~(u64)NVG_EXEC_MORE))
			return E_INVAL;
		struct nvg_exec e[NVG_EXEC_MAX];
		memcpy(e, data, b * sizeof e[0]);
		for (u64 i = 0; i < b; i++)
			if (!e[i].bytes || (e[i].bytes & 3) || (e[i].va & 3) || e[i].bytes / 4 > 0x1fffff ||
			    e[i].va < NVG_VA_START || e[i].va >= NVG_VA_END || e[i].bytes > NVG_VA_END - e[i].va ||
			    (e[i].flags & ~NVG_PUSH_NO_PREFETCH))
				return E_INVAL;
		m[1] = 0;
		if (x->lost)
			return E_IO;
		if (gp_used(x) + b + ((c & NVG_EXEC_MORE) ? 0 : 1) > (u32)gp_entries - 1) {
			st.full++;
			return E_AGAIN;
		}
		if (x->nopen + b > x->capopen) {
			x->capopen = (x->nopen + b) * 2;
			x->open = realloc(x->open, x->capopen * sizeof *x->open);
		}
		memcpy(x->open + x->nopen, e, b * sizeof e[0]);
		x->nopen += (u32)b;
		if (c & NVG_EXEC_MORE)
			return 0;
		if (lots_pending(x) + 1 > x->caplots) {
			const u32 cap = x->caplots ? x->caplots * 2 : 16;
			struct lot *nl = calloc(cap, sizeof *nl);
			for (u32 i = x->head; i < x->nlots; i++)
				nl[i % cap] = x->lots[i % x->caplots];
			free(x->lots);
			x->lots = nl;
			x->caplots = cap;
		}
		struct lot *l = &x->lots[x->nlots % x->caplots];
		l->e = x->open;
		l->n = x->nopen;
		l->value = ++x->submitted;
		l->t_ready = now_ms() + delay_ms;
		x->nlots++;
		x->open = NULL;
		x->nopen = x->capopen = 0;
		m[1] = l->value;
		return 0;
	}
	case NVG_OP_WAIT: {
		struct ctx *x = ctx_get(a, pid);
		if (!x)
			return E_INVAL;
		if (x->completed >= b)
			return 0;
		if (x->lost) {
			m[2] = x->lost;
			return E_IO;
		}
		if (b > x->submitted)
			return E_INVAL;
		const long ms = (long)(c > 20000 ? 20000 : c);
		if (ms <= 0)
			return E_TIMEDOUT;
		if (defer_add(1, req, (int)(a & 0xffff), b, ms) < 0)
			return E_NOMEM;
		return DEFER;
	}
	case NVG_OP_CTX_STATUS: {
		struct ctx *x = ctx_get(a, pid);
		if (!x)
			return E_INVAL;
		m[1] = x->completed;
		m[2] = x->submitted;
		m[3] = x->lost;
		return 0;
	}
	}
	return E_INVAL;
}

static void report(void)
{
	printf("nvgpufake : %llu lots finis (%llu entrées, %llu mots), %llu copies + %llu remplissages (%llu Ko), "
	       "%llu sémaphores écrits, %llu attentes du GPU passées (%llu ont attendu), %llu o écrits en ligne, %llu "
	       "rapports, %llu liaisons, %llu VRAM, %llu morceaux ; pas exécutés : %llu envois de calcul, %llu dessins ; "
	       "%llu méthode(s) non prise(s) en charge ; GPFIFO pleine %llu fois ; %llu faute(s), %llu sous-canal(aux) non "
	       "lié(s)\n",
	       (unsigned long long)st.lots, (unsigned long long)st.entries, (unsigned long long)st.words,
	       (unsigned long long)st.copies, (unsigned long long)st.remaps, (unsigned long long)(st.copy_bytes >> 10),
	       (unsigned long long)st.sems, (unsigned long long)st.acq, (unsigned long long)st.acq_waits,
	       (unsigned long long)st.i2m_bytes, (unsigned long long)st.reports, (unsigned long long)st.binds,
	       (unsigned long long)st.vram_allocs, (unsigned long long)st.chunks, (unsigned long long)st.dispatches,
	       (unsigned long long)st.draws, (unsigned long long)st.unsupported, (unsigned long long)st.full,
	       (unsigned long long)st.faults,
	       (unsigned long long)st.unbound);
}

int main(int argc, char **argv)
{
	int i = 1;
	for (; i < argc && argv[i][0] == '-'; i++) {
		if (!strcmp(argv[i], "-d") && i + 1 < argc)
			delay_ms = atoi(argv[++i]);
		else if (!strcmp(argv[i], "-g") && i + 1 < argc)
			gp_entries = atoi(argv[++i]);
		else if (!strcmp(argv[i], "-r"))
			reverse = 1;
		else {
			printf("usage : nvgpufake [-d ms] [-g entrées] [-r] [commande arguments...]\n");
			return 2;
		}
	}
	setvbuf(stdout, NULL, _IONBF, 0);
	chan = armpi_syscall(SYS_SVC_REGISTER, (long)NVG_SVC_NAME, 0, 0, 0, 0, 0);
	if (chan < 0) {
		printf("nvgpufake : service « nvgpu » refusé (%ld) : le vrai tourne, ou a tourné depuis le démarrage ?\n",
		       chan);
		return 1;
	}
	printf("nvgpufake : faux service « nvgpu » (lots finis %d ms après leur envoi, GPFIFO de %d entrées)\n",
	       delay_ms, gp_entries);
	pthread_t th;
	if (pthread_create(&th, NULL, gpu_thread, NULL)) {
		printf("nvgpufake : fil du GPU refusé\n");
		return 1;
	}
	pid_t child = -1;
	if (i < argc) {
		int e = posix_spawn(&child, argv[i], NULL, NULL, argv + i, environ);
		if (e) {
			printf("nvgpufake : %s ne se lance pas (%d)\n", argv[i], e);
			stop = 1;
			pthread_join(th, NULL);
			return 1;
		}
	}
	int status = 0;
	u64 m[64];
	while (!stop) {
		const long req = armpi_syscall(SYS_SVC_NEXT, chan, (long)m, 100, 0, 0, 0);
		if (req > 0 && m[0] < 0xFFF0) {
			pthread_mutex_lock(&L);
			const long r = handle(req, m);
			pthread_mutex_unlock(&L);
			if (r != DEFER) {
				m[0] = (u64)r;
				armpi_syscall(SYS_SVC_REPLY, req, (long)m, 0, 0, 0, 0);
			}
		}
		if (child > 0 && waitpid(child, &status, WNOHANG) == child)
			break;
	}
	stop = 1;
	pthread_join(th, NULL);
	report();
	const int rc = child > 0 ? (WIFEXITED(status) ? WEXITSTATUS(status) : 1) : 0;
	printf("nvgpufake : fin%s (code de la commande : %d)\n", st.faults || st.unbound ? " AVEC DES FAUTES" : "", rc);
	return st.faults || st.unbound ? 1 : rc;
}
