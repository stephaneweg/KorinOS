/* vram.h - inclus par nvgpu.c après chan.h : ce que le service (svc.h) tient en mémoire pour tous ses clients.
 *	- un allocateur de plages (struct ralloc : des étendues libres triées, la première qui convient, alignée),
 *	  pour la VRAM et pour les adresses du GPU que le service réserve à ses propres objets ;
 *	- le tas de VRAM : les régions de GET_GSP_STATIC_INFO que nouveau garde (r535_gsp_get_static_info_fb : ni
 *	  réservées ni protégées, avec compression et ISO), en pages de 4 Ko ; ce qui en sort est remis à zéro
 *	  (par le moteur de copie du service quand il est là, sinon par PRAMIN) ;
 *	- une réserve de mémoire DMA : le noyau n'a pas d'appel pour rendre la mémoire de SYS_DMA_ALLOC avant la fin du
 *	  process ; un service qui vit longtemps garde donc ce qu'il a pris et le réutilise (par taille exacte). */

/* ---- l'allocateur de plages */
struct rext {
	u64 a, s;
};

struct ralloc {
	struct rext *f; /* les étendues libres, triées par adresse, jamais contiguës */
	u32 n, cap;
	u64 total, used;
};

static int ra_grow(struct ralloc *r)
{
	if (r->n < r->cap)
		return 0;
	u32 cap = r->cap ? r->cap * 2 : 32;
	struct rext *f = realloc(r->f, cap * sizeof *f);
	if (!f)
		return -1;
	r->f = f;
	r->cap = cap;
	return 0;
}

/* rend [a, a + s) libre (fusionnée avec ses voisines) -> 0, -1 (recouvre une étendue déjà libre, ou plus de mémoire) */
static int ra_free(struct ralloc *r, u64 a, u64 s)
{
	if (!s)
		return 0;
	u32 i = 0;
	while (i < r->n && r->f[i].a < a)
		i++;
	if ((i > 0 && r->f[i - 1].a + r->f[i - 1].s > a) || (i < r->n && a + s > r->f[i].a)) {
		slog("   ANOMALIE : plage %lx + %lx rendue deux fois\n", (unsigned long)a, (unsigned long)s);
		return -1;
	}
	int left = i > 0 && r->f[i - 1].a + r->f[i - 1].s == a, right = i < r->n && a + s == r->f[i].a;
	if (left && right) {
		r->f[i - 1].s += s + r->f[i].s;
		memmove(&r->f[i], &r->f[i + 1], (r->n - i - 1) * sizeof *r->f);
		r->n--;
	} else if (left)
		r->f[i - 1].s += s;
	else if (right) {
		r->f[i].a = a;
		r->f[i].s += s;
	} else {
		if (ra_grow(r) < 0)
			return -1;
		memmove(&r->f[i + 1], &r->f[i], (r->n - i) * sizeof *r->f);
		r->f[i] = (struct rext){a, s};
		r->n++;
	}
	return 0;
}

/* une plage de plus à gérer (libre) */
static int ra_add(struct ralloc *r, u64 a, u64 s)
{
	if (ra_free(r, a, s) < 0)
		return -1;
	r->total += s;
	return 0;
}

/* s octets alignés sur align (puissance de 2) -> l'adresse, ~0 si rien ne convient */
static u64 ra_alloc(struct ralloc *r, u64 s, u64 align)
{
	if (!s || (align & (align - 1)))
		return ~0ull;
	if (!align)
		align = 1;
	for (u32 i = 0; i < r->n; i++) {
		const u64 a = GALIGN(r->f[i].a, align), end = r->f[i].a + r->f[i].s;
		if (a < r->f[i].a || a > end || end - a < s)
			continue;
		/* découpe : [f.a, a) reste libre, [a, a + s) pris, [a + s, end) reste libre */
		const u64 head = a - r->f[i].a, tail = end - (a + s);
		if (head && tail) {
			if (ra_grow(r) < 0)
				return ~0ull;
			memmove(&r->f[i + 2], &r->f[i + 1], (r->n - i - 1) * sizeof *r->f);
			r->f[i].s = head;
			r->f[i + 1] = (struct rext){a + s, tail};
			r->n++;
		} else if (head)
			r->f[i].s = head;
		else if (tail)
			r->f[i] = (struct rext){a + s, tail};
		else {
			memmove(&r->f[i], &r->f[i + 1], (r->n - i - 1) * sizeof *r->f);
			r->n--;
		}
		r->used += s;
		return a;
	}
	return ~0ull;
}

static void ra_put(struct ralloc *r, u64 a, u64 s)
{
	if (ra_free(r, a, s) == 0)
		r->used -= s;
}

static void ra_fini(struct ralloc *r)
{
	free(r->f);
	memset(r, 0, sizeof *r);
}

/* ---- le tas de VRAM */
static struct ralloc vram;
static int (*vram_zero_hook)(u64 addr, u64 size); /* le moteur de copie du service (svc.h), quand il est prêt */
static u64 vram_zeroed_ce, vram_zeroed_pramin;

/* r535_gsp_get_static_info_fb : le tas -> 0, -1 */
static int vram_init(void)
{
	memset(&vram, 0, sizeof vram);
	for (u32 i = 0; i < SI.nregions; i++) {
		const u64 base = SI.reg[i].base, end = SI.reg[i].limit + 1;
		if (SI.reg[i].reserved || SI.reg[i].protected_ || !SI.reg[i].compressed || !SI.reg[i].iso)
			continue;
		const u64 a = GALIGN(base, 0x10000), e = GALIGN_DOWN(end, 0x10000);
		if (e <= a)
			continue;
		if (ra_add(&vram, a, e - a) < 0)
			return -1;
		slog("   VRAM : région FB %u (%010lx .. %010lx) dans le tas : %lu Mo\n", i, (unsigned long)a,
		     (unsigned long)(e - 1), (unsigned long)((e - a) >> 20));
	}
	return vram.total ? 0 : -1;
}

/* la VRAM remise à zéro : le moteur de copie du service, sinon PRAMIN (~25 Mo/s) */
static int vram_zero(u64 addr, u64 size)
{
	if (vram_zero_hook && size >= 0x10000 && vram_zero_hook(addr, size) == 0) {
		vram_zeroed_ce += size;
		return 0;
	}
	for (u64 o = 0; o < size; o += 0x100000) {
		const u64 n = size - o < 0x100000 ? size - o : 0x100000;
		vram_fill(addr + o, (u32)n, 0);
	}
	vram_zeroed_pramin += size;
	return 0;
}

/* size octets de VRAM alignés sur align (au moins 4 Ko), à zéro si zero -> l'adresse, ~0 */
static u64 vram_get(u64 size, u64 align, int zero)
{
	size = GALIGN(size, 0x1000);
	if (align < 0x1000)
		align = 0x1000;
	const u64 a = ra_alloc(&vram, size, align);
	if (a == ~0ull) {
		slog("   VRAM : %lu Ko alignés sur %lu Ko refusés (%lu Mo pris sur %lu)\n", (unsigned long)(size >> 10),
		     (unsigned long)(align >> 10), (unsigned long)(vram.used >> 20), (unsigned long)(vram.total >> 20));
		return ~0ull;
	}
	if (zero)
		vram_zero(a, size);
	return a;
}

static void vram_put(u64 addr, u64 size)
{
	if (addr != ~0ull && size)
		ra_put(&vram, addr, GALIGN(size, 0x1000));
}

/* ---- la réserve de mémoire DMA (par taille exacte ; remise à zéro quand elle ressert) */
#define DPOOL_MAX 128
static struct gmem dpool[DPOOL_MAX];
static u32 ndpool;

static int dma_get(struct gmem *m, u64 size, const char *what)
{
	for (u32 i = 0; i < ndpool; i++)
		if (dpool[i].size == size) {
			*m = dpool[i];
			dpool[i] = dpool[--ndpool];
			memset(m->data, 0, size);
			return 0;
		}
	return gmem_ctor(m, size, what);
}

/* (le GPU ne doit plus s'en servir : canal libéré chez RM, projections retirées) */
static void dma_put(struct gmem *m)
{
	if (!m->data)
		return;
	if (ndpool < DPOOL_MAX)
		dpool[ndpool++] = *m;
	else
		slog("   réserve DMA pleine : %lu octets à %010lx gardés sans usage jusqu'à la fin du service\n",
		     (unsigned long)m->size, (unsigned long)m->addr);
	memset(m, 0, sizeof *m);
}
