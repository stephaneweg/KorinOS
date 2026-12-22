/* btdev - un périphérique Bluetooth LE en lignes de texte, au-dessus du service « bt » de btd
 * (docs/BLUETOOTH.md). Fait pour être piloté par un programme (l'app MuseGadget, en Python) par ses
 * entrée et sortie standard ; utilisable à la main aussi.
 *
 *   btdev            lit des commandes, une par ligne ; écrit « ok … », « err … » et les « ev … »
 *   btdev status     l'état du contrôleur, puis sort
 *
 * Commandes (octets en hexadécimal, « - » : aucun) :
 *   claim | release | status | quit
 *   service UUID                       -> ok POIGNÉE
 *   char UUID PROPRIÉTÉS CAPACITÉ      propriétés : read,write,write-nr,notify,indicate -> ok POIGNÉE
 *   name TEXTE | value POIGNÉE HEX
 *   adv HEX HEX INTERVALLE_MS | adv-on | adv-off
 *   notify POIGNÉE HEX                 -> ok | err again | err notsub | err notconn
 *   disconnect
 *   sim-connect | sim-disconnect RAISON | sim-send CANAL HEX | sim-recv | sim-adv   (btd sim seulement)
 * Événements (après claim) :
 *   ev ready ADRESSE public|random | ev connect ADRESSE | ev disconnect RAISON | ev mtu N
 *   ev write POIGNÉE 0|1 HEX | ev sub POIGNÉE CCCD | ev error CODE TEXTE | ev lost N */
#include "korinrt.h"
#include "../../svc/btd/bt.h"

#define PROP_READ 0x02
#define PROP_WRITE_NR 0x04
#define PROP_WRITE 0x08
#define PROP_NOTIFY 0x10
#define PROP_INDICATE 0x20

static long chan;
static u32 out_lock;
static volatile int claimed;
static u64 cmsg[MSG_SIZE / 8] __attribute__((aligned(16)));

#if defined(__x86_64__)
#define THREAD_ENTRY __attribute__((force_align_arg_pointer, noreturn))
#else
#define THREAD_ENTRY __attribute__((noreturn))
#endif

/* une ligne entière d'un coup, sous le verrou (deux fils écrivent) */
static void line(const char *s)
{
	mtx_lock(&out_lock);
	out_puts(s);
	out_nl();
	out_flush();
	mtx_unlock(&out_lock);
}

static const char HEX[] = "0123456789abcdef";

static char *hex_put(char *d, const u8 *p, int n)
{
	if (!n)
		*d++ = '-';
	for (int i = 0; i < n; i++) {
		*d++ = HEX[p[i] >> 4];
		*d++ = HEX[p[i] & 15];
	}
	*d = 0;
	return d;
}

static int nib(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

/* -> octets, -1 : texte faux */
static int hex_get(const char *s, u8 *d, int cap)
{
	if (s[0] == '-' && !s[1])
		return 0;
	int n = 0;
	while (s[0] && s[1]) {
		int a = nib(s[0]), b = nib(s[1]);
		if (a < 0 || b < 0 || n == cap)
			return -1;
		d[n++] = (u8)(a << 4 | b);
		s += 2;
	}
	return *s ? -1 : n;
}

static long call(u64 op, u64 a, u64 b, u64 c, const void *d, int n)
{
	memset(cmsg, 0, 48);
	cmsg[0] = op;
	cmsg[1] = a;
	cmsg[2] = b;
	cmsg[3] = c;
	if (n > 464)
		n = 464;
	*(u32 *)((u8 *)cmsg + MSG_LEN) = (u32)n;
	if (n)
		memcpy((u8 *)cmsg + MSG_DATA, d, (u64)n);
	return korin_sys2(SYS_SVC_CALL, chan, cmsg);
}

static void addr_put(char *d, const u8 *a)
{
	for (int i = 5; i >= 0; i--) {
		*d++ = HEX[a[i] >> 4];
		*d++ = HEX[a[i] & 15];
		if (i)
			*d++ = ':';
	}
	*d = 0;
}

/* le fil des événements : une attente chez btd à la fois */
static THREAD_ENTRY void events(void)
{
	static u64 m[MSG_SIZE / 8] __attribute__((aligned(16)));
	static char t[1200];
	static u8 w[512];        /* une écriture en morceaux (BT_EV_MORE) */
	static int wn;
	for (;;) {
		if (!claimed) {
			sys_sleep(100);
			continue;
		}
		memset(m, 0, 48);
		m[0] = BT_OP_EVENT;
		m[1] = 30000;
		long r = korin_sys2(SYS_SVC_CALL, chan, m);
		if (r <= 0) {
			if (r < 0)
				sys_sleep(100);
			continue;
		}
		const u8 *d = (const u8 *)m + MSG_DATA;
		u32 n = *(u32 *)((u8 *)m + MSG_LEN);
		if (n > 464)
			n = 464;
		long b = (long)m[2], c = (long)m[3];
		char a[24];
		switch (r) {
		case BT_EV_READY:
			addr_put(a, d);
			snprintf(t, sizeof(t), "ev ready %s %s", a, b ? "random" : "public");
			break;
		case BT_EV_CONNECT:
			addr_put(a, d);
			snprintf(t, sizeof(t), "ev connect %s", a);
			break;
		case BT_EV_DISCONNECT:
			snprintf(t, sizeof(t), "ev disconnect %ld", b);
			break;
		case BT_EV_MTU:
			snprintf(t, sizeof(t), "ev mtu %ld", b);
			break;
		case BT_EV_WRITE: {
			if (wn + (int)n > (int)sizeof(w))
				wn = 0; /* (ne peut pas arriver : btd n'en garde pas plus) */
			memcpy(w + wn, d, n);
			wn += (int)n;
			if (c & BT_EV_MORE)
				continue; /* la suite au prochain événement */
			int k = snprintf(t, sizeof(t), "ev write %ld %ld ", b, c & 0xFF);
			hex_put(t + k, w, wn);
			wn = 0;
			break;
		}
		case BT_EV_SUBSCRIBE:
			snprintf(t, sizeof(t), "ev sub %ld %ld", b, c);
			break;
		case BT_EV_ERROR:
			snprintf(t, sizeof(t), "ev error %ld %.*s", b, (int)n, (const char *)d);
			break;
		case BT_EV_LOST:
			snprintf(t, sizeof(t), "ev lost %ld", b);
			break;
		default:
			snprintf(t, sizeof(t), "ev unknown %ld", r);
		}
		line(t);
	}
}

static const char *err_name(long r)
{
	switch (r) {
	case -11:
		return "again";
	case BT_E_NOTSUB:
		return "notsub";
	case -107:
		return "notconn";
	case -16:
		return "busy";
	case -1:
		return "perm";
	case -22:
		return "inval";
	case -28:
		return "nospace";
	default:
		return "fail";
	}
}

static void result(long r)
{
	char t[64];
	if (r >= 0)
		snprintf(t, sizeof(t), r ? "ok %ld" : "ok", r);
	else
		snprintf(t, sizeof(t), "err %s %ld", err_name(r), r);
	line(t);
}

/* le mot suivant de la ligne (coupé sur place) ; 0 à la fin */
static char *word(char **s)
{
	char *p = *s;
	while (*p == ' ' || *p == '\t')
		p++;
	if (!*p)
		return 0;
	char *w = p;
	while (*p && *p != ' ' && *p != '\t')
		p++;
	if (*p)
		*p++ = 0;
	*s = p;
	return w;
}

static int props_of(char *s)
{
	int p = 0;
	while (*s) {
		char *w = s;
		while (*s && *s != ',')
			s++;
		if (*s)
			*s++ = 0;
		if (str_eq(w, "read"))
			p |= PROP_READ;
		else if (str_eq(w, "write"))
			p |= PROP_WRITE;
		else if (str_eq(w, "write-nr") || str_eq(w, "write-without-response"))
			p |= PROP_WRITE_NR;
		else if (str_eq(w, "notify"))
			p |= PROP_NOTIFY;
		else if (str_eq(w, "indicate"))
			p |= PROP_INDICATE;
		else
			return -1;
	}
	return p;
}

static void status(void)
{
	static char t[600];
	long r = call(BT_OP_STATUS, 0, 0, 0, 0, 0);
	if (r < 0) {
		result(r);
		return;
	}
	static const char *const st[] = {"off", "init", "ready", "error", "nofw"};
	u64 s = cmsg[1];
	u32 n = *(u32 *)((u8 *)cmsg + MSG_LEN);
	if (n > 400)
		n = 400;
	snprintf(t, sizeof(t), "ok %s connected=%d mtu=%d sim=%d %.*s", s < 5 ? st[s] : "?", (int)cmsg[2], (int)cmsg[3],
		 (int)cmsg[4], (int)n, (const char *)cmsg + MSG_DATA);
	line(t);
}

static u8 data[600], data2[64];

/* une commande -> 0 pour continuer, 1 pour sortir */
static int command(char *s)
{
	char *cmd = word(&s), *a, *b, *c;
	if (!cmd || cmd[0] == '#')
		return 0;
	if (str_eq(cmd, "quit") || str_eq(cmd, "exit"))
		return 1;
	if (str_eq(cmd, "status")) {
		status();
		return 0;
	}
	if (str_eq(cmd, "claim")) {
		long r = call(BT_OP_CLAIM, 0, 0, 0, 0, 0);
		if (r >= 0)
			claimed = 1;
		result(r);
		return 0;
	}
	if (str_eq(cmd, "release")) {
		claimed = 0;
		result(call(BT_OP_RELEASE, 0, 0, 0, 0, 0));
		return 0;
	}
	if (str_eq(cmd, "service") && (a = word(&s))) {
		result(call(BT_OP_SERVICE, 0, 0, 0, a, (int)str_len(a)));
		return 0;
	}
	if (str_eq(cmd, "char") && (a = word(&s)) && (b = word(&s)) && (c = word(&s))) {
		int p = props_of(b);
		if (p < 0) {
			line("err inval propriétés");
			return 0;
		}
		result(call(BT_OP_CHAR, (u64)p, parse_dec(c), 0, a, (int)str_len(a)));
		return 0;
	}
	if (str_eq(cmd, "name")) {
		while (*s == ' ')
			s++;
		result(call(BT_OP_NAME, 0, 0, 0, s, (int)str_len(s)));
		return 0;
	}
	if ((str_eq(cmd, "value") || str_eq(cmd, "notify")) && (a = word(&s)) && (b = word(&s))) {
		int n = hex_get(b, data, sizeof(data));
		if (n < 0) {
			line("err inval hex");
			return 0;
		}
		result(call(str_eq(cmd, "value") ? BT_OP_VALUE : BT_OP_NOTIFY, parse_dec(a), 0, 0, data, n));
		return 0;
	}
	if (str_eq(cmd, "adv") && (a = word(&s)) && (b = word(&s)) && (c = word(&s))) {
		int n = hex_get(a, data, 31), m = hex_get(b, data2, 31);
		if (n < 0 || m < 0) {
			line("err inval hex (31 octets au plus)");
			return 0;
		}
		memcpy(data + n, data2, (u64)m);
		result(call(BT_OP_ADV, (u64)n, (u64)m, parse_dec(c), data, n + m));
		return 0;
	}
	if (str_eq(cmd, "adv-on") || str_eq(cmd, "adv-off")) {
		result(call(BT_OP_ADV_ON, str_eq(cmd, "adv-on"), 0, 0, 0, 0));
		return 0;
	}
	if (str_eq(cmd, "disconnect")) {
		result(call(BT_OP_DISCONNECT, 0, 0, 0, 0, 0));
		return 0;
	}
	if (str_eq(cmd, "sim-connect")) {
		result(call(BT_OP_SIM, BT_SIM_CONNECT, 0, 0, 0, 0));
		return 0;
	}
	if (str_eq(cmd, "sim-disconnect")) {
		a = word(&s);
		result(call(BT_OP_SIM, BT_SIM_DISCONNECT, a ? parse_dec(a) : 0x13, 0, 0, 0));
		return 0;
	}
	if (str_eq(cmd, "sim-send") && (a = word(&s)) && (b = word(&s))) {
		int n = hex_get(b, data, sizeof(data));
		if (n < 0) {
			line("err inval hex");
			return 0;
		}
		result(call(BT_OP_SIM, BT_SIM_SEND, parse_dec(a), 0, data, n));
		return 0;
	}
	if (str_eq(cmd, "sim-recv") || str_eq(cmd, "sim-adv")) {
		static char t[1100];
		long r = call(BT_OP_SIM, str_eq(cmd, "sim-recv") ? BT_SIM_RECV : BT_SIM_ADV, 0, 0, 0, 0);
		if (r < 0 && str_eq(cmd, "sim-recv")) {
			line("err empty");
			return 0;
		}
		if (r < 0) {
			result(r);
			return 0;
		}
		u32 n = *(u32 *)((u8 *)cmsg + MSG_LEN);
		if (n > 464)
			n = 464;
		const u8 *d = (const u8 *)cmsg + MSG_DATA;
		int k;
		if (str_eq(cmd, "sim-recv")) {
			k = snprintf(t, sizeof(t), "ok %d ", (int)cmsg[2]);
			hex_put(t + k, d, (int)n);
		} else {
			int al = (int)cmsg[2];
			k = snprintf(t, sizeof(t), "ok %ld ", r);
			char *p = hex_put(t + k, d, al);
			*p++ = ' ';
			hex_put(p, d + al, (int)n - al);
		}
		line(t);
		return 0;
	}
	line("err inval commande");
	return 0;
}

int main(int argc, char **argv)
{
	chan = korin_sys2(SYS_SVC_OPEN, "bt", 3000);
	if (chan < 0) {
		err_puts("btdev : pas de service bt (btd ne tourne pas : pas de contrôleur Bluetooth ?)\n");
		return 2;
	}
	if (argc >= 2 && str_eq(argv[1], "status")) {
		status();
		return 0;
	}
	u8 *stack = ak_malloc(32768);
	if (!stack)
		return 1;
	korin_sys3(SYS_THREAD_CREATE, events, stack + 32768, 0);
	rd_init(&krt_in, 0);
	u64 len;
	char *l;
	while ((l = rd_line(&krt_in, &len))) {
		if (command(l))
			break;
	}
	if (claimed) {
		claimed = 0;
		call(BT_OP_RELEASE, 0, 0, 0, 0, 0);
	}
	mtx_lock(&out_lock);
	out_flush();
	_exit(0);
}
