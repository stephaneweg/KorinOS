/* btd - le service Bluetooth LE (docs/BLUETOOTH.md, étude docs/etude/MUSE-GADGET.md).
 *
 *   /sys/svc/btd <périphérique> <interface>   pilote USB (drivers.txt : usb:e0/01/01), lancé par hwmanager ;
 *                                             l'interface 0 seulement (la 1 est la voix, SCO)
 *   /sys/svc/btd sim                          contrôleur simulé, pour les essais sans radio
 *
 * Transport USB (« HCI USB », Core vol. 4 partie B) : commandes par le point de contrôle (requête de classe
 * 0x20), événements par le point d'interruption IN, ACL par les points bulk. Les contrôleurs Intel à
 * chargeur (AX201...) reçoivent d'abord leur micrologiciel (btintel.c, /lib/firmware/intel/ibt-*.sfi).
 *
 * Fils : un fil lit les événements (INTR_READ attend chez usbd) et les pose dans un anneau ; le fil principal
 * sert les requêtes du service « bt », lit l'ACL sans attendre (BULK_NB) et fait tourner l'hôte (bthost.c,
 * qui ne voit qu'un fil). */
#include "korinrt.h"
#include "../svclib/svclib.h"
#include "../common/caller.h"
#include "bthost.h"
#include "btsim.h"
#include "btintel.h"
#include "bt.h"

#define USB_OP_DESCRIPTORS 1
#define USB_OP_CONTROL 2
#define USB_OP_INTR_OPEN 3
#define USB_OP_INTR_READ 4
#define USB_OP_BULK_BUFFER 5
#define USB_OP_BULK 6
#define USB_OP_BULK_NB 7

#define E_PERM -1
#define E_NODEV -19
#define E_INVAL -22
#define E_BUSY -16
#define E_AGAIN -11
#define E_EXIST -17
#define E_TIMEDOUT -110
#define E_NOTCONN -107

#define BUF_SIZE 8192 /* tampon partagé avec usbd : RX +0 (4096), TX +4096 */
#define RX_MAX 4096
#define TX_OFF 4096
#define SIG_EVENT 1 /* bit de SVC_SIGNAL : des événements dans l'anneau */

#if defined(__x86_64__)
#define THREAD_ENTRY __attribute__((force_align_arg_pointer, noreturn))
#else
#define THREAD_ENTRY __attribute__((noreturn))
#endif

static long chan;     /* le service « bt » */
static long usb;      /* usbd */
static int sim_mode;
static struct btsim sim;
static struct bt_host host;
static u64 msg[64] __attribute__((aligned(16)));
#define MB ((u8 *)msg)
#define M(i) msg[i]

/* ---- USB ---- */

static u64 dev, iface;
static u32 vidpid;
static u32 ev_ep, ev_mps, ev_interval, in_ep, in_mps, out_ep, out_mps;
static u8 *buf;
static long pipe = -1;
static volatile int usb_gone;
static int bootloader; /* contrôleur Intel en mode chargeur : événements aussi par bulk IN */
static u64 umsg[64] __attribute__((aligned(16))); /* fil principal : appels à usbd */

/* anneau d'octets d'événements, un écrivain (le lecteur) et un lecteur (le fil principal) */
#define RING 16384
static u8 ring[RING];
static volatile u32 ring_w, ring_r;

static long usb_call(u64 *m)
{
	return korin_sys2(SYS_SVC_CALL, usb, m);
}

static THREAD_ENTRY void reader(void)
{
	static u64 m[64] __attribute__((aligned(16)));
	for (;;) {
		m[0] = USB_OP_INTR_READ;
		m[1] = (u64)pipe;
		long r = korin_sys2(SYS_SVC_CALL, usb, m);
		if (r == E_NODEV || r == E_INVAL) {
			usb_gone = 1;
			korin_sys2(SYS_SVC_SIGNAL, chan, SIG_EVENT);
			korin_sys1(SYS_THREAD_EXIT, 0);
		}
		if (r <= 0)
			continue;
		const u8 *d = (const u8 *)m + 48;
		u32 w = __atomic_load_n(&ring_w, __ATOMIC_RELAXED);
		u32 rd = __atomic_load_n(&ring_r, __ATOMIC_ACQUIRE);
		if ((u64)(RING - (w - rd)) < (u64)r)
			continue; /* plein : perdu (le fil principal ne suit pas) */
		for (long i = 0; i < r; i++)
			ring[(w + (u32)i) % RING] = d[i];
		__atomic_store_n(&ring_w, w + (u32)r, __ATOMIC_RELEASE);
		korin_sys2(SYS_SVC_SIGNAL, chan, SIG_EVENT);
	}
}

/* les événements reçus, en flux : on les découpe par leur longueur */
static u8 evacc[600];
static int evacc_n;

/* -> longueur d'un événement entier en out, 0 : pas encore */
static int stream_event(u8 *acc, int *n, u8 *out)
{
	if (*n < 2 || *n < 2 + acc[1])
		return 0;
	int k = 2 + acc[1];
	memcpy(out, acc, (u64)k);
	mem_move(acc, acc + k, (u64)(*n - k));
	*n -= k;
	return k;
}

static int ring_event(u8 *out)
{
	u32 w = __atomic_load_n(&ring_w, __ATOMIC_ACQUIRE), r = ring_r;
	while (r != w && evacc_n < (int)sizeof(evacc)) {
		evacc[evacc_n++] = ring[r % RING];
		r++;
	}
	__atomic_store_n(&ring_r, r, __ATOMIC_RELEASE);
	return stream_event(evacc, &evacc_n, out);
}

/* le bulk IN : ACL (ou événements en mode chargeur), en flux aussi */
static u8 inacc[RX_MAX * 2];
static int inacc_n;

static void bulk_in_poll(void)
{
	if (inacc_n > RX_MAX)
		return;
	umsg[0] = USB_OP_BULK_NB;
	umsg[1] = dev;
	umsg[2] = in_ep | 0x80;
	umsg[3] = in_mps;
	umsg[4] = 0;
	umsg[6] = RX_MAX;
	long r = usb_call(umsg);
	if (r == E_NODEV)
		usb_gone = 1;
	if (r <= 0)
		return;
	memcpy(inacc + inacc_n, buf, (u64)r);
	inacc_n += (int)r;
}

/* -> un paquet ACL entier en out, 0 : pas encore */
static int stream_acl(u8 *out)
{
	if (inacc_n < 4)
		return 0;
	int k = 4 + (inacc[2] | inacc[3] << 8);
	if (k > RX_MAX) { /* impossible : on jette le flux */
		inacc_n = 0;
		return 0;
	}
	if (inacc_n < k)
		return 0;
	memcpy(out, inacc, (u64)k);
	mem_move(inacc, inacc + k, (u64)(inacc_n - k));
	inacc_n -= k;
	return k;
}

static long usb_cmd(const u8 *p, int n)
{
	if (n > 464)
		return E_INVAL;
	umsg[0] = USB_OP_CONTROL;
	umsg[1] = dev;
	umsg[2] = 0x20 | (u64)n << 48; /* classe, vers le périphérique ; bRequest 0, wValue 0, wIndex 0 */
	umsg[3] = (u64)n;
	memcpy((u8 *)umsg + 48, p, (u64)n);
	return usb_call(umsg);
}

static long usb_bulk_out(const u8 *p, int n)
{
	if (n > RX_MAX)
		return E_INVAL;
	memcpy(buf + TX_OFF, p, (u64)n);
	umsg[0] = USB_OP_BULK;
	umsg[1] = dev;
	umsg[2] = out_ep;
	umsg[3] = out_mps;
	umsg[4] = TX_OFF;
	umsg[6] = (u64)n;
	long r = usb_call(umsg);
	if (r >= 0 && out_mps && n % (int)out_mps == 0) { /* multiple de la taille de paquet : paquet vide */
		umsg[0] = USB_OP_BULK;
		umsg[6] = 0;
		usb_call(umsg);
	}
	return r;
}

/* le descripteur de configuration : l'interface iface, ses trois extrémités */
static int usb_describe(void)
{
	umsg[0] = USB_OP_DESCRIPTORS;
	umsg[1] = dev;
	if (usb_call(umsg) < 0)
		return 0;
	u64 len = umsg[2];
	vidpid = (u32)umsg[3];
	const u8 *d = (const u8 *)umsg + 48;
	int cur = -1, alt = 0;
	for (u64 i = 0; i + 2 <= len && d[i] >= 2; i += d[i]) {
		const u8 *x = d + i;
		if (x[1] == 4 && x[0] >= 9) { /* interface */
			cur = x[2];
			alt = x[3];
		} else if (x[1] == 5 && x[0] >= 7 && cur == (int)iface && alt == 0) { /* extrémité */
			u32 ep = x[2], attr = x[3] & 3, mps = (u32)(x[4] | x[5] << 8) & 0x7FF;
			if (attr == 3 && (ep & 0x80)) {
				ev_ep = ep & 0x0F;
				ev_mps = mps;
				ev_interval = x[6] ? x[6] : 1;
			} else if (attr == 2 && (ep & 0x80)) {
				in_ep = ep & 0x0F;
				in_mps = mps;
			} else if (attr == 2) {
				out_ep = ep & 0x0F;
				out_mps = mps;
			}
		}
	}
	return ev_ep && in_ep && out_ep;
}

static int usb_open(void)
{
	usb = korin_sys2(SYS_SVC_OPEN, "usb", 10000);
	if (usb < 0)
		return 0;
	if (!usb_describe()) {
		say("btd : pas d'extrémités HCI (interruption, bulk) sur l'interface\n");
		return 0;
	}
	umsg[0] = USB_OP_BULK_BUFFER;
	umsg[1] = BUF_SIZE;
	long r = usb_call(umsg);
	if (r < 0)
		return 0;
	r = korin_sys1(SYS_BUF_MAP, r);
	if (r < 0)
		return 0;
	buf = (u8 *)r;
	umsg[0] = USB_OP_INTR_OPEN;
	umsg[1] = dev;
	umsg[2] = ev_ep | 0x80;
	umsg[3] = ev_mps;
	umsg[4] = ev_interval;
	pipe = usb_call(umsg);
	if (pipe < 0) {
		say("btd : extrémité d'événements refusée par usbd\n");
		return 0;
	}
	u8 *stack = ak_malloc(16384);
	if (!stack)
		return 0;
	korin_sys3(SYS_THREAD_CREATE, (long)reader, (long)(stack + 16384), 0);
	return 1;
}

/* ---- chargeur Intel : ses entrées-sorties ---- */

static int ib_cmd(void *c, const uint8_t *p, int n, int bulk)
{
	(void)c;
	long r = bulk ? usb_bulk_out(p, n) : usb_cmd(p, n);
	return r < 0 ? (int)r : 0;
}

static int ib_event(void *c, uint8_t *out, int cap, int ms)
{
	(void)c;
	(void)cap;
	long end = sys_time_ms() + ms;
	for (;;) {
		int k = ring_event(out);
		if (k)
			return k;
		bulk_in_poll(); /* en mode chargeur, les événements viennent aussi par le bulk IN */
		k = stream_event(inacc, &inacc_n, out);
		if (k)
			return k;
		if (usb_gone)
			return -5;
		if (sys_time_ms() >= end)
			return 0;
		sys_sleep(1);
	}
}

static int ib_load(void *c, const char *name, const uint8_t **data, long *len)
{
	(void)c;
	static const char *const dirs[] = {"/lib/firmware/intel/", "/lib/firmware/", 0};
	for (int i = 0; dirs[i]; i++) {
		char path[128];
		snprintf(path, sizeof(path), "%s%s", dirs[i], name);
		long st[2];
		if (sys_stat(path, st) < 0 || st[0] <= 0 || st[0] > (16 << 20))
			continue;
		long fd = sys_open(path, O_READ);
		if (fd < 0)
			continue;
		u8 *d = sys_vm_map((u64)st[0]);
		long got = 0;
		while (d && got < st[0]) {
			long r = sys_read(fd, d + got, (u64)(st[0] - got));
			if (r <= 0)
				break;
			got += r;
		}
		sys_close(fd);
		if (!d || got != st[0])
			return -5;
		*data = d;
		*len = got;
		return 0;
	}
	return -2;
}

static void ib_log(void *c, const char *m)
{
	(void)c;
	say(m);
	say("\n");
}

static struct btintel_info intel;
static int nofw;

static int intel_setup(void)
{
	static const struct btintel_io io = {0, ib_cmd, ib_event, ib_load, 0, ib_log};
	bootloader = 1;
	int r = btintel_setup(&io, &intel);
	bootloader = 0;
	inacc_n = 0;
	if (r == BTI_ENOFW)
		nofw = 1;
	return r;
}

/* ---- les événements pour le client ---- */

#define EVQ 64
struct event {
	u8 type;
	u16 b, c, len;
	u8 d[BT_VALUE_MAX];
};
static struct event evq[EVQ];
static int evq_head, evq_count, lost;
static int owner;          /* pid du propriétaire, 0 : aucun */
static long wait_req;      /* BT_OP_EVENT en attente (numéro + 1), 0 : aucune */
static long wait_deadline; /* fin de l'attente (ms) */

static void post(int type, int b, int c, const void *d, int n)
{
	if (!owner)
		return;
	if (evq_count == EVQ) {
		lost++;
		return;
	}
	struct event *e = &evq[(evq_head + evq_count) % EVQ];
	if (n > BT_VALUE_MAX)
		n = BT_VALUE_MAX;
	e->type = (u8)type;
	e->b = (u16)b;
	e->c = (u16)c;
	e->len = (u16)n;
	if (n)
		memcpy(e->d, d, (u64)n);
	evq_count++;
}

/* une réponse avec données (len octets en MB + 48, au plus 464) */
static void reply(long req, long r, u64 b, u64 c, const void *d, int n)
{
	static u64 rm[64] __attribute__((aligned(16)));
	memset(rm, 0, sizeof(rm));
	if (n > 464)
		n = 464;
	rm[0] = (u64)r;
	rm[2] = b;
	rm[3] = c;
	*(u32 *)((u8 *)rm + 40) = (u32)n;
	if (n)
		memcpy((u8 *)rm + 48, d, (u64)n);
	korin_sys2(SYS_SVC_REPLY, req, (long)rm);
}

/* rend l'événement en tête à la requête en attente, s'il y en a un (ou le délai) */
static void serve_wait(void)
{
	if (!wait_req)
		return;
	if (lost) {
		long req = wait_req - 1;
		wait_req = 0;
		reply(req, BT_EV_LOST, (u64)lost, 0, 0, 0);
		lost = 0;
		return;
	}
	if (evq_count) {
		struct event *e = &evq[evq_head];
		long req = wait_req - 1;
		wait_req = 0;
		/* une écriture de plus de 464 octets ne tient pas dans un message : son début part avec BT_EV_MORE et
		 * la suite reste en tête de la file (l'app Muse écrit des morceaux à la MTU, jusqu'à 512 octets) */
		if (e->len > 464) {
			reply(req, e->type, e->b, e->c | BT_EV_MORE, e->d, 464);
			memmove(e->d, e->d + 464, (u64)(e->len - 464));
			e->len = (u16)(e->len - 464);
			return;
		}
		evq_head = (evq_head + 1) % EVQ;
		evq_count--;
		reply(req, e->type, e->b, e->c, e->d, e->len);
		return;
	}
	if (sys_time_ms() >= wait_deadline) {
		long req = wait_req - 1;
		wait_req = 0;
		reply(req, 0, 0, 0, 0, 0);
	}
}

/* ---- l'hôte ---- */

static void h_send(void *c, int type, const uint8_t *p, int n)
{
	(void)c;
	if (sim_mode) {
		btsim_from_host(&sim, type, p, n);
		return;
	}
	long r = type == BT_PKT_CMD ? usb_cmd(p, n) : usb_bulk_out(p, n);
	if (r < 0 && r != E_TIMEDOUT) {
		say("btd : envoi au contrôleur refusé par usbd\n");
	}
}

static uint64_t h_now(void *c)
{
	(void)c;
	return (uint64_t)sys_time_ms();
}

static void h_log(void *c, const char *m)
{
	(void)c;
	say(m);
	say("\n");
}

static void h_random(void *c, uint8_t *b, int n)
{
	(void)c;
	if (korin_sys2(SYS_GETRANDOM, (long)b, n) != n)
		for (int i = 0; i < n; i++)
			b[i] = (uint8_t)(sys_time_ms() * 2654435761u >> (i * 3));
}

static void h_ready(void *c, const uint8_t a[6], int r)
{
	(void)c;
	char t[64];
	snprintf(t, sizeof(t), "btd : prêt, adresse %02x:%02x:%02x:%02x:%02x:%02x%s\n", a[5], a[4], a[3], a[2], a[1],
		 a[0], r ? " (aléatoire)" : "");
	say(t);
	post(BT_EV_READY, r, 0, a, 6);
}

static void h_connect(void *c, const uint8_t p[6], int t)
{
	(void)c;
	say("btd : connecté\n");
	post(BT_EV_CONNECT, t, 0, p, 6);
}

static void h_disconnect(void *c, int reason)
{
	(void)c;
	say("btd : déconnecté\n");
	post(BT_EV_DISCONNECT, reason, 0, 0, 0);
}

static void h_mtu(void *c, int m)
{
	(void)c;
	post(BT_EV_MTU, m, 0, 0, 0);
}

static void h_write(void *c, uint16_t hd, const uint8_t *d, int n, int rsp)
{
	(void)c;
	post(BT_EV_WRITE, hd, rsp, d, n);
}

static void h_sub(void *c, uint16_t hd, uint16_t v)
{
	(void)c;
	post(BT_EV_SUBSCRIBE, hd, v, 0, 0);
}

static void h_error(void *c, const char *what, int code)
{
	(void)c;
	say("btd : ");
	say(what);
	say("\n");
	post(BT_EV_ERROR, code & 0xFFFF, 0, what, (int)str_len(what));
}

static const struct bt_host_ops OPS = {
	0, h_send, h_now, h_log, h_random, h_ready, h_connect, h_disconnect, h_mtu, h_write, h_sub, h_error,
};

/* ce qui vient du contrôleur */
static void transport_poll(void)
{
	static u8 p[RX_MAX];
	int type, n;
	if (sim_mode) {
		for (int i = 0; i < 256 && (n = btsim_poll(&sim, &type, p, sizeof(p))) > 0; i++) {
			if (type == BT_PKT_EVT)
				bthost_on_event(&host, p, n);
			else
				bthost_on_acl(&host, p, n);
		}
		return;
	}
	for (int i = 0; i < 64 && (n = ring_event(p)) > 0; i++)
		bthost_on_event(&host, p, n);
	if (host.state == BT_ST_READY && bthost_connected(&host)) {
		bulk_in_poll();
		while ((n = stream_acl(p)) > 0)
			bthost_on_acl(&host, p, n);
	}
}

/* ---- le service ---- */

static void release(void)
{
	owner = 0;
	evq_count = 0;
	lost = 0;
	if (wait_req) {
		reply(wait_req - 1, E_PERM, 0, 0, 0, 0);
		wait_req = 0;
	}
	bthost_adv_enable(&host, 0);
	if (bthost_connected(&host))
		bthost_disconnect(&host);
	bthost_set_name(&host, "Korin", 5);
}

static int state_of(void)
{
	if (nofw)
		return BT_STATE_NOFW;
	switch (host.state) {
	case BT_ST_INIT:
		return BT_STATE_INIT;
	case BT_ST_READY:
		return BT_STATE_READY;
	case BT_ST_ERROR:
		return BT_STATE_ERROR;
	default:
		return BT_STATE_OFF;
	}
}

static int text_arg(char *t, int cap)
{
	u32 n = M32(msg, 40);
	if (n >= (u32)cap)
		n = (u32)cap - 1;
	memcpy(t, MB + 48, n);
	t[n] = 0;
	return (int)n;
}

/* -> 1 si la réponse est différée */
static int request(long req)
{
	u64 op = M(0);
	int pid = (int)M32(msg, 44);
	if (op >= 0xFFF0) {
		if (op == SVC_OP_END && svc_from_kernel(msg) && (int)M(1) == owner && owner) {
			say("btd : le propriétaire s'est arrêté\n");
			wait_req = 0; /* (sa requête est abandonnée) */
			release();
		}
		return 1;
	}
	u32 len = M32(msg, 40);
	if (len > 464)
		len = 464;
	long r = E_INVAL;
	char t[128];
	if (op == BT_OP_STATUS) {
		int n;
		if (nofw)
			n = snprintf(t, sizeof(t), "fw=/lib/firmware/intel/%s", intel.fw_name);
		else
			n = snprintf(t, sizeof(t), "addr=%02x:%02x:%02x:%02x:%02x:%02x manufacturer=%u owner=%d",
				     host.addr[5], host.addr[4], host.addr[3], host.addr[2], host.addr[1], host.addr[0],
				     host.manufacturer, owner);
		static u64 rm[64] __attribute__((aligned(16)));
		memset(rm, 0, sizeof(rm));
		rm[0] = 0;
		rm[1] = (u64)state_of();
		rm[2] = (u64)bthost_connected(&host);
		rm[3] = host.att_mtu;
		rm[4] = (u64)sim_mode;
		*(u32 *)((u8 *)rm + 40) = (u32)n;
		memcpy((u8 *)rm + 48, t, (u64)n);
		korin_sys2(SYS_SVC_REPLY, req, (long)rm);
		return 0;
	}
	if (op == BT_OP_SIM) {
		if (!sim_mode) {
			reply(req, E_INVAL, 0, 0, 0, 0);
			return 0;
		}
		switch (M(1)) {
		case BT_SIM_CONNECT: {
			static const uint8_t peer[6] = {0x01, 0x02, 0x03, 0x04, 0x05, 0xC6};
			r = btsim_connect(&sim, peer);
			break;
		}
		case BT_SIM_DISCONNECT:
			r = btsim_disconnect(&sim, (int)M(2));
			break;
		case BT_SIM_SEND:
			r = btsim_send(&sim, (uint16_t)M(2), MB + 48, (int)len, 0);
			break;
		case BT_SIM_RECV: {
			uint16_t cid = 0;
			static u8 d[1024];
			int n = btsim_recv(&sim, &cid, d, sizeof(d));
			if (n < 0) {
				reply(req, -1, 0, 0, 0, 0);
				return 0;
			}
			reply(req, n, cid, 0, d, n);
			return 0;
		}
		case BT_SIM_ADV: {
			static u8 d[62];
			memcpy(d, sim.adv_data, (u64)sim.adv_len);
			memcpy(d + sim.adv_len, sim.rsp_data, (u64)sim.rsp_len);
			reply(req, sim.adv_enabled, (u64)sim.adv_len, (u64)sim.rsp_len, d, sim.adv_len + sim.rsp_len);
			return 0;
		}
		}
		reply(req, r, 0, 0, 0, 0);
		return 0;
	}
	if (op == BT_OP_CLAIM) {
		if (owner && owner != pid)
			r = E_BUSY;
		else {
			if (!owner)
				bthost_gatt_reset(&host);
			owner = pid;
			evq_count = 0;
			r = 0;
			if (host.state == BT_ST_READY) /* déjà prêt : le client le sait aussitôt */
				post(BT_EV_READY, host.random_addr, 0, host.addr, 6);
		}
		reply(req, r, 0, 0, 0, 0);
		return 0;
	}
	if (!owner || pid != owner) {
		reply(req, E_PERM, 0, 0, 0, 0);
		return 0;
	}
	struct bt_uuid u;
	switch (op) {
	case BT_OP_RELEASE:
		release();
		r = 0;
		break;
	case BT_OP_SERVICE:
		text_arg(t, sizeof(t));
		r = bt_uuid_parse(&u, t);
		if (!r)
			r = bthost_gatt_service(&host, &u);
		break;
	case BT_OP_CHAR:
		text_arg(t, sizeof(t));
		r = bt_uuid_parse(&u, t);
		if (!r)
			r = bthost_gatt_char(&host, &u, (int)M(1), (int)M(2));
		break;
	case BT_OP_NAME:
		r = bthost_set_name(&host, (const char *)MB + 48, (int)len);
		break;
	case BT_OP_VALUE:
		r = bthost_set_value(&host, (uint16_t)M(1), MB + 48, (int)len);
		break;
	case BT_OP_ADV:
		if (M(1) + M(2) > len)
			break;
		r = bthost_adv(&host, MB + 48, (int)M(1), MB + 48 + M(1), (int)M(2), (int)M(3));
		break;
	case BT_OP_ADV_ON:
		r = bthost_adv_enable(&host, (int)M(1));
		break;
	case BT_OP_NOTIFY:
		r = bthost_notify(&host, (uint16_t)M(1), MB + 48, (int)len);
		break;
	case BT_OP_DISCONNECT:
		r = bthost_disconnect(&host);
		break;
	case BT_OP_EVENT: {
		if (wait_req) /* une seule attente : l'ancienne rend 0 */
			reply(wait_req - 1, 0, 0, 0, 0, 0);
		long ms = (long)M(1);
		if (ms < 0 || ms > 60000)
			ms = 60000;
		wait_req = req + 1;
		wait_deadline = sys_time_ms() + ms;
		serve_wait();
		return 1;
	}
	}
	reply(req, r, 0, 0, 0, 0);
	return 0;
}

static int args(void)
{
	const char *s = krt_line;
	if (krt_argc >= 2 && str_eq(krt_argv[1], "sim"))
		return 2;
	if (!s)
		return 0;
	while (*s == ' ')
		s++;
	if (s[0] == 's' && s[1] == 'i' && s[2] == 'm')
		return 2;
	if (*s < '0' || *s > '9')
		return 0;
	dev = parse_dec(s);
	while (*s && *s != ' ')
		s++;
	if (!*s)
		return 0;
	iface = parse_dec(s + 1);
	return 1;
}

int main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	int how = args();
	if (!how) {
		say("usage : btd <périphérique> <interface> | btd sim\n");
		return 0;
	}
	if (how == 1 && iface != 0)
		return 0; /* l'interface 1 (voix, isochrone) : rien à faire, l'interface 0 sert le tout */
	chan = korin_sys2(SYS_SVC_REGISTER, (long)"bt", SVF_ENDS);
	if (chan < 0) {
		say(chan == E_EXIST ? "btd : un autre btd sert déjà « bt »\n" : "btd : enregistrement refusé\n");
		return 0;
	}
	bthost_init(&host, &OPS);
	if (how == 2) {
		sim_mode = 1;
		btsim_init(&sim);
		say("btd : contrôleur simulé\n");
	} else {
		if (!usb_open())
			return 0;
		char t[80];
		snprintf(t, sizeof(t), "btd : contrôleur USB %04x:%04x, périphérique %u\n", vidpid >> 16, vidpid & 0xFFFF,
			 (unsigned)dev);
		say(t);
		if (btintel_known((uint16_t)(vidpid >> 16), (uint16_t)vidpid)) {
			int r = intel_setup();
			if (r < 0 && r != BTI_ENOFW) {
				say("btd : mise en route Intel impossible ; essai sans\n");
			}
		}
	}
	if (!nofw)
		bthost_start(&host);
	for (;;) {
		long wait = 50;
		if (bthost_connected(&host) || host.state == BT_ST_INIT || host.cmd_count || host.pdu_count)
			wait = sim_mode ? 1 : 2;
		long req = korin_sys3(SYS_SVC_NEXT, chan, (long)msg, wait);
		if (req < 0)
			return 0;
		if (req > 0 && M(0) != SVC_OP_SIGNAL)
			request(req);
		if (usb_gone) {
			say("btd : contrôleur retiré\n");
			return 0;
		}
		if (!nofw) {
			transport_poll();
			bthost_pump(&host);
		}
		serve_wait();
	}
}
