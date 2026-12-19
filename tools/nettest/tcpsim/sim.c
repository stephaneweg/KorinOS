/* sim.c : banc de la pile TCP de netd sur l'hôte (Linux), sans Korin ni réseau.
 *
 * src/svc/netd/stack.c est compilé tel quel ; en face, un pair TCP simulé (comportement proche de Linux :
 * accusés toutes les 2 trames, SACK, RTO de 200 ms au moins) à travers un lien qui a un goulot (débit, file
 * d'attente à perte en queue), un délai et des pertes au hasard. Horloge simulée à la milliseconde ; les
 * minuteries de netd tournent toutes les 10 ms comme dans netd.c.
 *
 *   sim up   MBITS RTT_MS FILE_PKTS PERTE_PCT [SECONDES] [nosack]   Korin envoie (envoi d'un speedtest)
 *   sim down MBITS RTT_MS FILE_PKTS PERTE_PCT [SECONDES] [nosack]   Korin reçoit (téléchargement)
 *
 * nosack : le pair ne propose ni n'accepte SACK (comme avant ce banc). Construire : run.sh. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define getenv krt_getenv /* (korinrt.h a le sien) */
#include "netd.h"
#undef getenv

/* ---- ce que netd.c et le noyau donnent à stack.c */
static u64 now;
int net_from_lo;
u64 time_ms(void) { return now; }
void nl_take(void) {}
void nl_drop(void) {}
void thread_sleep(u64 ms) { (void)ms; }
u64 arch_counter(void) { return now * 7919 + 13; }
u8 *pmm_alloc_n(u64 pages) { u8 *p = aligned_alloc(4096, pages * 4096); memset(p, 0, pages * 4096); return p; }
void pmm_free_n(u8 *p, u64 pages) { (void)pages; free(p); }
int lo_put(const u8 *f, u64 l) { (void)f; (void)l; return 0; }
void ring_release(struct sock *s, int keep) { (void)s; (void)keep; }
long ak_puts(const char *s) { (void)s; return 0; }
long print_dec(long v) { (void)v; return 0; }
static u64 rnd_state = 0x9E3779B97F4A7C15ull;
static u64 rnd(void) { rnd_state ^= rnd_state << 13; rnd_state ^= rnd_state >> 7; rnd_state ^= rnd_state << 17; return rnd_state; }
long korin_sys6(long n, long a, long b, long c, long d, long e, long f)
{
	(void)c; (void)d; (void)e; (void)f;
	if (n == SYS_GETRANDOM) {
		u8 *p = (u8 *)a;
		for (long i = 0; i < b; i++)
			p[i] = (u8)rnd();
		return b;
	}
	return -1;
}

/* ---- liens : goulot (débit, file), délai, pertes */
#define PKT_MAX 1600
struct pkt { u64 t; u32 len; u8 d[PKT_MAX]; };
#define QN 8192
struct link {
	double rate;       /* octets par ms, 0 : sans limite */
	u32 qmax;          /* trames dans la file du goulot */
	u64 delay;         /* ms */
	double loss;       /* probabilité */
	double credit;
	struct pkt *q; u32 qh, qt;   /* file du goulot */
	struct pkt *w; u32 wh, wt;   /* en vol (délai) */
	u64 drops, lost, sent;
};
static void link_init(struct link *l, double mbits, u32 qmax, u64 delay, double loss)
{
	memset(l, 0, sizeof *l);
	l->rate = mbits * 1e6 / 8 / 1000;
	l->qmax = qmax;
	l->delay = delay;
	l->loss = loss;
	l->q = calloc(QN, sizeof(struct pkt));
	l->w = calloc(QN, sizeof(struct pkt));
}
static void link_put(struct link *l, const u8 *f, u32 len)
{
	l->sent++;
	if (l->loss > 0 && (double)(rnd() % 1000000) < l->loss * 1e6) {
		l->lost++;
		return;
	}
	if (!l->rate) {
		struct pkt *p = &l->w[l->wt++ % QN];
		p->t = now + l->delay; p->len = len; memcpy(p->d, f, len);
		return;
	}
	if (l->qt - l->qh >= l->qmax) {
		l->drops++;
		return;
	}
	struct pkt *p = &l->q[l->qt++ % QN];
	p->len = len; memcpy(p->d, f, len);
}
/* un tick : le goulot sert sa file, puis délivre ce qui est arrivé */
static void link_tick(struct link *l, void (*deliver)(u8 *, u32))
{
	if (l->rate) {
		l->credit += l->rate;
		while (l->qh != l->qt && l->credit >= l->q[l->qh % QN].len) {
			struct pkt *p = &l->q[l->qh++ % QN];
			l->credit -= p->len;
			struct pkt *o = &l->w[l->wt++ % QN];
			o->t = now + l->delay; o->len = p->len; memcpy(o->d, p->d, p->len);
		}
		if (l->qh == l->qt && l->credit > 1514)
			l->credit = 1514;
	}
	while (l->wh != l->wt && l->w[l->wh % QN].t <= now) {
		struct pkt *p = &l->w[l->wh++ % QN];
		deliver(p->d, p->len);
	}
}
static struct link k2p, p2k; /* Korin -> pair, pair -> Korin */

#define K_IP 0x0A000002u
#define P_IP 0x0A000001u
#define K_PORT 40000
#define P_PORT 5000
static const u8 P_MAC[6] = {2, 0, 0, 0, 0, 1};

int netif_send(const u8 *frame, u64 len) { link_put(&k2p, frame, (u32)len); return 1; }

/* ---- le pair */
#define MSS 1460
static int role_up;       /* 1 : Korin envoie, le pair reçoit */
static int peer_sack = 1; /* le pair propose SACK */
static int sack_on;       /* négocié */
static u32 p_iss = 1000000, p_irs, p_rcv_nxt;
static u32 k_shift;       /* décalage de fenêtre de Korin */
static int established;
/* réception (pair récepteur) */
#define OOO 512
static u32 ooo[OOO][2]; static int ooo_n; static int ooo_recent = -1;
static int unacked; static u64 delack_at;
/* émission (pair émetteur) : une case par trame de MSS octets */
#define SEGS (1u << 22)
static u8 *seg_st;        /* 0 pas envoyée, 1 envoyée, 2 SACK, 3 perdue, 4 renvoyée */
static u64 *seg_t;
static u32 una, nxt;      /* indices */
static double cwnd = 10, ssthresh = 1e9;
static int inrec; static u32 recover; static int dupacks;
static u64 srtt, rttvar, rto = 1000, rto_at;
static u64 k_wnd = 65535;
static u64 p_rtos, p_fr;

/* l'octet n° i du flux (vérifié à l'arrivée) */
static u8 pat(u64 i) { return (u8)(i * 7 + (i >> 11)); }

static void eth_ip(u8 *f, u32 tcplen)
{
	memcpy(f, &netdev_mac, 6);
	memcpy(f + 6, P_MAC, 6);
	st16be(f + 12, 0x0800);
	u8 *ip = f + 14;
	memset(ip, 0, 20);
	ip[0] = 0x45; st16be(ip + 2, 20 + tcplen); st16be(ip + 6, 0x4000); ip[8] = 64; ip[9] = 6;
	st32be(ip + 12, P_IP); st32be(ip + 16, K_IP);
	st16be(ip + 10, csum_fold(csum_add(ip, 20, 0)));
}
static void tcp_csum(u8 *t, u32 tl)
{
	u64 a = csum_add(t, tl, 0);
	a += (P_IP >> 16) + (P_IP & 0xFFFF) + (K_IP >> 16) + (K_IP & 0xFFFF) + 6 + tl;
	st16be(t + 16, csum_fold(a));
}
/* segment du pair : drapeaux, seq, données (taille), options */
static void p_send(u32 fl, u32 seq, u32 dlen, const u8 *opt, u32 optlen)
{
	static u8 f[PKT_MAX];
	u8 *t = f + 34;
	u32 hl = 20 + optlen;
	memset(t, 0, hl);
	st16be(t, P_PORT); st16be(t + 2, K_PORT); st32be(t + 4, seq); st32be(t + 8, p_rcv_nxt);
	t[12] = (u8)(hl << 2); t[13] = (u8)fl;
	st16be(t + 14, (fl & TH_SYN) ? 65535 : 65535); /* (fenêtre 65535 << 7 : 8 Mo) */
	if (optlen) memcpy(t + 20, opt, optlen);
	for (u32 k = 0; k < dlen; k++) t[hl + k] = pat((u32)(seq + k - p_iss - 1));
	tcp_csum(t, hl + dlen);
	eth_ip(f, hl + dlen);
	u32 n = 34 + hl + dlen;
	if (n < 60) { memset(f + n, 0, 60 - n); n = 60; }
	link_put(&p2k, f, n);
}
static void p_ack(void)
{
	u8 o[40]; u32 ol = 0;
	if (sack_on && ooo_n) {
		int nb = ooo_n < 4 ? ooo_n : 4, k = 0;
		o[0] = 1; o[1] = 1; o[2] = 5; o[3] = (u8)(2 + 8 * nb); ol = 4;
		int order[4];
		if (ooo_recent >= 0) order[k++] = ooo_recent;
		for (int i = ooo_n - 1; i >= 0 && k < nb; i--) if (i != ooo_recent) order[k++] = i;
		for (int i = 0; i < nb; i++) { st32be(o + ol, ooo[order[i]][0]); st32be(o + ol + 4, ooo[order[i]][1]); ol += 8; }
	}
	p_send(TH_ACK, p_iss + 1 + (role_up ? 0 : 0), 0, o, ol);
	unacked = 0; delack_at = 0;
}

static u64 k_rx_bytes, p_rx_bytes, bad_bytes;
static void peer_rx_data(u32 seq, u32 dlen, const u8 *d)
{
	if (!dlen) return;
	for (u32 k = 0; k < dlen; k++) /* chaque octet à sa place dans le flux */
		if (d[k] != pat((u32)(seq + k - p_irs - 1))) { bad_bytes++; break; }
	if (seq == p_rcv_nxt) {
		int had = ooo_n;
		p_rcv_nxt += dlen;
		for (int again = 1; again;) { /* fusion */
			again = 0;
			for (int i = 0; i < ooo_n; i++) {
				if ((i32)(ooo[i][0] - p_rcv_nxt) <= 0) {
					if ((i32)(ooo[i][1] - p_rcv_nxt) > 0) p_rcv_nxt = ooo[i][1];
					ooo[i][0] = ooo[ooo_n - 1][0]; ooo[i][1] = ooo[ooo_n - 1][1]; ooo_n--;
					if (ooo_recent == ooo_n) ooo_recent = i; else if (ooo_recent == i) ooo_recent = -1;
					again = 1; break;
				}
			}
		}
		if (had) { p_ack(); return; }
		if (++unacked >= 2) p_ack();
		else if (!delack_at) delack_at = now + 40;
		return;
	}
	if ((i32)(seq - p_rcv_nxt) < 0) { p_ack(); return; } /* doublon */
	u32 e = seq + dlen; /* hors ordre */
	for (int i = 0; i < ooo_n; i++) {
		if ((i32)(e - ooo[i][0]) < 0 || (i32)(ooo[i][1] - seq) < 0) continue;
		if ((i32)(seq - ooo[i][0]) < 0) ooo[i][0] = seq;
		if ((i32)(e - ooo[i][1]) > 0) ooo[i][1] = e;
		/* (plages devenues contiguës : fusion) */
		for (int j = 0; j < ooo_n; j++) {
			if (j == i || (i32)(ooo[i][1] - ooo[j][0]) < 0 || (i32)(ooo[j][1] - ooo[i][0]) < 0) continue;
			if ((i32)(ooo[j][0] - ooo[i][0]) < 0) ooo[i][0] = ooo[j][0];
			if ((i32)(ooo[j][1] - ooo[i][1]) > 0) ooo[i][1] = ooo[j][1];
			ooo[j][0] = ooo[ooo_n - 1][0]; ooo[j][1] = ooo[ooo_n - 1][1]; ooo_n--;
			if (i == ooo_n) i = j;
			break;
		}
		ooo_recent = i;
		p_ack();
		return;
	}
	if (ooo_n < OOO) { ooo[ooo_n][0] = seq; ooo[ooo_n][1] = e; ooo_recent = ooo_n++; }
	p_ack();
}

/* pair émetteur */
static u32 seg_seq(u32 i) { return p_iss + 1 + i * MSS; }
static void s_xmit(u32 i)
{
	p_send(TH_ACK, seg_seq(i), MSS, 0, 0);
	seg_t[i] = now;
	if (!rto_at) rto_at = now + rto;
}
static u32 pipe(void)
{
	u32 p = 0;
	for (u32 i = una; i < nxt; i++) if (seg_st[i] == 1 || seg_st[i] == 4) p++;
	return p;
}
static void s_output(void)
{
	if (!established) return;
	u32 p = pipe();
	if (!sack_on) /* NewReno : la trame perdue part tout de suite ; le vol se compte sans tableau, gonflé
		       * des accusés dupliqués */
		for (u32 i = una; i < nxt; i++)
			if (seg_st[i] == 3) { seg_st[i] = 4; s_xmit(i); }
	if (!sack_on)
		p = nxt - una > (u32)dupacks ? nxt - una - (u32)dupacks : 0;
	while (p < (u32)cwnd) {
		u32 i;
		for (i = una; i < nxt && seg_st[i] != 3; i++) {}
		if (i < nxt) { seg_st[i] = 4; s_xmit(i); p++; continue; }
		if ((u64)(nxt - una + 1) * MSS > (k_wnd << k_shift)) break;
		seg_st[nxt] = 1; s_xmit(nxt); nxt++; p++;
	}
}
static void s_mark_lost(void)
{
	if (!sack_on) return;
	/* RFC 6675 : perdue si au moins 3 trames SACK au-dessus */
	int above = 0;
	for (u32 i = nxt; i-- > una;) {
		if (seg_st[i] == 2) above++;
		else if (seg_st[i] == 1 && above >= 3) seg_st[i] = 3;
	}
}
static void s_enter_rec(void)
{
	if (inrec) return;
	inrec = 1; recover = nxt; p_fr++;
	ssthresh = cwnd / 2 < 2 ? 2 : cwnd / 2;
	cwnd = ssthresh;
}
static void peer_rx_ack(u8 *t, u32 hl, u32 ack, u32 dlen, u32 fl)
{
	(void)fl;
	k_wnd = ld16be(t + 14);
	u32 ai = (ack - (p_iss + 1)) / MSS;
	if ((i32)(ack - (p_iss + 1)) < 0) ai = 0;
	int newsack = 0;
	if (sack_on) for (u32 o = 20; o + 1 < hl;) {
		u8 k = t[o];
		if (k == 0) break;
		if (k == 1) { o++; continue; }
		u8 l = t[o + 1];
		if (l < 2) break;
		if (k == 5) for (u32 b = o + 2; b + 8 <= o + l; b += 8) {
			u32 l0 = ld32be(t + b), r0 = ld32be(t + b + 4);
			for (u32 i = una; i < nxt; i++)
				if ((i32)(seg_seq(i) - l0) >= 0 && (i32)(seg_seq(i) + MSS - r0) <= 0 && seg_st[i] != 2) { seg_st[i] = 2; newsack = 1; }
		}
		o += l;
	}
	if (ai > una && ai <= nxt) {
		u32 acked = ai - una;
		if (seg_st[ai - 1] == 1 && !inrec) { /* RTT */
			u64 r = now - seg_t[ai - 1];
			if (!srtt) { srtt = r; rttvar = r / 2; }
			else { u64 d = r > srtt ? r - srtt : srtt - r; rttvar = (3 * rttvar + d) / 4; srtt = (7 * srtt + r) / 8; }
			rto = srtt + 4 * rttvar; if (rto < 200 + srtt) rto = 200 + srtt;
		}
		una = ai; dupacks = 0;
		rto_at = una < nxt ? now + rto : 0;
		if (inrec) {
			if ((i32)(una - recover) >= 0) { inrec = 0; cwnd = ssthresh; }
			else if (!sack_on && seg_st[una] != 2) seg_st[una] = 3; /* NewReno : trou suivant */
		} else if (cwnd < ssthresh) cwnd += acked;
		else cwnd += (double)acked / cwnd;
	} else if (ai == una && !dlen && una < nxt) {
		dupacks++;
		if (!sack_on && dupacks == 3 && !inrec) { seg_st[una] = 3; s_enter_rec(); }
	}
	if (newsack || dupacks >= 3) {
		s_mark_lost();
		for (u32 i = una; i < nxt; i++) if (seg_st[i] == 3) { s_enter_rec(); break; }
	}
	s_output();
}

static void peer_input(u8 *f, u32 len)
{
	if (len < 14) return;
	if (ld16be(f + 12) == 0x0806) return;
	u8 *ip = f + 14;
	u32 tot = ld16be(ip + 2);
	u8 *t = ip + 20;
	u32 tl = tot - 20, hl = (u32)(t[12] >> 4) << 2;
	u32 fl = t[13], seq = ld32be(t + 4), ack = ld32be(t + 8), dlen = tl - hl;
	if (fl & TH_SYN) { /* SYN de Korin : SYN-ACK */
		p_irs = seq; p_rcv_nxt = seq + 1;
		int ksack = 0;
		for (u32 o = 20; o + 1 < hl;) {
			u8 k = t[o];
			if (k == 0) break;
			if (k == 1) { o++; continue; }
			u8 l = t[o + 1];
			if (l < 2) break;
			if (k == 3) k_shift = t[o + 2];
			if (k == 4) ksack = 1;
			o += l;
		}
		sack_on = ksack && peer_sack;
		u8 o[12] = {2, 4, MSS >> 8, MSS & 0xFF, 1, 3, 3, 7};
		u32 ol = 8;
		if (sack_on) { o[8] = 1; o[9] = 1; o[10] = 4; o[11] = 2; ol = 12; }
		p_send(TH_SYN | TH_ACK, p_iss, 0, o, ol);
		return;
	}
	if (!established && (fl & TH_ACK) && ack == p_iss + 1) {
		established = 1;
		s_output();
	}
	if (role_up) {
		peer_rx_data(seq, dlen, t + hl);
		p_rx_bytes = p_rcv_nxt - p_irs - 1;
	} else if (fl & TH_ACK) {
		peer_rx_ack(t, hl, ack, dlen, fl);
	}
}
static void peer_tick(void)
{
	if (delack_at && now >= delack_at) p_ack();
	if (!role_up && rto_at && now >= rto_at) {
		p_rtos++;
		ssthresh = cwnd / 2 < 2 ? 2 : cwnd / 2;
		cwnd = 1;
		for (u32 i = una; i < nxt; i++) if (seg_st[i] != 2) seg_st[i] = 3;
		inrec = 1; recover = nxt;
		rto = rto * 2 > 60000 ? 60000 : rto * 2;
		rto_at = now + rto;
		s_output();
	}
}

static void k_input(u8 *f, u32 len) { net_input(f, len); }

int main(int argc, char **argv)
{
	if (argc < 6) {
		fprintf(stderr, "sim up|down MBITS RTT_MS FILE_PKTS PERTE_PCT [SECONDES] [nosack]\n");
		return 2;
	}
	role_up = !strcmp(argv[1], "up");
	double mb = atof(argv[2]);
	u64 rtt = (u64)atoi(argv[3]);
	u32 qp = (u32)atoi(argv[4]);
	double loss = atof(argv[5]) / 100;
	u64 secs = argc > 6 ? (u64)atoi(argv[6]) : 30;
	if (argc > 7 && !strcmp(argv[7], "nosack")) peer_sack = 0;
	if (getenv("SEED")) rnd_state ^= (u64)atoll(getenv("SEED")) * 0x2545F4914F6CDD1Dull;
	/* le goulot dans le sens des données ; les accusés passent sans limite (pertes seulement) */
	if (role_up) {
		link_init(&k2p, mb, qp, rtt / 2, loss);
		link_init(&p2k, 0, 0, rtt / 2, loss);
	} else {
		link_init(&p2k, mb, qp, rtt / 2, loss);
		link_init(&k2p, 0, 0, rtt / 2, loss);
	}
	seg_st = calloc(SEGS, 1);
	seg_t = calloc(SEGS, sizeof(u64));
	net_txbuf = pmm_alloc_n(1);
	netdev_mac = 0x020000000002ull;
	net_ip = K_IP; net_mask = 0xFFFFFF00; net_gw = P_IP; netdev_up = 1; dhcp_state = DHCP_BOUND;
	now = 1000;
	{ /* ARP : le pair demande notre adresse, Korin apprend la sienne */
		u8 a[60] = {0};
		memset(a, 0xFF, 6); memcpy(a + 6, P_MAC, 6); st16be(a + 12, 0x0806);
		st16be(a + 14, 1); st16be(a + 16, 0x0800); st16be(a + 18, 0x0604); st16be(a + 20, 1);
		memcpy(a + 22, P_MAC, 6); st32be(a + 28, P_IP); st32be(a + 38, K_IP);
		net_input(a, 60);
	}
	struct sock *s = sock_alloc();
	sk_alloc_rings(s, 1);
	s->type = SOCK_TCP; s->rto = 1000; s->mss = 536; /* (comme op_socket) */
	s->rip = P_IP; s->rport = P_PORT; s->lport = K_PORT;
	s->iss = tcp_iss(0); s->snd_una = s->iss; s->snd_nxt = s->iss + 1; s->state = TCP_SYN_SENT;
	tcp_send(s, TH_SYN, s->iss, 0);
	tcp_arm_rtx(s);
	u64 start = now, end = now + secs * 1000, mark = 0, at5 = 0;
	u32 k_rcv0 = 0;
	for (; now < end; now++) {
		link_tick(&k2p, peer_input);
		link_tick(&p2k, k_input);
		peer_tick();
		if (s->state == TCP_ESTAB) {
			if (!k_rcv0) k_rcv0 = s->rcv_nxt;
			if (role_up) { /* l'app remplit l'anneau d'émission */
				for (u64 i = s->txhead; i < s->txtail + SK_RING; i++)
					s->txbuf[i & (SK_RING - 1)] = pat(i);
				s->txhead = s->txtail + SK_RING;
				tcp_output(s);
			} else { /* l'app lit tout */
				for (u64 i = s->rxtail; i < s->rxhead; i++)
					if (s->rxbuf[i & (SK_RING - 1)] != pat(i)) { bad_bytes++; break; }
				k_rx_bytes += s->rxhead - s->rxtail;
				int was_small = sk_rx_free(s) < SK_RING / 2;
				s->rxtail = s->rxhead;
				if (was_small) tcp_send_ack(s);
			}
		}
		if (now >= net_next_timer) { net_next_timer = now + 10; tcp_timers(); }
		if (now - start == 5000) at5 = role_up ? p_rx_bytes : k_rx_bytes;
		if (getenv("TRACE") && now - start >= mark) {
			mark += getenv("TRACE")[0] > '1' ? (u64)atoi(getenv("TRACE")) : 1000;
			fprintf(stderr, "t=%2llus  %s %8.2f Mo  cwnd %llu ssth %llu inrec %llu rto %llu srtt %llu  file %u\n",
				(unsigned long long)((now - start) / 1000), role_up ? "reçu" : "lu",
				(role_up ? p_rx_bytes : k_rx_bytes) / 1e6, (unsigned long long)s->cwnd,
				(unsigned long long)s->ssthresh, (unsigned long long)s->inrec, (unsigned long long)s->rto,
				(unsigned long long)s->srtt, role_up ? k2p.qt - k2p.qh : p2k.qt - p2k.qh);
#ifdef SACK_MAX
			if (getenv("TRACE2")) {
				fprintf(stderr, "    vol %u  sk_n %u", s->snd_nxt - s->snd_una, s->sk_n);
				for (u32 i = 0; i < s->sk_n; i++)
					fprintf(stderr, " [%u,%u[", s->sk[i][0] - s->snd_una, s->sk[i][1] - s->snd_una);
				fprintf(stderr, "  rtx_hi %d lost_hi %d  pair ooo %d\n", (int)(s->rtx_hi - s->snd_una),
					(int)(s->lost_hi - s->snd_una), ooo_n);
			}
#endif
		}
	}
	u64 tot = role_up ? p_rx_bytes : k_rx_bytes;
	double mbits = (double)(tot - at5) * 8 / ((secs - 5) * 1e3) / 1e3;
	double all = (double)tot * 8 / (secs * 1e3) / 1e3;
	printf("%-4s %6.1f Mb/s goulot, RTT %3llu ms, file %3u, pertes %.2f %%, SACK %s : %7.2f Mb/s (dès 0 s : %7.2f)"
	       "  (RTO %llu, rapides %llu, sondes %llu ; goulot jeté %llu, pertes %llu ; pair RTO %llu FR %llu)\n",
	       argv[1], mb, (unsigned long long)rtt, qp, loss * 100, sack_on ? "oui" : "non", mbits, all,
	       (unsigned long long)net_st[1], (unsigned long long)net_st[4], (unsigned long long)net_st[5],
	       (unsigned long long)(k2p.drops + p2k.drops), (unsigned long long)(k2p.lost + p2k.lost),
	       (unsigned long long)p_rtos, (unsigned long long)p_fr);
	if (bad_bytes) {
		printf("ERREUR : %llu lectures avec des octets faux\n", (unsigned long long)bad_bytes);
		return 1;
	}
	return 0;
}
