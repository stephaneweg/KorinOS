/* iso.c : transferts isochrones d'usbd en C (cartes son et casques USB, docs/SON.md 5.1),
 * repris d'iso.inc (xHCI, et DWC2 du Pi).
 *
 * Un tuyau isochrone (USB_OP_ISO_OPEN) a un anneau partagé avec son pilote (UI_* de
 * src/inc/usb.inc) : OUT, le pilote y écrit le PCM et usbd en fait un paquet par
 * milliseconde (octets par ms en 16.16, arrondis à la trame, au plus la taille max.) ;
 * IN, usbd y écrit ce qu'il reçoit. Chaque tuyau garde ISO_XQ TRB Isoch en file
 * (« au plus tôt » : SIA), un par ms, dans ses cases de 1 Ko de la zone du xHCI
 * (xh_iso_*) ; chaque fin rend sa case (dans l'ordre : une fin qui en saute
 * d'autres, Missed Service, les compte toutes) et la boucle d'usbd en remet.
 * DWC2 (port USB-C du Pi ; QEMU usb-audio) : un second thread d'usbd, seul maître des
 * canaux 3 (OUT) et 4 (IN), un paquet par transfert, cadencé sur l'horloge avec ISO_LEAD
 * ms d'avance, sondé toutes les ms (QEMU fait le paquet dès l'activation du canal : on
 * enchaîne alors les paquets dus) ; un OUT et un IN à la fois. Le verrou ne protège que
 * les tuyaux du DWC2 (ceux du xHCI restent à la boucle d'usbd).
 * Limites, comme l'asm : pas de retour de synchronisation (sound corrige), un
 * paquet par ms même en haute vitesse. */
#include "usbd.h"

#define UI_HEAD 0
#define UI_TAIL 8
#define UI_LOST 16    /* octets manquants (OUT) ou perdus (IN) */
#define UI_PACKETS 24 /* paquets faits */
#define UI_STATE 32   /* 1 : périphérique retiré (tuyau fermé) */
#define UI_DATA 4096
#define UI_BYTES 32768

#define ISO_XQ 12    /* TRB en file : 12 ms */
#define ISO_LEAD 4   /* ms d'avance (DWC2) */
#define ISO_SLOTS 16 /* cases de 1 Ko par tuyau (xhci.c) */
#define CC_SUCCESS 1
#define CC_SHORT 13

struct iso {
	int active, pid;
	long dev, handle; /* numéro usbd, poignée du contrôleur */
	unsigned ep, mps, frame;
	uint64_t bpms, acc; /* octets par ms (16.16), cumul */
	long buf;           /* anneau partagé : numéro, adresse */
	uint8_t *ring;
	unsigned outst, push, done;
	uint64_t trb[ISO_SLOTS]; /* adresse du TRB de chaque case en file */
	int dw;                  /* DWC2 : le reste */
	int armed;               /* un paquet en cours */
	unsigned chan;
	long t0, sent, last;     /* départ (ms), paquets envoyés ; IN : dernier paquet armé (ms) */
};

static struct iso isos[XH_ISO_MAX];

#if defined(__aarch64__)
static uint8_t *dw_dma[XH_ISO_MAX]; /* tampon DMA de chaque tuyau (gardé d'une ouverture à l'autre) */
static uint64_t dw_dma_phys[XH_ISO_MAX];
static int dw_thread_on;
static int lock;

static void lock_take(void)
{
	while (__atomic_exchange_n(&lock, 1, __ATOMIC_ACQUIRE))
		korin_sys0(SYS_YIELD);
}

static void lock_drop(void)
{
	__atomic_store_n(&lock, 0, __ATOMIC_RELEASE);
}
#else
static void lock_take(void)
{
}

static void lock_drop(void)
{
}
#endif

#define U64(r, off) (*(volatile uint64_t *)((r) + (off)))

/* octets du prochain paquet OUT (cumul arrondi à la trame, au plus la taille max.) */
static unsigned packet_bytes(struct iso *p)
{
	p->acc += p->bpms;
	uint64_t n = (p->acc >> 16) / p->frame * p->frame;
	if (n > p->mps)
		n = p->mps / p->frame * p->frame;
	p->acc -= n << 16;
	return (unsigned)n;
}

/* depuis l'anneau OUT (silence s'il manque, compté dans UI_LOST) */
static void take(struct iso *p, uint8_t *dst, unsigned n)
{
	uint8_t *r = p->ring;
	uint64_t head = __atomic_load_n((uint64_t *)(r + UI_HEAD), __ATOMIC_ACQUIRE), tail = U64(r, UI_TAIL);
	uint64_t avail = head - tail, k = avail < n ? avail : n;
	for (uint64_t i = 0; i < k; i++, tail++)
		dst[i] = r[UI_DATA + (tail & (UI_BYTES - 1))];
	if (k < n) {
		memset(dst + k, 0, n - k);
		U64(r, UI_LOST) += n - k;
	}
	__atomic_store_n((uint64_t *)(r + UI_TAIL), tail, __ATOMIC_RELEASE);
}

/* dans l'anneau IN (le reste perdu) */
static void put(struct iso *p, const uint8_t *src, unsigned n)
{
	uint8_t *r = p->ring;
	uint64_t head = U64(r, UI_HEAD), tail = __atomic_load_n((uint64_t *)(r + UI_TAIL), __ATOMIC_ACQUIRE);
	uint64_t room = UI_BYTES - (head - tail), k = room < n ? room : n;
	for (uint64_t i = 0; i < k; i++, head++)
		r[UI_DATA + (head & (UI_BYTES - 1))] = src[i];
	if (k < n)
		U64(r, UI_LOST) += n - k;
	__atomic_store_n((uint64_t *)(r + UI_HEAD), head, __ATOMIC_RELEASE);
}

/* rate : octets par ms (16.16) | octets par trame << 32 -> numéro du tuyau, *buf =
 * l'anneau (pour le pilote) */
long iso_open(int pid, long dev, long handle, unsigned ep, unsigned mps, uint64_t rate, long *buf)
{
	mps &= 0x7FF;
	if (!mps || mps > 1023)
		return E_INVAL;
	int i;
	for (i = 0; i < XH_ISO_MAX && isos[i].active; i++)
		;
	if (i == XH_ISO_MAX)
		return E_NOMEM;
	struct iso *p = &isos[i];
	int dw = 0;
#if defined(__aarch64__)
	dw = (handle & DW_HANDLE) != 0;
	if (dw) /* DWC2 : un seul OUT, un seul IN */
		for (int k = 0; k < XH_ISO_MAX; k++)
			if (isos[k].active && isos[k].dw && (isos[k].ep & 0x80) == (ep & 0x80))
				return E_BUSY;
	if (dw && !dw_dma[i]) {
		long a = korin_sys2(SYS_DMA_ALLOC, 4096, &dw_dma_phys[i]);
		if (a < 0)
			return a;
		dw_dma[i] = (uint8_t *)a;
	}
#endif
	long num = korin_sys1(SYS_BUF_CREATE, UI_DATA + UI_BYTES);
	if (num < 0)
		return num;
	long va = korin_sys1(SYS_BUF_MAP, num);
	long r = va;
	if (va >= 0) {
		memset((void *)va, 0, UI_DATA);
		r = korin_sys2(SYS_BUF_GRANT, num, pid);
	}
	if (r >= 0 && !dw)
		r = xh_iso_open(handle, (ep & 0x80) | (ep & 15), mps, i);
	if (r < 0) {
		korin_sys1(SYS_BUF_FREE, num);
		return r;
	}
	memset(p, 0, sizeof *p);
	p->pid = pid;
	p->dev = dev;
	p->handle = handle;
	p->ep = (ep & 0x80) | (ep & 15);
	p->mps = mps;
	p->bpms = (uint32_t)rate;
	p->frame = (unsigned)(rate >> 32);
	if (p->frame < 1)
		p->frame = 4;
	p->buf = num;
	p->ring = (uint8_t *)va;
	p->dw = dw;
#if defined(__aarch64__)
	p->chan = (p->ep & 0x80) ? DW_ISO_IN : DW_ISO_OUT;
	if (dw && !dw_thread_on) {
		static uint8_t stack[16384] __attribute__((aligned(16)));
		extern void dw_iso_thread(void);
		if (korin_sys3(SYS_THREAD_CREATE, dw_iso_thread, stack + sizeof stack, 0) >= 0)
			dw_thread_on = 1;
	}
#endif
	lock_take();
	p->active = 1;
	lock_drop();
	*buf = num;
	say("usbd : isochrone %d : périphérique %ld, extrémité %02x %s, %u o max., %u,%02u o/ms\n", i, dev, p->ep,
	    (p->ep & 0x80) ? "IN" : "OUT", mps, (unsigned)(p->bpms >> 16),
	    (unsigned)(((p->bpms & 0xFFFF) * 100) >> 16));
	return i;
}

static void close_entry(struct iso *p, int i)
{
	lock_take();
	int was = p->active;
	p->active = 0;
#if defined(__aarch64__)
	if (was && p->dw && p->armed) { /* DWC2 : canal arrêté */
		p->armed = 0;
		volatile uint32_t *c = dw_chan(p->chan);
		c[0] |= 3u << 30; /* CHDIS | CHENA */
	}
#endif
	lock_drop();
	if (!was)
		return;
	if (!p->dw)
		xh_iso_close(p->handle, i);
	say("usbd : isochrone %d fermé (%lu paquets, %lu octets manquants)\n", i,
	    (unsigned long)U64(p->ring, UI_PACKETS), (unsigned long)U64(p->ring, UI_LOST));
	korin_sys1(SYS_BUF_FREE, p->buf);
}

long iso_close(int pid, long pipe)
{
	if (pipe < 0 || pipe >= XH_ISO_MAX || !isos[pipe].active || isos[pipe].pid != pid)
		return E_INVAL;
	close_entry(&isos[pipe], (int)pipe);
	return 0;
}

void iso_close_pid(int pid)
{
	for (int i = 0; i < XH_ISO_MAX; i++)
		if (isos[i].active && isos[i].pid == pid)
			close_entry(&isos[i], i);
}

/* périphérique retiré : UI_STATE = 1 (le pilote voit), tuyaux fermés */
void iso_close_dev(long dev)
{
	for (int i = 0; i < XH_ISO_MAX; i++)
		if (isos[i].active && isos[i].dev == dev) {
			U64(isos[i].ring, UI_STATE) = 1;
			close_entry(&isos[i], i);
		}
}

void iso_service(void)
{
	for (int i = 0; i < XH_ISO_MAX; i++) {
		struct iso *p = &isos[i];
		if (!p->active || p->dw)
			continue;
		unsigned added = 0;
		while (p->outst < ISO_XQ) {
			unsigned k = p->push;
			unsigned len = p->mps;
			if (!(p->ep & 0x80)) {
				len = packet_bytes(p);
				take(p, xh_iso_buf(p->handle, i, k), len);
			}
			uint64_t a = xh_iso_push(p->handle, i, k, len);
			if (!a)
				break;
			p->trb[k] = a;
			p->push = (k + 1) % ISO_SLOTS;
			p->outst++;
			added++;
		}
		if (added)
			xh_iso_bell(p->handle, i);
	}
}

void usbd_iso_event(int i, uint64_t trb, unsigned code, unsigned left)
{
	if (i < 0 || i >= XH_ISO_MAX || !isos[i].active || isos[i].dw || !code)
		return;
	struct iso *p = &isos[i];
	unsigned n, k = p->done;
	for (n = 0; n < p->outst && p->trb[k] != trb; n++)
		k = (k + 1) % ISO_SLOTS;
	if (n == p->outst)
		return; /* (pas un des nôtres) */
	U64(p->ring, UI_PACKETS) += n + 1; /* (celles sautées comptent) */
	if ((p->ep & 0x80) && (code == CC_SUCCESS || code == CC_SHORT) && left < p->mps)
		put(p, xh_iso_buf(p->handle, i, k), p->mps - left);
	p->done = (k + 1) % ISO_SLOTS;
	p->outst -= n + 1;
}

#if defined(__aarch64__)
/* ---- DWC2 : le thread des canaux isochrones (toutes les ms) */

static void dw_arm(struct iso *p, int i, volatile uint32_t *c, unsigned n, int in)
{
	c[2] = 0xFFFFFFFF; /* HCINT */
	c[3] = 0x7FF;      /* HCINTMSK */
	c[1] = 0;          /* HCSPLT */
	c[5] = (uint32_t)dw_dma_phys[i] | DW_BUS;
	c[4] = n | 1u << 19; /* un paquet, DATA0 */
	uint32_t hc = dw_iso_hcchar(p->handle, p->ep, p->mps, in);
	dma_mb();
	c[0] = hc | 1u << 31; /* CHENA */
	p->armed = 1;
}

/* paquets dus d'un tuyau */
static void dw_service(struct iso *p, int i)
{
	volatile uint32_t *c = dw_chan(p->chan); /* [0] HCCHAR [1] HCSPLT [2] HCINT [3] HCINTMSK [4] HCTSIZ [5] HCDMA */
	if (!(p->ep & 0x80)) { /* --- OUT */
		for (;;) {
			if (p->armed) {
				if (!(c[2] & 2))
					return; /* paquet en cours */
				p->armed = 0;
				U64(p->ring, UI_PACKETS)++;
			}
			long now = korin_sys0(SYS_TIME_MS);
			if (!p->t0) {
				p->t0 = now;
				p->sent = 0;
			}
			long due = now - p->t0 + ISO_LEAD - p->sent;
			if (due <= 0)
				return;
			if (due >= 50) /* très en retard : on repart (un seul paquet dû) */
				p->t0 = now + ISO_LEAD - p->sent - 1;
			unsigned n = packet_bytes(p);
			take(p, dw_dma[i], n);
			dw_arm(p, i, c, n, 0);
			p->sent++; /* (QEMU : déjà fait, le suivant) */
		}
	}
	if (p->armed) { /* --- IN */
		uint32_t hcint = c[2];
		if (!(hcint & 2))
			return; /* pas encore reçu */
		p->armed = 0;
		uint32_t tsiz = c[4];
		if (dw_xfer_ok(hcint)) {
			dma_rmb();
			unsigned got = p->mps - (tsiz & 0x7FFFF);
			if (got)
				put(p, dw_dma[i], got);
			U64(p->ring, UI_PACKETS)++;
		}
	}
	long now = korin_sys0(SYS_TIME_MS); /* un paquet par ms */
	if (now == p->last)
		return;
	p->last = now;
	dw_arm(p, i, c, p->mps, 1);
}

__attribute__((noreturn)) void dw_iso_thread(void)
{
	for (;;) {
		lock_take();
		for (int i = 0; i < XH_ISO_MAX; i++)
			if (isos[i].active && isos[i].dw)
				dw_service(&isos[i], i);
		lock_drop();
		korin_sys1(SYS_SLEEP, 1);
	}
}
#endif
