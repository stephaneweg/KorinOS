/* btsim.c - contrôleur Bluetooth LE simulé (voir btsim.h). */
#include "btsim.h"
#include "bthost.h"

#define CPY(d, s, n) __builtin_memcpy((d), (s), (size_t)(n))
#define SET(d, v, n) __builtin_memset((d), (v), (size_t)(n))

static void put16(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}

static uint16_t get16(const uint8_t *p)
{
	return (uint16_t)(p[0] | p[1] << 8);
}

static void push(struct btsim *s, int type, const uint8_t *p, int n)
{
	if (s->out_count == BTSIM_OUT || n > BTSIM_PKT) {
		s->overflow++;
		return;
	}
	struct btsim_pkt *k = &s->out[(s->out_head + s->out_count) % BTSIM_OUT];
	k->type = (uint8_t)type;
	k->len = (uint16_t)n;
	CPY(k->p, p, n);
	s->out_count++;
}

void btsim_event(struct btsim *s, uint8_t code, const uint8_t *p, int n)
{
	uint8_t b[2 + 255];
	b[0] = code;
	b[1] = (uint8_t)n;
	CPY(b + 2, p, n);
	push(s, BT_PKT_EVT, b, 2 + n);
}

static void complete(struct btsim *s, uint16_t op, const uint8_t *r, int n)
{
	uint8_t b[3 + 64];
	b[0] = 1; /* crédits */
	put16(b + 1, op);
	CPY(b + 3, r, n);
	btsim_event(s, 0x0E, b, 3 + n);
}

static void status(struct btsim *s, uint16_t op, uint8_t st)
{
	uint8_t b[4] = {st, 1, 0, 0};
	put16(b + 2, op);
	btsim_event(s, 0x0F, b, 4);
}

void btsim_init(struct btsim *s)
{
	SET(s, 0, sizeof(*s));
	s->acl_mtu = 27;
	s->acl_total = 4;
	s->public_addr = 1;
	s->le_buffers = 1;
	s->conn = 0xFFFF;
	s->disconnect_reason = -1;
	static const uint8_t a[6] = {0x66, 0x55, 0x44, 0x33, 0x22, 0x11};
	CPY(s->addr, a, 6);
}

static void flush_completed(struct btsim *s)
{
	if (!s->ack_count || s->hold_completed)
		return;
	uint8_t b[5] = {1, 0, 0, 0, 0};
	put16(b + 1, s->conn == 0xFFFF ? 0x0040 : s->conn);
	put16(b + 3, s->ack_count);
	s->acl_inflight -= s->ack_count;
	s->ack_count = 0;
	btsim_event(s, 0x13, b, 5);
}

void btsim_release(struct btsim *s)
{
	s->hold_completed = 0;
	flush_completed(s);
}

static void command(struct btsim *s, const uint8_t *p, int n)
{
	if (n < 3 || p[2] + 3 != n)
		return;
	uint16_t op = get16(p);
	const uint8_t *q = p + 3;
	int k = p[2];
	uint8_t r[16];
	s->n_cmd++;
	if (s->silent)
		return;
	if (s->fail_op_hi == (op >> 8) && s->fail_op_lo == (uint8_t)op && op) {
		r[0] = 0x0C; /* Command Disallowed */
		complete(s, op, r, 1);
		return;
	}
	SET(r, 0, sizeof(r));
	switch (op) {
	case 0x0C03: /* Reset */
		s->reset_seen++;
		s->adv_enabled = 0;
		complete(s, op, r, 1);
		return;
	case 0x1001: /* Read Local Version */
		r[1] = 0x0B; /* 5.2 */
		put16(r + 5, 0x0002); /* Intel */
		complete(s, op, r, 9);
		return;
	case 0x1009: /* Read BD_ADDR */
		if (s->public_addr)
			CPY(r + 1, s->addr, 6);
		complete(s, op, r, 7);
		return;
	case 0x1005: /* Read Buffer Size */
		put16(r + 1, s->acl_mtu);
		r[3] = 64;
		put16(r + 4, s->acl_total);
		put16(r + 6, 8);
		complete(s, op, r, 8);
		return;
	case 0x2002: /* LE Read Buffer Size */
		if (s->le_buffers) {
			put16(r + 1, s->acl_mtu);
			r[3] = s->acl_total;
		}
		complete(s, op, r, 4);
		return;
	case 0x2005: /* LE Set Random Address */
		if (k == 6)
			CPY(s->random_addr, q, 6);
		complete(s, op, r, 1);
		return;
	case 0x2006: /* LE Set Advertising Parameters */
		if (s->adv_enabled) {
			r[0] = 0x0C;
		} else if (k == 15) {
			CPY(s->adv_params, q, 15);
		}
		complete(s, op, r, 1);
		return;
	case 0x2008: /* LE Set Advertising Data */
	case 0x2009: /* LE Set Scan Response Data */
		if (k == 32 && q[0] <= 31) {
			if (op == 0x2008) {
				s->adv_len = q[0];
				CPY(s->adv_data, q + 1, q[0]);
			} else {
				s->rsp_len = q[0];
				CPY(s->rsp_data, q + 1, q[0]);
			}
		} else {
			r[0] = 0x12; /* Invalid HCI Command Parameters */
		}
		complete(s, op, r, 1);
		return;
	case 0x200A: /* LE Set Advertising Enable */
		if (k == 1) {
			if (q[0] && s->conn != 0xFFFF)
				r[0] = 0x0C; /* une seule connexion simulée */
			else
				s->adv_enabled = q[0];
		}
		complete(s, op, r, 1);
		return;
	case 0x201B: /* LE LTK Negative Reply */
		if (k == 2)
			s->last_ltk_neg = get16(q);
		r[1] = q[0];
		r[2] = q[1];
		complete(s, op, r, 3);
		return;
	case 0x2020: /* LE Remote Connection Parameter Request Reply */
		if (k == 14)
			s->last_param_reply = get16(q);
		r[1] = q[0];
		r[2] = q[1];
		complete(s, op, r, 3);
		return;
	case 0x0406: /* Disconnect */
		if (s->conn == 0xFFFF || k != 3 || get16(q) != s->conn) {
			status(s, op, 0x02); /* Unknown Connection Identifier */
			return;
		}
		status(s, op, 0);
		s->disconnect_reason = q[2];
		{
			uint8_t e[4] = {0, 0, 0, 0x16}; /* Connection Terminated By Local Host */
			put16(e + 1, s->conn);
			s->conn = 0xFFFF;
			s->ack_count = 0;
			s->acl_inflight = 0;
			btsim_event(s, 0x05, e, 4);
		}
		return;
	default: /* masques, LE Host Supported... : acceptés */
		complete(s, op, r, 1);
		return;
	}
}

static void acl(struct btsim *s, const uint8_t *p, int n)
{
	if (n < 4)
		return;
	s->n_acl_from_host++;
	uint16_t hf = get16(p), dl = get16(p + 2);
	if (dl + 4 != n || dl > s->acl_mtu || (hf & 0x0FFF) != s->conn) {
		s->bad_acl++;
		return;
	}
	s->acl_inflight++;
	if ((uint32_t)s->acl_inflight > s->max_inflight_seen)
		s->max_inflight_seen = (uint32_t)s->acl_inflight;
	if (s->acl_inflight > s->acl_total)
		s->bad_acl++; /* l'hôte a dépassé ses crédits */
	s->ack_count++;
	int pb = (hf >> 12) & 3;
	const uint8_t *d = p + 4;
	if (pb != 1) {
		if (s->rx_want)
			s->bad_acl++; /* nouvelle PDU avant la fin de la précédente */
		s->rx_len = 0;
		s->rx_want = dl >= 2 ? get16(d) + 4 : 0;
	} else if (!s->rx_want) {
		s->bad_acl++;
		return;
	}
	if (s->rx_len + dl > (int)sizeof(s->rx) || s->rx_len + dl > s->rx_want) {
		s->bad_acl++;
		s->rx_want = 0;
		return;
	}
	CPY(s->rx + s->rx_len, d, dl);
	s->rx_len += dl;
	if (s->rx_len == s->rx_want) {
		s->rx_want = 0;
		if (s->pdu_count < BTSIM_RX) {
			struct btsim_pdu *u = &s->pdus[(s->pdu_head + s->pdu_count) % BTSIM_RX];
			u->cid = get16(s->rx + 2);
			u->len = (uint16_t)(s->rx_len - 4);
			CPY(u->p, s->rx + 4, u->len);
			s->pdu_count++;
		} else {
			s->overflow++;
		}
	}
	flush_completed(s);
}

void btsim_from_host(struct btsim *s, int type, const uint8_t *p, int n)
{
	if (type == BT_PKT_CMD)
		command(s, p, n);
	else if (type == BT_PKT_ACL)
		acl(s, p, n);
}

int btsim_poll(struct btsim *s, int *type, uint8_t *buf, int cap)
{
	if (!s->out_count)
		return 0;
	struct btsim_pkt *k = &s->out[s->out_head];
	if (k->len > cap)
		return 0;
	*type = k->type;
	CPY(buf, k->p, k->len);
	s->out_head = (s->out_head + 1) % BTSIM_OUT;
	s->out_count--;
	return k->len;
}

int btsim_connect(struct btsim *s, const uint8_t peer[6])
{
	if (!s->adv_enabled || s->conn != 0xFFFF)
		return -1;
	s->conn = 0x0040;
	s->adv_enabled = 0;
	s->rx_len = s->rx_want = 0;
	s->pdu_count = s->pdu_head = 0;
	s->disconnect_reason = -1;
	uint8_t e[19];
	SET(e, 0, sizeof(e));
	e[0] = 0x01; /* sous-événement LE Connection Complete */
	e[1] = 0; /* statut */
	put16(e + 2, s->conn);
	e[4] = 1; /* rôle : périphérique */
	e[5] = 1; /* adresse du central : aléatoire */
	CPY(e + 6, peer, 6);
	put16(e + 12, 24); /* intervalle 30 ms */
	put16(e + 14, 0);
	put16(e + 16, 400);
	e[18] = 0;
	btsim_event(s, 0x3E, e, 19);
	return 0;
}

int btsim_disconnect(struct btsim *s, int reason)
{
	if (s->conn == 0xFFFF)
		return -1;
	uint8_t e[4] = {0, 0, 0, (uint8_t)reason};
	put16(e + 1, s->conn);
	s->conn = 0xFFFF;
	s->ack_count = 0;
	s->acl_inflight = 0;
	btsim_event(s, 0x05, e, 4);
	return 0;
}

int btsim_send(struct btsim *s, uint16_t cid, const uint8_t *p, int n, int frag)
{
	if (s->conn == 0xFFFF)
		return -1;
	if (frag <= 0 || frag > s->acl_mtu)
		frag = s->acl_mtu;
	if (frag > 251)
		frag = 251;
	uint8_t pdu[1100];
	if (n + 4 > (int)sizeof(pdu))
		return -1;
	put16(pdu, (uint16_t)n);
	put16(pdu + 2, cid);
	CPY(pdu + 4, p, n);
	int total = n + 4, off = 0;
	while (off < total) {
		int k = total - off > frag ? frag : total - off;
		uint8_t b[4 + 256];
		put16(b, (uint16_t)(s->conn | (off ? 0x1000 : 0x2000))); /* 10 : premier, vidable (du contrôleur) */
		put16(b + 2, (uint16_t)k);
		CPY(b + 4, pdu + off, k);
		push(s, BT_PKT_ACL, b, 4 + k);
		off += k;
	}
	return 0;
}

int btsim_recv(struct btsim *s, uint16_t *cid, uint8_t *buf, int cap)
{
	if (!s->pdu_count)
		return -1;
	struct btsim_pdu *u = &s->pdus[s->pdu_head];
	int n = u->len > cap ? cap : u->len;
	*cid = u->cid;
	CPY(buf, u->p, n);
	s->pdu_head = (s->pdu_head + 1) % BTSIM_RX;
	s->pdu_count--;
	return n;
}
