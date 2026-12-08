/* dwc2_aarch64.c : le contrôleur hôte Synopsys DesignWare OTG (DWC2) d'usbd en C, repris pas à pas de
 * src/svc/usbd/dwc2.inc (docs/USB.md ; passage du Pi au C, docs/etude/NOYAU-PI-C.md § 7).
 *
 * Port USB-C du Pi 4 (0xFE980000 ; le seul contrôleur que QEMU raspi4b émule). DMA interne du cœur, tout par
 * sondage, pas d'IRQ. Canal 0 : contrôle et interruption ; 3 et 4 : isochrone (iso.c, son thread) ; 5 : bulk ;
 * 6 : lecture bulk IN sans attente. Mémoire DMA non cachée, vue par le contrôleur à l'adresse physique | 0xC0000000.
 *
 * Poignée interne : adresse | vitesse << 8 | MPS0 << 16 (vitesse : DW_SPEED_*, codage de HPRT0) ; usbd.c la voit
 * marquée de DW_HANDLE (les poignées du xHCI n'ont pas ce bit), de même pour les tuyaux d'interruption.
 *
 * Branchement à chaud : arbre des périphériques énumérés (nodes), sondé toutes les 200 ms : HPRT0 et GET_STATUS
 * des ports de chaque hub connu.
 *
 * Limite (comme l'asm) : pas de transactions SPLIT (un périphérique FS/LS derrière un hub haute vitesse ne marche
 * pas sur le matériel réel). */
#include "usbd.h"

#define DWC_PHYS 0xFE980000ull
#define DWC_SIZE 0x10000

#define GAHBCFG 0x008
#define GUSBCFG 0x00C
#define GRSTCTL 0x010
#define GRXFSIZ 0x024
#define GNPTXFSIZ 0x028
#define GSNPSID 0x040
#define HPTXFSIZ 0x100
#define HCFG 0x400
#define HFNUM 0x408
#define HPRT0 0x440
#define HCCHAR 0x500 /* canal 0 (canal n : + n * 0x20) */
#define HCSPLT 0x504
#define HCINT 0x508
#define HCINTMSK 0x50C
#define HCTSIZ 0x510
#define HCDMA 0x514
#define PCGCCTL 0xE00

#define HPRT_RST (1u << 8)
#define HPRT_PWR (1u << 12)
#define HPRT_ENA (1u << 2)
#define HPRT_W1C 0x2Eu /* CONNDET | ENA | ENACHG | OVRCURRCHG */

#define HCCHAR_CHENA (1u << 31)
#define HCCHAR_CHDIS (1u << 30)
#define HCCHAR_ODDFRM (1u << 29)
#define HCCHAR_EC1 (1u << 20) /* périodique : une transaction par trame */
#define HCCHAR_LSPD (1u << 17)
#define HCCHAR_EPIN (1u << 15)
#define EPTYPE_ISO 1
#define EPTYPE_BULK 2
#define EPTYPE_INTR 3

#define HCINT_ERRORS ((1u << 2) | (1u << 3) | (1u << 7) | (1u << 8) | (1u << 10))
#define HCINT_TIMEOUT (1u << 31) /* (pas du matériel : délai dépassé) */

#define PID_DATA1 2
#define PID_SETUP 3

#define DW_SPEED_HIGH 0
#define DW_SPEED_FULL 1
#define DW_SPEED_LOW 2

#define CHAN_CTRL 0
#define CHAN_BULK 5
#define CHAN_NB 6
#define DELAY_CTRL 500   /* ms : étape de contrôle */
#define DELAY_INTR 20    /* ms : transfert d'interruption */
#define DELAY_BULK 5000  /* ms : transfert bulk complet */

/* zone DMA (4 Ko) : SETUP, tampon de contrôle, données des tuyaux */
#define DMA_SIZE 4096
#define O_SETUP 0
#define O_BUF 512
#define BUF_MAX 512
#define O_PIPES 2048
#define PIPE_MPS 64 /* par tuyau */

#define PIPE_MAX 16
#define TOGGLE_MAX 32 /* bascules bulk : clé (adresse << 8 | extrémité), PID suivant */
#define NODE_MAX 32
#define SCAN_MS 200
#define NB_MAX 4096

#define REQ_GET_STATUS 0
#define REQ_CLEAR_FEATURE 1
#define REQ_SET_FEATURE 3
#define REQ_SET_ADDRESS 5
#define REQ_GET_DESCRIPTOR 6
#define REQ_SET_CONFIG 9
#define DT_HUB 0x29

#define SETUP(type, req, value, index, len)                                                                      \
	((uint64_t)(type) | (uint64_t)(req) << 8 | (uint64_t)(value) << 16 | (uint64_t)(index) << 32 |              \
	 (uint64_t)(len) << 48)

struct ipipe { /* tuyau d'interruption (IN) */
	int used;
	unsigned addr, ep, speed, mps, toggle, interval;
	long next; /* prochaine lecture (ms) */
};

struct toggle {
	uint32_t key; /* 0 : libre */
	uint32_t pid; /* 0 DATA0 ... (champ PID de HCTSIZ) */
};

struct node {
	uint32_t handle; /* 0 : place libre */
	unsigned parent; /* adresse du hub parent (0 : port racine) */
	unsigned port;   /* port sur le parent (1..) */
	long usbd;       /* numéro usbd (0 : hub, ou non attaché) */
	int hub;
	unsigned nports;
};

static volatile uint8_t *regs;
static uint8_t *dma;
static uint64_t dma_phys;
static uint8_t *bulk_va; /* tampon DMA des transferts bulk (64 Ko) */
static uint64_t bulk_phys;
static uint8_t *nb_va; /* lecture sans attente */
static uint64_t nb_phys;
static long next_scan;
static int connected, next_addr, toggle_turn;
static struct {
	int armed;
	uint32_t key, len;
} nb;
static struct ipipe ipipes[PIPE_MAX];
static struct toggle toggles[TOGGLE_MAX];
static struct node nodes[NODE_MAX];
static uint8_t cfgbuf[BUF_MAX];
static uint32_t fw_msg[8] __attribute__((aligned(16)));

static const uint8_t usb_speed[3] = {USB_HS, USB_FS, USB_LS}; /* DW_SPEED_* -> USB_* */
static const char *const speed_name[3] = {"haute", "pleine", "lente"};

static uint32_t rd(unsigned off)
{
	return *(volatile uint32_t *)(regs + off);
}

static void wr(unsigned off, uint32_t v)
{
	*(volatile uint32_t *)(regs + off) = v;
}

static long now_ms(void)
{
	return korin_sys0(SYS_TIME_MS);
}

static void sleep_ms(long ms)
{
	korin_sys1(SYS_SLEEP, ms);
}

static void *dma_zone(uint64_t size, uint64_t *phys)
{
	long va = korin_sys2(SYS_DMA_ALLOC, size, phys);
	return va < 0 ? 0 : (void *)va;
}

static unsigned h_addr(uint32_t h)
{
	return h & 0x7F;
}

static unsigned h_speed(uint32_t h)
{
	return (h >> 8) & 0xFF;
}

static unsigned h_mps0(uint32_t h)
{
	return (h >> 16) & 0xFFFF;
}

/* ---- pour iso.c (canaux 3 et 4, tenus par son thread) */

volatile uint32_t *dw_chan(unsigned n)
{
	return (volatile uint32_t *)(regs + HCCHAR + n * 0x20);
}

int dw_xfer_ok(uint32_t hcint)
{
	return !(hcint & HCINT_TIMEOUT) && !(hcint & HCINT_ERRORS) && (hcint & 1);
}

uint32_t dw_iso_hcchar(long handle, unsigned ep, unsigned mps, int in)
{
	uint32_t h = (uint32_t)handle;
	uint32_t c = mps | (ep & 15) << 11 | (in ? HCCHAR_EPIN : 0) | EPTYPE_ISO << 18 | HCCHAR_EC1 | h_addr(h) << 22;
	if (h_speed(h) == DW_SPEED_LOW)
		c |= HCCHAR_LSPD;
	if (!(rd(HFNUM) & 1)) /* trame paire : la suivante est impaire */
		c |= HCCHAR_ODDFRM;
	return c;
}

/* ---- transferts */

/* hcchar sans CHENA ; -> HCINT final (HCINT_TIMEOUT si délai dépassé), *tsiz : HCTSIZ final */
static uint32_t xfer(uint32_t hcchar, uint32_t hctsiz, uint64_t phys, unsigned chan, long delay, uint32_t *tsiz)
{
	unsigned c = chan * 0x20;
	wr(HCINT + c, 0xFFFFFFFF); /* tout acquitter */
	wr(HCINTMSK + c, 0x7FF);
	wr(HCSPLT + c, 0);
	wr(HCDMA + c, (uint32_t)phys | DW_BUS);
	wr(HCTSIZ + c, hctsiz);
	if (((hcchar >> 18) & 3) == EPTYPE_INTR && !(rd(HFNUM) & 1))
		hcchar |= HCCHAR_ODDFRM; /* périodique : la trame suivante */
	dma_mb();
	wr(HCCHAR + c, hcchar | HCCHAR_CHENA);
	long end = now_ms() + delay;
	uint32_t hcint;
	for (;;) {
		hcint = rd(HCINT + c);
		if (hcint & 2) /* CHHLTD : fin (succès ou erreur) */
			break;
		if (now_ms() >= end) {
			wr(HCCHAR + c, rd(HCCHAR + c) | HCCHAR_CHDIS | HCCHAR_CHENA); /* arrêt forcé */
			long e2 = now_ms() + 10;
			while (!(rd(HCINT + c) & 2) && now_ms() < e2)
				;
			hcint = rd(HCINT + c) | HCINT_TIMEOUT;
			break;
		}
		korin_sys0(SYS_YIELD);
	}
	dma_rmb();
	*tsiz = rd(HCTSIZ + c);
	return hcint;
}

/* SETUP, données dans/depuis le tampon DMA (O_BUF) -> octets transférés, -1 si erreur */
static long ctrl(uint32_t h, uint64_t setup)
{
	*(volatile uint64_t *)(dma + O_SETUP) = setup;
	uint32_t base = h_mps0(h) | h_addr(h) << 22, tsiz;
	if (h_speed(h) == DW_SPEED_LOW)
		base |= HCCHAR_LSPD;
	if (!dw_xfer_ok(xfer(base, 8 | 1u << 19 | (uint32_t)PID_SETUP << 29, dma_phys + O_SETUP, CHAN_CTRL,
			     DELAY_CTRL, &tsiz)))
		return -1;
	unsigned len = (unsigned)(setup >> 48), mps = h_mps0(h);
	long done = 0;
	int in = (setup & 0x80) != 0;
	if (len) {
		if (len > BUF_MAX || !mps)
			return -1;
		unsigned pk = (len + mps - 1) / mps;
		if (!dw_xfer_ok(xfer(base | (in ? HCCHAR_EPIN : 0), len | pk << 19 | (uint32_t)PID_DATA1 << 29,
				     dma_phys + O_BUF, CHAN_CTRL, DELAY_CTRL, &tsiz)))
			return -1;
		done = (long)len - (tsiz & 0x7FFFF);
	}
	/* STATUS : sens opposé (IN sans données), DATA1 */
	uint32_t st = (!len || !in) ? HCCHAR_EPIN : 0;
	if (!dw_xfer_ok(
		xfer(base | st, 1u << 19 | (uint32_t)PID_DATA1 << 29, dma_phys + O_BUF, CHAN_CTRL, DELAY_CTRL, &tsiz)))
		return -1;
	return done;
}

/* clé -> son entrée (créée à DATA0 au premier usage ; table pleine : une entrée reprise, en tournant) */
static struct toggle *toggle_of(uint32_t key)
{
	struct toggle *free_t = 0;
	for (int i = 0; i < TOGGLE_MAX; i++) {
		if (toggles[i].key == key)
			return &toggles[i];
		if (!toggles[i].key && !free_t)
			free_t = &toggles[i];
	}
	if (!free_t) {
		free_t = &toggles[toggle_turn];
		toggle_turn = (toggle_turn + 1) & (TOGGLE_MAX - 1);
	}
	free_t->key = key;
	free_t->pid = 0;
	return free_t;
}

/* bascules remises à DATA0 (bulk et tuyaux d'interruption) : ep (bit 7 : IN), ou -1 pour toutes */
static void toggle_reset(unsigned addr, long ep)
{
	for (int i = 0; i < TOGGLE_MAX; i++)
		if (toggles[i].key && toggles[i].key >> 8 == addr && (ep < 0 || (toggles[i].key & 0xFF) == ep))
			toggles[i].pid = 0;
	for (int i = 0; i < PIPE_MAX; i++) {
		struct ipipe *p = &ipipes[i];
		if (!p->used || p->addr != addr)
			continue;
		if (ep < 0 || ((ep & 0x80) && p->ep == (ep & 0xF)))
			p->toggle = 0;
	}
}

long dw_control(long dev, uint64_t setup, void *data, unsigned len)
{
	uint32_t h = (uint32_t)dev;
	unsigned wlen = (unsigned)(setup >> 48);
	if (wlen > BUF_MAX)
		return E_INVAL;
	if (!(setup & 0x80)) /* sortie : vers le tampon DMA */
		memcpy(dma + O_BUF, data, len < wlen ? len : wlen);
	long n = ctrl(h, setup);
	if (n < 0)
		return E_IO;
	if (setup & 0x80) /* entrée : vers l'appelant */
		memcpy(data, dma + O_BUF, (unsigned long)n < len ? (unsigned long)n : len);
	unsigned rq = setup & 0xFFFF;
	if (rq == 0x0102) { /* CLEAR_FEATURE(ENDPOINT_HALT) : DATA0 */
		if (!((setup >> 16) & 0xFFFF))
			toggle_reset(h_addr(h), (setup >> 32) & 0xFF);
	} else if (rq == 0x0900) /* SET_CONFIGURATION : toutes à DATA0 */
		toggle_reset(h_addr(h), -1);
	return n;
}

long dw_bulk_reset(long dev, unsigned ep)
{
	toggle_reset(h_addr((uint32_t)dev), ep & 0xFF);
	return 0;
}

static uint32_t bulk_hcchar(uint32_t h, unsigned ep, unsigned mps)
{
	uint32_t c = mps | (ep & 15) << 11 | ((ep & 0x80) ? HCCHAR_EPIN : 0) | EPTYPE_BULK << 18 | h_addr(h) << 22;
	if (h_speed(h) == DW_SPEED_LOW)
		c |= HCCHAR_LSPD;
	return c;
}

/* (canal 5) -> octets transférés, ou < 0 */
long dw_bulk(long dev, unsigned ep, unsigned mps, void *data, unsigned len)
{
	uint32_t h = (uint32_t)dev;
	mps &= 0x7FF;
	if (!mps || len > BULK_MAX)
		return E_INVAL;
	struct toggle *t = toggle_of(h_addr(h) << 8 | (ep & 0xFF));
	uint32_t hc = bulk_hcchar(h, ep, mps);
	int in = (ep & 0x80) != 0;
	if (!in)
		memcpy(bulk_va, data, len);
	uint64_t pos = bulk_phys;
	unsigned rest = len, done = 0, chunk = mps << 8; /* 256 paquets au plus */
	long end = now_ms() + DELAY_BULK;
	do {
		long left = end - now_ms();
		if (left <= 0)
			return E_TIMEDOUT;
		unsigned n = rest < chunk ? rest : chunk;
		unsigned prog = in ? (n + mps - 1) / mps * mps : n; /* IN : multiple du paquet maximal */
		unsigned pk = (prog + mps - 1) / mps;
		if (!pk)
			pk = 1;
		uint32_t tsiz;
		uint32_t hcint = xfer(hc, prog | pk << 19 | t->pid << 29, pos, CHAN_BULK, left, &tsiz);
		t->pid = (tsiz >> 29) & 3; /* bascule DATA0/1 suivante */
		unsigned got = prog - (tsiz & 0x7FFFF);
		if (hcint & (1u << 3))
			return E_PIPE; /* STALL */
		if (hcint & HCINT_TIMEOUT)
			return E_TIMEDOUT;
		if (!dw_xfer_ok(hcint))
			return E_IO;
		if (got > n)
			got = n;
		done += got;
		pos += got;
		rest -= got;
		if (in && got < prog)
			break; /* paquet court : fin */
	} while (rest);
	if (in)
		memcpy(data, bulk_va, done);
	return done;
}

/* ---- lecture bulk IN sans attente (usbnet) : le canal 6 reste armé (le contrôleur relance seul sur NAK) ;
 * chaque appel regarde s'il s'est arrêté. Une seule extrémité à la fois (la première qui le prend). */

/* -> octets reçus (> 0), 0 si rien encore, < 0 erreur */
long dw_bulk_nb(long dev, unsigned ep, unsigned mps, void *data, unsigned len)
{
	uint32_t h = (uint32_t)dev;
	mps &= 0x7FF;
	if (!mps || !(ep & 0x80) || !len || len > NB_MAX)
		return E_INVAL;
	if (!nb_va && !(nb_va = dma_zone(NB_MAX, &nb_phys)))
		return E_NOMEM;
	uint32_t key = h_addr(h) << 8 | (ep & 0xFF);
	struct toggle *t = toggle_of(key);
	unsigned c = CHAN_NB * 0x20;
	if (nb.armed) {
		if (nb.key != key)
			return E_BUSY;
		uint32_t hcint = rd(HCINT + c);
		if (!(hcint & 2))
			return 0; /* pas encore arrêté : rien reçu */
		uint32_t tsiz = rd(HCTSIZ + c);
		nb.armed = 0;
		t->pid = (tsiz >> 29) & 3;
		if (hcint & (1u << 3))
			return E_PIPE;
		if (!dw_xfer_ok(hcint))
			return 0; /* erreur passagère : on réarmera */
		dma_rmb();
		unsigned got = nb.len - (tsiz & 0x7FFFF);
		if (got > len)
			got = len;
		memcpy(data, nb_va, got);
		return got;
	}
	unsigned pk = (len + mps - 1) / mps;
	nb.len = pk * mps; /* multiple du paquet maximal */
	wr(HCINT + c, 0xFFFFFFFF);
	wr(HCINTMSK + c, 0x7FF);
	wr(HCSPLT + c, 0);
	wr(HCDMA + c, (uint32_t)nb_phys | DW_BUS);
	wr(HCTSIZ + c, nb.len | pk << 19 | t->pid << 29);
	nb.armed = 1;
	nb.key = key;
	dma_mb();
	wr(HCCHAR + c, bulk_hcchar(h, ep | 0x80, mps) | HCCHAR_CHENA);
	return 0;
}

/* le canal 6 est arrêté s'il est armé (son pilote s'est arrêté) */
void dw_bulk_nb_stop(long dev)
{
	(void)dev;
	if (!nb.armed)
		return;
	nb.armed = 0;
	unsigned c = CHAN_NB * 0x20;
	if (rd(HCINT + c) & 2)
		return; /* déjà arrêté */
	wr(HCCHAR + c, rd(HCCHAR + c) | HCCHAR_CHDIS | HCCHAR_CHENA);
	long end = now_ms() + 10;
	while (!(rd(HCINT + c) & 2) && now_ms() < end)
		;
}

/* ---- tuyaux d'interruption (IN) : -> DW_HANDLE | numéro */

long dw_intr_open(long dev, unsigned ep, unsigned mps, unsigned interval_ms)
{
	uint32_t h = (uint32_t)dev;
	mps &= 0x7FF;
	if (!(ep & 0x80) || !mps)
		return E_INVAL;
	if (mps > PIPE_MPS)
		mps = PIPE_MPS;
	if (!interval_ms)
		interval_ms = 1;
	for (int i = 0; i < PIPE_MAX; i++) {
		struct ipipe *p = &ipipes[i];
		if (p->used)
			continue;
		p->used = 1;
		p->addr = h_addr(h);
		p->ep = ep & 0xF;
		p->speed = h_speed(h);
		p->mps = mps;
		p->toggle = 0;
		p->interval = interval_ms;
		p->next = 0; /* première lecture : tout de suite */
		return DW_HANDLE | i;
	}
	return E_NOMEM;
}

/* non bloquant : un transfert IN (canal 0) si l'intervalle est écoulé -> octets reçus (> 0), 0 si rien,
 * < 0 erreur ; *data valide jusqu'au prochain appel */
long dw_intr_read(long pipe, const uint8_t **data)
{
	long i = pipe & ~DW_HANDLE;
	if (i < 0 || i >= PIPE_MAX || !ipipes[i].used)
		return E_INVAL;
	struct ipipe *p = &ipipes[i];
	long t = now_ms();
	if (t < p->next)
		return 0;
	p->next = t + p->interval;
	uint32_t hc = p->mps | p->ep << 11 | HCCHAR_EPIN | EPTYPE_INTR << 18 | HCCHAR_EC1 | p->addr << 22, tsiz;
	if (p->speed == DW_SPEED_LOW)
		hc |= HCCHAR_LSPD;
	uint32_t hcint = xfer(hc, p->mps | 1u << 19 | (p->toggle ? (uint32_t)PID_DATA1 << 29 : 0),
			      dma_phys + O_PIPES + i * 64, CHAN_CTRL, DELAY_INTR, &tsiz);
	if (hcint & HCINT_TIMEOUT)
		return 0; /* on réessaiera */
	if (hcint & (1u << 4))
		return 0; /* NAK : rien de nouveau */
	if (hcint & (1u << 3))
		return E_PIPE;
	if (hcint & ((1u << 2) | (1u << 8)))
		return E_IO; /* erreur AHB, babil */
	if (!dw_xfer_ok(hcint))
		return 0; /* erreur passagère : rien */
	p->toggle ^= 1;
	unsigned n = p->mps - (tsiz & 0x7FFFF);
	if (!n)
		return 0;
	*data = dma + O_PIPES + i * 64;
	return n;
}

void dw_intr_close(long pipe)
{
	long i = pipe & ~DW_HANDLE;
	if (i >= 0 && i < PIPE_MAX)
		ipipes[i].used = 0;
}

/* ---- arbre des périphériques */

static struct node *node_free(void)
{
	for (int i = 0; i < NODE_MAX; i++)
		if (!nodes[i].handle)
			return &nodes[i];
	return 0;
}

/* une adresse (1..127) qu'aucun nœud n'utilise, en tournant (une adresse libérée resservira tard) ; -1 si aucune */
static int addr_free(void)
{
	int a = next_addr;
	for (int k = 0; k < 127; k++) {
		if (++a > 127)
			a = 1;
		int taken = 0;
		for (int i = 0; i < NODE_MAX && !taken; i++)
			taken = nodes[i].handle && h_addr(nodes[i].handle) == (unsigned)a;
		if (!taken) {
			next_addr = a;
			return a;
		}
	}
	return -1;
}

static int detach_port(unsigned parent, long port);

/* ce qui est derrière (hub) d'abord, puis usbd_detach, ses tuyaux et bascules oubliés, nœud libéré */
static void detach_node(struct node *n)
{
	unsigned a = h_addr(n->handle);
	detach_port(a, -1);
	if (n->usbd)
		usbd_detach(n->usbd);
	for (int i = 0; i < PIPE_MAX; i++)
		if (ipipes[i].used && ipipes[i].addr == a)
			ipipes[i].used = 0;
	for (int i = 0; i < TOGGLE_MAX; i++)
		if (toggles[i].key >> 8 == a) {
			toggles[i].key = 0;
			toggles[i].pid = 0;
		}
	n->handle = 0;
}

/* tout ce qui est branché au port (ou à tous : -1) du hub parent (0 : racine) est détaché -> nœuds détachés */
static int detach_port(unsigned parent, long port)
{
	int count = 0;
	for (int i = 0; i < NODE_MAX; i++) {
		struct node *n = &nodes[i];
		if (!n->handle || n->parent != parent || (port >= 0 && n->port != port))
			continue;
		detach_node(n);
		count++;
	}
	return count;
}

static void log_port(const char *what, unsigned hub, unsigned port)
{
	if (hub)
		say("usbd : dwc2 : %s%u (hub %u)\n", what, port, hub);
	else
		say("usbd : dwc2 : %s%u\n", what, port);
}

/* ---- énumération */

static long hub_status(uint32_t hub, unsigned port)
{
	long r = ctrl(hub, SETUP(0xA3, REQ_GET_STATUS, 0, port, 4));
	if (r < 0)
		return r;
	return *(volatile uint32_t *)(dma + O_BUF);
}

static int enumerate(unsigned speed, unsigned parent, unsigned port);
static int hub_port(uint32_t hub, unsigned port);

/* hub (configuré) : ses ports alimentés, puis ce qui y est branché remis à zéro et énuméré */
static void hub_enumerate(uint32_t hub, struct node *n)
{
	if (ctrl(hub, SETUP(0xA0, REQ_GET_DESCRIPTOR, DT_HUB << 8, 0, 8)) < 0)
		return;
	unsigned nports = dma[O_BUF + 2];
	n->nports = nports;
	say("usbd : dwc2 : hub, %u ports\n", nports);
	for (unsigned p = 1; p <= nports; p++) /* SET_FEATURE(PORT_POWER) */
		ctrl(hub, SETUP(0x23, REQ_SET_FEATURE, 8, p, 0));
	sleep_ms(100);
	for (unsigned p = 1; p <= nports; p++) {
		long st = hub_status(hub, p);
		if (st >= 0 && (st & 1))
			hub_port(hub, p);
	}
}

/* port (connecté) d'un hub : PORT_RESET, attente de C_PORT_RESET, énumération -> 0, < 0 si échec */
static int hub_port(uint32_t hub, unsigned port)
{
	ctrl(hub, SETUP(0x23, REQ_SET_FEATURE, 4, port, 0)); /* PORT_RESET */
	long st = -1;
	int ok = 0;
	for (int k = 0; k < 10 && !ok; k++) {
		sleep_ms(20);
		st = hub_status(hub, port);
		if (st < 0)
			return -1;
		if (st & (1 << 20)) /* C_PORT_RESET */
			ok = 1;
		else if (!(st & (1 << 4)) && (st & (1 << 1))) /* reset fini, port activé */
			ok = 1;
	}
	if (!ok)
		return -1;
	ctrl(hub, SETUP(0x23, REQ_CLEAR_FEATURE, 20, port, 0)); /* C_PORT_RESET */
	ctrl(hub, SETUP(0x23, REQ_CLEAR_FEATURE, 16, port, 0)); /* C_PORT_CONNECTION */
	sleep_ms(10);
	unsigned speed = DW_SPEED_FULL; /* bit 9 lente, bit 10 haute */
	if (st & (1 << 9))
		speed = DW_SPEED_LOW;
	if (st & (1 << 10))
		speed = DW_SPEED_HIGH;
	return enumerate(speed, h_addr(hub), port);
}

/* périphérique à l'adresse 0 (port déjà remis à zéro) : adresse, descripteurs, configuration, nœud ; un hub est
 * énuméré ici, les autres sont annoncés au cœur (usbd_attach). -> 0, -1 si échec */
static int enumerate(unsigned speed, unsigned parent, unsigned port)
{
	uint8_t dd[18];
	uint32_t h = speed << 8 | (speed == DW_SPEED_HIGH ? 64u : 8u) << 16;
	struct node *n;
	int a;
	if (ctrl(h, SETUP(0x80, REQ_GET_DESCRIPTOR, 0x0100, 0, 8)) < 0 || !dma[O_BUF + 7])
		goto fail;
	h = (h & 0xFFFF) | (uint32_t)dma[O_BUF + 7] << 16; /* bMaxPacketSize0 */
	if (!(n = node_free()) || (a = addr_free()) < 0)
		goto fail;
	/* nœud pris dès maintenant : l'adresse reste réservée même si la suite échoue (libérée au retrait du port) */
	n->handle = h | (uint32_t)a;
	n->parent = parent;
	n->port = port;
	n->usbd = 0;
	n->hub = 0;
	n->nports = 0;
	if (ctrl(h, SETUP(0, REQ_SET_ADDRESS, a, 0, 0)) < 0)
		goto fail;
	h |= (uint32_t)a;
	sleep_ms(10);
	if (ctrl(h, SETUP(0x80, REQ_GET_DESCRIPTOR, 0x0100, 0, 18)) < 0)
		goto fail;
	memcpy(dd, dma + O_BUF, 18);
	say("usbd : dwc2 : adresse %d, %04X:%04X\n", a, dd[8] | dd[9] << 8, dd[10] | dd[11] << 8);
	if (ctrl(h, SETUP(0x80, REQ_GET_DESCRIPTOR, 0x0200, 0, 9)) < 0)
		goto fail;
	unsigned total = dma[O_BUF + 2] | dma[O_BUF + 3] << 8; /* wTotalLength */
	if (total > BUF_MAX)
		total = BUF_MAX;
	long got = ctrl(h, SETUP(0x80, REQ_GET_DESCRIPTOR, 0x0200, 0, total));
	if (got < 0)
		goto fail;
	unsigned cv = dma[O_BUF + 5]; /* bConfigurationValue */
	memcpy(cfgbuf, dma + O_BUF, (unsigned long)got); /* (le tampon DMA resservira) */
	if (ctrl(h, SETUP(0, REQ_SET_CONFIG, cv, 0, 0)) < 0)
		goto fail;
	if (dd[4] == 9) { /* hub : reste ici */
		n->hub = 1;
		hub_enumerate(h, n);
		return 0;
	}
	long u = usbd_attach(DW_HANDLE | h, dd, cfgbuf, (unsigned)got, usb_speed[speed < 3 ? speed : 1]);
	n->usbd = u > 0 ? u : 0; /* (table du cœur pleine : 0) */
	return 0;
fail:
	say("usbd : dwc2 : échec d'énumération\n");
	return -1;
}

/* ---- contrôleur */

static long fw_call(uint32_t tag, uint32_t len, uint32_t a, uint32_t b)
{
	memset(fw_msg, 0, sizeof fw_msg);
	fw_msg[0] = sizeof fw_msg;
	fw_msg[2] = tag;
	fw_msg[3] = len;
	fw_msg[5] = a;
	fw_msg[6] = b;
	return korin_sys1(SYS_FW_CALL, fw_msg);
}

static int wait_rst(uint32_t bit, int set)
{
	for (int i = 0; i < 100000; i++)
		if (((rd(GRSTCTL) & bit) != 0) == set)
			return 1;
	return 0;
}

/* -> 1 si le cœur DWC2 est présent et initialisé en mode hôte */
static int core_init(void)
{
	uint32_t id = rd(GSNPSID);
	if (id >> 16 != 0x4F54) /* 'OT' : identifiant Synopsys OTG */
		return 0;
	say("usbd : dwc2 : contrôleur GSNPSID=%08X\n", id);
	wr(PCGCCTL, 0); /* horloges non gelées */
	wr(GAHBCFG, 0); /* IRQ globale coupée pendant l'init */
	wait_rst(1u << 31, 1); /* AHB au repos */
	wr(GRSTCTL, 1); /* reset logiciel du cœur (CSFTRST) */
	wait_rst(1, 0);
	sleep_ms(20);
	wr(GUSBCFG, (rd(GUSBCFG) & 0xBFFFFFFF) | 1u << 29); /* mode hôte forcé : FDMOD = 0, FHMOD = 1 */
	sleep_ms(50);
	wr(GAHBCFG, 1u << 5); /* DMA interne, IRQ globale coupée */
	wr(HCFG, rd(HCFG) & 0xFFFFFFFC); /* PHY UTMI+ : FSLSPCLKSEL = 0 */
	wr(GRXFSIZ, 0x200); /* FIFO (en mots de 32 bits) */
	wr(GNPTXFSIZ, 0x100 << 16 | 0x200);
	wr(HPTXFSIZ, 0x100 << 16 | 0x300);
	wr(GRSTCTL, 0x10 << 6 | 1 << 5); /* vider toutes les FIFO TX */
	wait_rst(1 << 5, 0);
	wr(GRSTCTL, 1 << 4); /* vider la FIFO RX */
	wait_rst(1 << 4, 0);
	wr(HPRT0, (rd(HPRT0) & ~HPRT_W1C) | HPRT_PWR); /* alimentation du port */
	return 1;
}

/* attend un périphérique sur le port racine (1 s) puis le remet à zéro -> vitesse (DW_SPEED_*), -1 si rien */
static int port_reset(void)
{
	int k;
	for (k = 0; k < 100 && !(rd(HPRT0) & 1); k++)
		sleep_ms(10);
	if (k == 100)
		return -1;
	sleep_ms(100); /* stabilisation de la connexion */
	wr(HPRT0, (rd(HPRT0) & ~HPRT_W1C) | HPRT_RST);
	sleep_ms(60); /* reset USB >= 50 ms */
	wr(HPRT0, rd(HPRT0) & ~(HPRT_W1C | HPRT_RST));
	uint32_t v = 0;
	for (k = 0; k < 50; k++) {
		sleep_ms(10);
		v = rd(HPRT0);
		if (v & HPRT_ENA)
			break;
	}
	if (k == 50)
		return -1;
	unsigned speed = (v >> 17) & 3;
	wr(HPRT0, v & ~HPRT_ENA); /* acquitter les changements (sans couper ENA) */
	say("usbd : dwc2 : port racine actif, vitesse %s\n", speed < 3 ? speed_name[speed] : "?");
	return (int)speed;
}

/* -> 0 (contrôleur prêt, périphériques énumérés), < 0 si absent */
int dw_init(void)
{
	long r = korin_sys2(SYS_DEV_MAP, DWC_PHYS, DWC_SIZE);
	if (r < 0) {
		say("usbd : dwc2 : contrôleur absent\n");
		return E_NODEV;
	}
	regs = (volatile uint8_t *)r;
	if (!(dma = dma_zone(DMA_SIZE, &dma_phys)) || !(bulk_va = dma_zone(BULK_MAX, &bulk_phys))) {
		regs = 0;
		return E_NOMEM;
	}
	/* QEMU : révision du micrologiciel < 0x50000000 ; vrai Pi : alimenter le contrôleur USB (périphérique 3,
	 * allumé + attendre) */
	int qemu = fw_call(0x00000001, 4, 0, 0) >= 0 && fw_msg[5] && fw_msg[5] < 0x50000000u;
	if (!qemu) {
		fw_call(0x00028001, 8, 3, 3); /* SET_POWER_STATE */
		say("usbd : dwc2 : alimentation, état %08X\n", fw_msg[6]);
	}
	if (!core_init()) {
		say("usbd : dwc2 : contrôleur absent\n");
		regs = 0;
		return E_NODEV;
	}
	int speed = port_reset();
	if (speed < 0) {
		say("usbd : dwc2 : aucun périphérique sur le port\n");
		return 0;
	}
	connected = 1;
	enumerate((unsigned)speed, 0, 1);
	return 0;
}

/* port racine (HPRT0) -> 1 s'il a changé */
static int scan_root(void)
{
	uint32_t v = rd(HPRT0);
	int conn = v & 1;
	if (conn == connected && !(v & 2)) /* (CONNDET : retiré puis rebranché) */
		return 0;
	wr(HPRT0, v & ~HPRT_ENA); /* acquitter (W1C) sans écrire 1 dans ENA */
	int was = connected;
	connected = conn;
	if (was) {
		log_port("retrait port ", 0, 1);
		detach_port(0, 1); /* tout est derrière le port racine */
	}
	if (conn) {
		log_port("branchement port ", 0, 1);
		int speed = port_reset();
		if (speed >= 0)
			enumerate((unsigned)speed, 0, 1);
	}
	return 1;
}

/* ports de chaque hub connu : GET_STATUS, C_PORT_CONNECTION */
static void scan_hubs(void)
{
	for (int i = 0; i < NODE_MAX; i++) {
		uint32_t h = nodes[i].handle;
		if (!h || !nodes[i].hub)
			continue;
		unsigned np = nodes[i].nports, a = h_addr(h);
		for (unsigned p = 1; p <= np; p++) {
			long st = hub_status(h, p);
			if (st < 0)
				break; /* hub parti : son parent s'en charge */
			if (!(st & (1 << 16)))
				continue;
			ctrl(h, SETUP(0x23, REQ_CLEAR_FEATURE, 16, p, 0)); /* C_PORT_CONNECTION */
			if (!(st & 1)) { /* plus rien sur ce port */
				log_port("retrait port ", a, p);
				detach_port(a, p);
				continue;
			}
			if (detach_port(a, p)) /* ce qui y était (échange rapide) */
				log_port("retrait port ", a, p);
			log_port("branchement port ", a, p);
			sleep_ms(100); /* stabilisation de la connexion */
			hub_port(h, p);
		}
	}
}

/* travail périodique (toutes les SCAN_MS au plus) : branchements et retraits */
void dw_poll(void)
{
	if (!regs)
		return;
	long t = now_ms();
	if (t < next_scan)
		return;
	next_scan = t + SCAN_MS;
	if (!scan_root()) /* racine changée : hubs au prochain tour */
		scan_hubs();
}

int dw_present(void)
{
	return regs != 0;
}
