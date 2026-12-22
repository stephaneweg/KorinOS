/* bthost.c - hôte Bluetooth LE minimal, rôle périphérique (voir bthost.h). */
#include "bthost.h"

#define CPY(d, s, n) __builtin_memcpy((d), (s), (size_t)(n))
#define SET(d, v, n) __builtin_memset((d), (v), (size_t)(n))

/* types d'attributs */
enum { BT_K_SERVICE = 1, BT_K_DECL, BT_K_VALUE, BT_K_CCCD };

/* opcodes HCI (OGF << 10 | OCF) */
#define OP_DISCONNECT 0x0406
#define OP_SET_EVENT_MASK 0x0C01
#define OP_RESET 0x0C03
#define OP_WRITE_LE_HOST 0x0C6D
#define OP_READ_LOCAL_VERSION 0x1001
#define OP_READ_BUFFER_SIZE 0x1005
#define OP_READ_BD_ADDR 0x1009
#define OP_LE_SET_EVENT_MASK 0x2001
#define OP_LE_READ_BUFFER_SIZE 0x2002
#define OP_LE_SET_RANDOM_ADDR 0x2005
#define OP_LE_SET_ADV_PARAMS 0x2006
#define OP_LE_SET_ADV_DATA 0x2008
#define OP_LE_SET_SCAN_RSP 0x2009
#define OP_LE_SET_ADV_ENABLE 0x200A
#define OP_LE_LTK_NEG_REPLY 0x201B
#define OP_LE_CONN_PARAM_REPLY 0x2020

/* ATT (Core vol. 3 F 3.4.8) */
#define ATT_ERROR_RSP 0x01
#define ATT_MTU_REQ 0x02
#define ATT_MTU_RSP 0x03
#define ATT_FIND_INFO_REQ 0x04
#define ATT_FIND_INFO_RSP 0x05
#define ATT_FIND_BY_TYPE_REQ 0x06
#define ATT_FIND_BY_TYPE_RSP 0x07
#define ATT_READ_BY_TYPE_REQ 0x08
#define ATT_READ_BY_TYPE_RSP 0x09
#define ATT_READ_REQ 0x0A
#define ATT_READ_RSP 0x0B
#define ATT_READ_BLOB_REQ 0x0C
#define ATT_READ_BLOB_RSP 0x0D
#define ATT_READ_GROUP_REQ 0x10
#define ATT_READ_GROUP_RSP 0x11
#define ATT_WRITE_REQ 0x12
#define ATT_WRITE_RSP 0x13
#define ATT_PREP_WRITE_REQ 0x16
#define ATT_PREP_WRITE_RSP 0x17
#define ATT_EXEC_WRITE_REQ 0x18
#define ATT_EXEC_WRITE_RSP 0x19
#define ATT_NOTIFY 0x1B
#define ATT_CONFIRM 0x1E
#define ATT_WRITE_CMD 0x52

#define ATT_E_INVALID_HANDLE 0x01
#define ATT_E_READ_NOT_PERMITTED 0x02
#define ATT_E_WRITE_NOT_PERMITTED 0x03
#define ATT_E_INVALID_PDU 0x04
#define ATT_E_REQ_NOT_SUPPORTED 0x06
#define ATT_E_INVALID_OFFSET 0x07
#define ATT_E_PREPARE_QUEUE_FULL 0x09
#define ATT_E_NOT_FOUND 0x0A
#define ATT_E_INVALID_LEN 0x0D
#define ATT_E_UNSUPPORTED_GROUP 0x10

/* canaux L2CAP fixes */
#define CID_ATT 4
#define CID_SIG 5
#define CID_SMP 6

#define CMD_TIMEOUT_MS 5000

/* ---- petits outils ---- */

void bthost_put16(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}

uint16_t bthost_get16(const uint8_t *p)
{
	return (uint16_t)(p[0] | p[1] << 8);
}

static void logs(struct bt_host *h, const char *m)
{
	if (h->ops.log)
		h->ops.log(h->ops.ctx, m);
}

static uint64_t now(struct bt_host *h)
{
	return h->ops.now_ms ? h->ops.now_ms(h->ops.ctx) : 0;
}

static void uuid16(struct bt_uuid *u, uint16_t v)
{
	SET(u, 0, sizeof(*u));
	u->len = 2;
	bthost_put16(u->b, v);
}

static int uuid_eq(const struct bt_uuid *a, const struct bt_uuid *b)
{
	static const uint8_t base[16] = {0xFB, 0x34, 0x9B, 0x5F, 0x80, 0x00, 0x00, 0x80,
					 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
	if (a->len == b->len)
		return !__builtin_memcmp(a->b, b->b, a->len);
	/* 16 bits contre 128 bits : base Bluetooth 0000xxxx-0000-1000-8000-00805F9B34FB */
	const struct bt_uuid *s = a->len == 2 ? a : b, *l = a->len == 2 ? b : a;
	if (s->len != 2 || l->len != 16)
		return 0;
	if (__builtin_memcmp(l->b, base, 12) || l->b[14] || l->b[15])
		return 0;
	return l->b[12] == s->b[0] && l->b[13] == s->b[1];
}

static int hexval(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	c = (char)(c | 0x20);
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	return -1;
}

int bt_uuid_parse(struct bt_uuid *u, const char *t)
{
	uint8_t be[16];
	int n = 0;
	for (; *t && n < 32; t++) {
		if (*t == '-')
			continue;
		int v = hexval(*t);
		if (v < 0)
			return BT_EINVAL;
		if (n & 1)
			be[n >> 1] = (uint8_t)(be[n >> 1] | v);
		else
			be[n >> 1] = (uint8_t)(v << 4);
		n++;
	}
	if (*t || (n != 4 && n != 32))
		return BT_EINVAL;
	SET(u, 0, sizeof(*u));
	u->len = (uint8_t)(n / 2);
	for (int i = 0; i < u->len; i++) /* texte gros-boutiste -> fil petit-boutiste */
		u->b[i] = be[u->len - 1 - i];
	return BT_OK;
}

/* ---- commandes HCI ---- */

static void cmd(struct bt_host *h, uint16_t op, const uint8_t *p, int n)
{
	if (h->cmd_count == BT_CMD_QUEUE || n > 255) {
		if (h->ops.on_error)
			h->ops.on_error(h->ops.ctx, "file des commandes HCI pleine", op);
		return;
	}
	int i = (h->cmd_head + h->cmd_count) % BT_CMD_QUEUE;
	uint8_t *b = h->cmd_buf[i];
	bthost_put16(b, op);
	b[2] = (uint8_t)n;
	if (n)
		CPY(b + 3, p, n);
	h->cmd_len[i] = (uint16_t)(3 + n);
	h->cmd_count++;
}

static void cmd_pump(struct bt_host *h)
{
	while (h->cmd_count && h->cmd_credits > 0 && !h->cmd_inflight) {
		uint8_t *b = h->cmd_buf[h->cmd_head];
		int n = h->cmd_len[h->cmd_head];
		h->cmd_inflight = bthost_get16(b);
		h->cmd_sent_ms = now(h);
		h->cmd_credits--;
		h->n_cmd++;
		h->ops.send(h->ops.ctx, BT_PKT_CMD, b, n);
		h->cmd_head = (h->cmd_head + 1) % BT_CMD_QUEUE;
		h->cmd_count--;
	}
}

/* ---- annonce ---- */

static void adv_apply(struct bt_host *h)
{
	if (h->state != BT_ST_READY || h->conn != 0xFFFF)
		return;
	if (h->adv_dirty) {
		uint8_t b[32];
		if (h->adv_on) { /* les paramètres ne changent qu'annonce arrêtée */
			b[0] = 0;
			cmd(h, OP_LE_SET_ADV_ENABLE, b, 1);
			h->adv_on = 0;
		}
		uint8_t p[15];
		SET(p, 0, sizeof(p));
		bthost_put16(p, h->adv_interval);
		bthost_put16(p + 2, (uint16_t)(h->adv_interval + 32)); /* + 20 ms */
		p[4] = 0x00; /* ADV_IND : connectable, scannable, non dirigée */
		p[5] = (uint8_t)(h->random_addr ? 1 : 0);
		p[13] = 0x07; /* les trois canaux */
		p[14] = 0x00; /* pas de filtre */
		cmd(h, OP_LE_SET_ADV_PARAMS, p, 15);
		SET(b, 0, sizeof(b));
		b[0] = h->adv_len;
		CPY(b + 1, h->adv_data, h->adv_len);
		cmd(h, OP_LE_SET_ADV_DATA, b, 32);
		SET(b, 0, sizeof(b));
		b[0] = h->rsp_len;
		CPY(b + 1, h->rsp_data, h->rsp_len);
		cmd(h, OP_LE_SET_SCAN_RSP, b, 32);
		h->adv_dirty = 0;
	}
	if (h->adv_wanted != h->adv_on) {
		uint8_t b = (uint8_t)(h->adv_wanted ? 1 : 0);
		cmd(h, OP_LE_SET_ADV_ENABLE, &b, 1);
		h->adv_on = h->adv_wanted;
	}
}

int bthost_adv(struct bt_host *h, const uint8_t *adv, int adv_len, const uint8_t *rsp, int rsp_len,
	       int interval_ms)
{
	if (adv_len < 0 || adv_len > 31 || rsp_len < 0 || rsp_len > 31)
		return BT_EINVAL;
	if (interval_ms < 20)
		interval_ms = 20;
	if (interval_ms > 10240)
		interval_ms = 10240;
	CPY(h->adv_data, adv, adv_len);
	CPY(h->rsp_data, rsp, rsp_len);
	h->adv_len = (uint8_t)adv_len;
	h->rsp_len = (uint8_t)rsp_len;
	h->adv_interval = (uint16_t)(interval_ms * 8 / 5);
	h->adv_dirty = 1;
	adv_apply(h);
	return BT_OK;
}

int bthost_adv_enable(struct bt_host *h, int on)
{
	h->adv_wanted = on ? 1 : 0;
	adv_apply(h);
	return BT_OK;
}

/* ---- base GATT ---- */

static struct bt_attr *attr_add(struct bt_host *h, int kind, const struct bt_uuid *type, int cap)
{
	if (h->nattr == BT_ATTR_MAX || h->pool_used + cap > BT_POOL)
		return 0;
	struct bt_attr *a = &h->attr[h->nattr];
	SET(a, 0, sizeof(*a));
	a->handle = (uint16_t)(h->nattr + 1);
	a->kind = (uint8_t)kind;
	a->type = *type;
	a->off = h->pool_used;
	a->cap = (uint16_t)cap;
	h->pool_used = (uint16_t)(h->pool_used + cap);
	h->nattr++;
	/* le service qui le contient finit ici */
	for (int i = h->nattr - 1; i >= 0; i--)
		if (h->attr[i].kind == BT_K_SERVICE) {
			h->attr[i].end = a->handle;
			break;
		}
	return a;
}

static uint8_t *val(struct bt_host *h, struct bt_attr *a)
{
	return h->pool + a->off;
}

static int add_service(struct bt_host *h, const struct bt_uuid *u)
{
	struct bt_uuid t;
	uuid16(&t, 0x2800);
	struct bt_attr *a = attr_add(h, BT_K_SERVICE, &t, u->len);
	if (!a)
		return BT_ENOSPC;
	CPY(val(h, a), u->b, u->len);
	a->len = u->len;
	a->end = a->handle;
	return a->handle;
}

static int add_char(struct bt_host *h, const struct bt_uuid *u, int props, int cap)
{
	struct bt_uuid t;
	uuid16(&t, 0x2803);
	if (cap < 0 || cap > BT_VALUE_MAX)
		return BT_EINVAL;
	struct bt_attr *d = attr_add(h, BT_K_DECL, &t, 3 + u->len);
	if (!d)
		return BT_ENOSPC;
	struct bt_attr *v = attr_add(h, BT_K_VALUE, u, cap);
	if (!v)
		return BT_ENOSPC;
	uint8_t *p = val(h, d);
	p[0] = (uint8_t)props;
	bthost_put16(p + 1, v->handle);
	CPY(p + 3, u->b, u->len);
	d->len = (uint16_t)(3 + u->len);
	d->props = v->props = (uint8_t)props;
	if (props & (BT_PROP_NOTIFY | BT_PROP_INDICATE)) {
		uuid16(&t, 0x2902);
		struct bt_attr *c = attr_add(h, BT_K_CCCD, &t, 2);
		if (!c)
			return BT_ENOSPC;
		c->props = (uint8_t)props;
		c->len = 2;
	}
	return v->handle;
}

static void gatt_base(struct bt_host *h)
{
	struct bt_uuid u;
	h->nattr = 0;
	h->pool_used = 0;
	uuid16(&u, 0x1800); /* GAP */
	add_service(h, &u);
	uuid16(&u, 0x2A00); /* nom */
	h->name_handle = (uint16_t)add_char(h, &u, BT_PROP_READ, 64);
	uuid16(&u, 0x2A01); /* apparence : inconnue (0) */
	int ap = add_char(h, &u, BT_PROP_READ, 2);
	if (ap > 0)
		h->attr[ap - 1].len = 2;
	uuid16(&u, 0x1801); /* GATT, sans « Service Changed » : la base ne change pas en connexion */
	add_service(h, &u);
	h->user_start = (uint16_t)(h->nattr + 1);
	bthost_set_name(h, "Korin", 5);
}

int bthost_gatt_reset(struct bt_host *h)
{
	if (h->conn != 0xFFFF)
		return BT_EBUSY;
	char name[64];
	int n = 0;
	if (h->name_handle) {
		struct bt_attr *a = &h->attr[h->name_handle - 1];
		n = a->len;
		CPY(name, val(h, a), n);
	}
	gatt_base(h);
	if (n)
		bthost_set_name(h, name, n);
	return BT_OK;
}

int bthost_gatt_service(struct bt_host *h, const struct bt_uuid *u)
{
	if (h->conn != 0xFFFF)
		return BT_EBUSY;
	if (u->len != 2 && u->len != 16)
		return BT_EINVAL;
	return add_service(h, u);
}

int bthost_gatt_char(struct bt_host *h, const struct bt_uuid *u, int props, int cap)
{
	if (h->conn != 0xFFFF)
		return BT_EBUSY;
	if (u->len != 2 && u->len != 16)
		return BT_EINVAL;
	if (h->nattr < h->user_start) /* pas de service de l'application */
		return BT_EINVAL;
	return add_char(h, u, props & 0x3E, cap);
}

int bthost_set_value(struct bt_host *h, uint16_t handle, const uint8_t *d, int n)
{
	if (!handle || handle > h->nattr)
		return BT_EINVAL;
	struct bt_attr *a = &h->attr[handle - 1];
	if (a->kind != BT_K_VALUE || n < 0 || n > a->cap)
		return BT_EINVAL;
	CPY(val(h, a), d, n);
	a->len = (uint16_t)n;
	return BT_OK;
}

int bthost_set_name(struct bt_host *h, const char *name, int n)
{
	if (n > 64)
		n = 64;
	return bthost_set_value(h, h->name_handle, (const uint8_t *)name, n);
}

/* ---- PDU L2CAP vers le pair ---- */

int bthost_queue_room(const struct bt_host *h)
{
	return BT_PDU_QUEUE - h->pdu_count;
}

static int pdu_send(struct bt_host *h, uint16_t cid, const uint8_t *p, int n)
{
	if (h->conn == 0xFFFF)
		return BT_ENOTCONN;
	if (h->pdu_count == BT_PDU_QUEUE || n + 4 > BT_PDU_MAX)
		return BT_EAGAIN;
	struct bt_pdu *d = &h->pdus[(h->pdu_head + h->pdu_count) % BT_PDU_QUEUE];
	bthost_put16(d->p, (uint16_t)n);
	bthost_put16(d->p + 2, cid);
	CPY(d->p + 4, p, n);
	d->len = (uint16_t)(n + 4);
	h->pdu_count++;
	return BT_OK;
}

static void acl_pump(struct bt_host *h)
{
	while (h->pdu_count && h->conn != 0xFFFF && h->acl_inflight < h->acl_total) {
		struct bt_pdu *d = &h->pdus[h->pdu_head];
		int left = d->len - h->pdu_sent;
		int n = left > h->acl_mtu ? h->acl_mtu : left;
		uint8_t b[4 + 1024];
		/* PB : 00 premier fragment (non vidable), 01 suite ; BC 00 */
		uint16_t hf = (uint16_t)(h->conn | (h->pdu_sent ? 0x1000 : 0x0000));
		bthost_put16(b, hf);
		bthost_put16(b + 2, (uint16_t)n);
		CPY(b + 4, d->p + h->pdu_sent, n);
		h->acl_inflight++;
		h->n_acl_out++;
		h->ops.send(h->ops.ctx, BT_PKT_ACL, b, 4 + n);
		h->pdu_sent = (uint16_t)(h->pdu_sent + n);
		if (h->pdu_sent == d->len) {
			h->pdu_sent = 0;
			h->pdu_head = (h->pdu_head + 1) % BT_PDU_QUEUE;
			h->pdu_count--;
		}
	}
}

static void att_error(struct bt_host *h, uint8_t req, uint16_t handle, uint8_t code)
{
	uint8_t b[5] = {ATT_ERROR_RSP, req, 0, 0, code};
	bthost_put16(b + 2, handle);
	pdu_send(h, CID_ATT, b, 5);
}

/* ---- serveur ATT ---- */

static int readable(const struct bt_attr *a)
{
	if (a->kind == BT_K_VALUE)
		return a->props & BT_PROP_READ;
	return 1; /* service, déclaration, CCCD */
}

static void att_find_info(struct bt_host *h, const uint8_t *q, int n)
{
	if (n != 5)
		return att_error(h, q[0], 0, ATT_E_INVALID_PDU);
	uint16_t s = bthost_get16(q + 1), e = bthost_get16(q + 3);
	if (!s || s > e)
		return att_error(h, q[0], s, ATT_E_INVALID_HANDLE);
	uint8_t b[BT_ATT_MTU_MAX];
	int len = 2, fmt = 0;
	for (int i = s; i <= e && i <= h->nattr; i++) {
		struct bt_attr *a = &h->attr[i - 1];
		int f = a->type.len == 2 ? 1 : 2;
		if (!fmt)
			fmt = f;
		if (f != fmt || len + 2 + a->type.len > h->att_mtu)
			break;
		bthost_put16(b + len, a->handle);
		CPY(b + len + 2, a->type.b, a->type.len);
		len += 2 + a->type.len;
	}
	if (!fmt)
		return att_error(h, q[0], s, ATT_E_NOT_FOUND);
	b[0] = ATT_FIND_INFO_RSP;
	b[1] = (uint8_t)fmt;
	pdu_send(h, CID_ATT, b, len);
}

static void att_find_by_type(struct bt_host *h, const uint8_t *q, int n)
{
	if (n < 7)
		return att_error(h, q[0], 0, ATT_E_INVALID_PDU);
	uint16_t s = bthost_get16(q + 1), e = bthost_get16(q + 3), t = bthost_get16(q + 5);
	if (!s || s > e)
		return att_error(h, q[0], s, ATT_E_INVALID_HANDLE);
	const uint8_t *v = q + 7;
	int vl = n - 7;
	uint8_t b[BT_ATT_MTU_MAX];
	int len = 1;
	for (int i = s; i <= e && i <= h->nattr; i++) {
		struct bt_attr *a = &h->attr[i - 1];
		if (a->type.len != 2 || bthost_get16(a->type.b) != t || a->len != vl ||
		    __builtin_memcmp(val(h, a), v, vl))
			continue;
		if (len + 4 > h->att_mtu)
			break;
		bthost_put16(b + len, a->handle);
		bthost_put16(b + len + 2, a->kind == BT_K_SERVICE ? a->end : a->handle);
		len += 4;
	}
	if (len == 1)
		return att_error(h, q[0], s, ATT_E_NOT_FOUND);
	b[0] = ATT_FIND_BY_TYPE_RSP;
	pdu_send(h, CID_ATT, b, len);
}

static void att_read_by_type(struct bt_host *h, const uint8_t *q, int n)
{
	if (n != 7 && n != 21)
		return att_error(h, q[0], 0, ATT_E_INVALID_PDU);
	uint16_t s = bthost_get16(q + 1), e = bthost_get16(q + 3);
	if (!s || s > e)
		return att_error(h, q[0], s, ATT_E_INVALID_HANDLE);
	struct bt_uuid t;
	SET(&t, 0, sizeof(t));
	t.len = (uint8_t)(n - 5);
	CPY(t.b, q + 5, t.len);
	uint8_t b[BT_ATT_MTU_MAX];
	int len = 2, each = 0;
	for (int i = s; i <= e && i <= h->nattr; i++) {
		struct bt_attr *a = &h->attr[i - 1];
		if (!uuid_eq(&a->type, &t))
			continue;
		if (!readable(a)) {
			if (!each)
				return att_error(h, q[0], a->handle, ATT_E_READ_NOT_PERMITTED);
			break;
		}
		int vl = a->kind == BT_K_CCCD ? 2 : a->len;
		int max = h->att_mtu - 4 < 253 ? h->att_mtu - 4 : 253;
		if (vl > max)
			vl = max;
		if (!each)
			each = 2 + vl;
		else if (2 + vl != each || len + each > h->att_mtu)
			break;
		bthost_put16(b + len, a->handle);
		if (a->kind == BT_K_CCCD)
			bthost_put16(b + len + 2, a->cccd);
		else
			CPY(b + len + 2, val(h, a), vl);
		len += each;
		if (len + each > h->att_mtu)
			break;
	}
	if (!each)
		return att_error(h, q[0], s, ATT_E_NOT_FOUND);
	b[0] = ATT_READ_BY_TYPE_RSP;
	b[1] = (uint8_t)each;
	pdu_send(h, CID_ATT, b, len);
}

static void att_read(struct bt_host *h, const uint8_t *q, int n, int blob)
{
	if (n != (blob ? 5 : 3))
		return att_error(h, q[0], 0, ATT_E_INVALID_PDU);
	uint16_t hd = bthost_get16(q + 1), off = blob ? bthost_get16(q + 3) : 0;
	if (!hd || hd > h->nattr)
		return att_error(h, q[0], hd, ATT_E_INVALID_HANDLE);
	struct bt_attr *a = &h->attr[hd - 1];
	if (!readable(a))
		return att_error(h, q[0], hd, ATT_E_READ_NOT_PERMITTED);
	uint8_t cc[2];
	const uint8_t *v = val(h, a);
	int vl = a->len;
	if (a->kind == BT_K_CCCD) {
		bthost_put16(cc, a->cccd);
		v = cc;
		vl = 2;
	}
	if (off > vl)
		return att_error(h, q[0], hd, ATT_E_INVALID_OFFSET);
	uint8_t b[BT_ATT_MTU_MAX];
	int k = vl - off;
	if (k > h->att_mtu - 1)
		k = h->att_mtu - 1;
	b[0] = blob ? ATT_READ_BLOB_RSP : ATT_READ_RSP;
	CPY(b + 1, v + off, k);
	pdu_send(h, CID_ATT, b, 1 + k);
}

static void att_read_group(struct bt_host *h, const uint8_t *q, int n)
{
	if (n != 7 && n != 21)
		return att_error(h, q[0], 0, ATT_E_INVALID_PDU);
	uint16_t s = bthost_get16(q + 1), e = bthost_get16(q + 3);
	if (!s || s > e)
		return att_error(h, q[0], s, ATT_E_INVALID_HANDLE);
	struct bt_uuid t, prim;
	SET(&t, 0, sizeof(t));
	t.len = (uint8_t)(n - 5);
	CPY(t.b, q + 5, t.len);
	uuid16(&prim, 0x2800);
	if (!uuid_eq(&t, &prim)) {
		struct bt_uuid sec;
		uuid16(&sec, 0x2801);
		if (uuid_eq(&t, &sec)) /* pas de service secondaire */
			return att_error(h, q[0], s, ATT_E_NOT_FOUND);
		return att_error(h, q[0], s, ATT_E_UNSUPPORTED_GROUP);
	}
	uint8_t b[BT_ATT_MTU_MAX];
	int len = 2, each = 0;
	for (int i = s; i <= e && i <= h->nattr; i++) {
		struct bt_attr *a = &h->attr[i - 1];
		if (a->kind != BT_K_SERVICE)
			continue;
		int sz = 4 + a->len;
		if (!each)
			each = sz;
		else if (sz != each || len + each > h->att_mtu)
			break;
		bthost_put16(b + len, a->handle);
		bthost_put16(b + len + 2, a->end);
		CPY(b + len + 4, val(h, a), a->len);
		len += each;
	}
	if (!each)
		return att_error(h, q[0], s, ATT_E_NOT_FOUND);
	b[0] = ATT_READ_GROUP_RSP;
	b[1] = (uint8_t)each;
	pdu_send(h, CID_ATT, b, len);
}

/* une écriture (requête ou commande) sur une poignée -> 0 ou code d'erreur ATT */
static int do_write(struct bt_host *h, uint16_t hd, const uint8_t *v, int vl, int with_rsp)
{
	if (!hd || hd > h->nattr)
		return ATT_E_INVALID_HANDLE;
	struct bt_attr *a = &h->attr[hd - 1];
	if (a->kind == BT_K_CCCD) {
		if (vl != 2)
			return ATT_E_INVALID_LEN;
		uint16_t c = bthost_get16(v);
		uint16_t allowed = (uint16_t)(((a->props & BT_PROP_NOTIFY) ? 1 : 0) |
					      ((a->props & BT_PROP_INDICATE) ? 2 : 0));
		a->cccd = (uint16_t)(c & allowed);
		if (h->ops.on_subscribe)
			h->ops.on_subscribe(h->ops.ctx, (uint16_t)(hd - 1), a->cccd);
		return 0;
	}
	if (a->kind != BT_K_VALUE || !(a->props & (with_rsp ? BT_PROP_WRITE : BT_PROP_WRITE_NR)))
		return ATT_E_WRITE_NOT_PERMITTED;
	if (vl > BT_VALUE_MAX)
		return ATT_E_INVALID_LEN;
	if (h->ops.on_write)
		h->ops.on_write(h->ops.ctx, hd, v, vl, with_rsp);
	return 0;
}

static void att_write(struct bt_host *h, const uint8_t *q, int n)
{
	if (n < 3)
		return att_error(h, q[0], 0, ATT_E_INVALID_PDU);
	uint16_t hd = bthost_get16(q + 1);
	int e = do_write(h, hd, q + 3, n - 3, 1);
	if (e)
		return att_error(h, q[0], hd, (uint8_t)e);
	uint8_t r = ATT_WRITE_RSP;
	pdu_send(h, CID_ATT, &r, 1);
}

static void att_prep_write(struct bt_host *h, const uint8_t *q, int n)
{
	if (n < 5)
		return att_error(h, q[0], 0, ATT_E_INVALID_PDU);
	uint16_t hd = bthost_get16(q + 1), off = bthost_get16(q + 3);
	if (!hd || hd > h->nattr)
		return att_error(h, q[0], hd, ATT_E_INVALID_HANDLE);
	struct bt_attr *a = &h->attr[hd - 1];
	if (a->kind != BT_K_VALUE || !(a->props & BT_PROP_WRITE))
		return att_error(h, q[0], hd, ATT_E_WRITE_NOT_PERMITTED);
	/* une seule poignée à la fois, morceaux à la suite */
	if ((h->prep_handle && h->prep_handle != hd) || off != h->prep_len)
		return att_error(h, q[0], hd, ATT_E_INVALID_OFFSET);
	if (h->prep_len + (n - 5) > BT_VALUE_MAX)
		return att_error(h, q[0], hd, ATT_E_PREPARE_QUEUE_FULL);
	h->prep_handle = hd;
	CPY(h->prep + h->prep_len, q + 5, n - 5);
	h->prep_len = (uint16_t)(h->prep_len + n - 5);
	uint8_t b[BT_ATT_MTU_MAX];
	CPY(b, q, n);
	b[0] = ATT_PREP_WRITE_RSP;
	pdu_send(h, CID_ATT, b, n);
}

static void att_exec_write(struct bt_host *h, const uint8_t *q, int n)
{
	if (n != 2)
		return att_error(h, q[0], 0, ATT_E_INVALID_PDU);
	uint16_t hd = h->prep_handle, len = h->prep_len;
	h->prep_handle = h->prep_len = 0;
	if (q[1] == 1 && hd) {
		int e = do_write(h, hd, h->prep, len, 1);
		if (e)
			return att_error(h, q[0], hd, (uint8_t)e);
	}
	uint8_t r = ATT_EXEC_WRITE_RSP;
	pdu_send(h, CID_ATT, &r, 1);
}

static void att_rx(struct bt_host *h, const uint8_t *q, int n)
{
	if (n < 1)
		return;
	switch (q[0]) {
	case ATT_MTU_REQ: {
		if (n != 3)
			return att_error(h, q[0], 0, ATT_E_INVALID_PDU);
		uint16_t c = bthost_get16(q + 1);
		uint8_t b[3] = {ATT_MTU_RSP, 0, 0};
		bthost_put16(b + 1, BT_ATT_MTU_MAX);
		pdu_send(h, CID_ATT, b, 3); /* la réponse part encore à l'ancienne MTU */
		uint16_t m = c < BT_ATT_MTU_MAX ? c : BT_ATT_MTU_MAX;
		if (m < 23)
			m = 23;
		h->att_mtu = m;
		if (h->ops.on_mtu)
			h->ops.on_mtu(h->ops.ctx, m);
		return;
	}
	case ATT_FIND_INFO_REQ:
		return att_find_info(h, q, n);
	case ATT_FIND_BY_TYPE_REQ:
		return att_find_by_type(h, q, n);
	case ATT_READ_BY_TYPE_REQ:
		return att_read_by_type(h, q, n);
	case ATT_READ_REQ:
		return att_read(h, q, n, 0);
	case ATT_READ_BLOB_REQ:
		return att_read(h, q, n, 1);
	case ATT_READ_GROUP_REQ:
		return att_read_group(h, q, n);
	case ATT_WRITE_REQ:
		return att_write(h, q, n);
	case ATT_WRITE_CMD:
		if (n >= 3)
			do_write(h, bthost_get16(q + 1), q + 3, n - 3, 0);
		return;
	case ATT_PREP_WRITE_REQ:
		return att_prep_write(h, q, n);
	case ATT_EXEC_WRITE_REQ:
		return att_exec_write(h, q, n);
	case ATT_CONFIRM:
		return;
	default:
		/* bit 6 : commande, sans réponse ; les réponses (impaires) d'un client n'ont pas lieu ici */
		if (q[0] & 0x40)
			return;
		if (q[0] & 1)
			return;
		att_error(h, q[0], 0, ATT_E_REQ_NOT_SUPPORTED);
	}
}

/* ---- signalisation LE (CID 5) et SMP (CID 6) ---- */

static void sig_rx(struct bt_host *h, const uint8_t *q, int n)
{
	if (n < 4)
		return;
	uint8_t code = q[0], id = q[1];
	switch (code) {
	case 0x01: /* Command Reject */
	case 0x13: /* Connection Parameter Update Response */
	case 0x15: /* LE Credit Based Connection Response */
		return;
	case 0x14: { /* LE Credit Based Connection Request : SPSM refusé */
		uint8_t b[14] = {0x15, id, 10, 0};
		SET(b + 4, 0, 10);
		bthost_put16(b + 12, 0x0002);
		pdu_send(h, CID_SIG, b, 14);
		return;
	}
	default: { /* Command Reject, « Command not understood » */
		uint8_t b[6] = {0x01, id, 2, 0, 0, 0};
		pdu_send(h, CID_SIG, b, 6);
		return;
	}
	}
}

static void smp_rx(struct bt_host *h, const uint8_t *q, int n)
{
	if (n < 1)
		return;
	if (q[0] == 0x01 || q[0] == 0x0B) { /* Pairing Request, Security Request */
		uint8_t b[2] = {0x05, 0x05}; /* Pairing Failed : Pairing Not Supported */
		pdu_send(h, CID_SMP, b, 2);
	}
}

static void l2cap_rx(struct bt_host *h, const uint8_t *p, int n)
{
	uint16_t len = bthost_get16(p), cid = bthost_get16(p + 2);
	if (len + 4 != n)
		return;
	if (cid == CID_ATT)
		att_rx(h, p + 4, len);
	else if (cid == CID_SIG)
		sig_rx(h, p + 4, len);
	else if (cid == CID_SMP)
		smp_rx(h, p + 4, len);
}

void bthost_on_acl(struct bt_host *h, const uint8_t *a, int n)
{
	if (n < 4)
		return;
	h->n_acl_in++;
	uint16_t hf = bthost_get16(a), dl = bthost_get16(a + 2);
	if ((hf & 0x0FFF) != h->conn || dl + 4 > n)
		return;
	int pb = (hf >> 12) & 3;
	const uint8_t *d = a + 4;
	if (pb != 1) { /* début d'une PDU */
		h->rx_len = 0;
		h->rx_overflow = 0;
		if (dl < 2) {
			h->rx_want = 0;
			return;
		}
		h->rx_want = (uint16_t)(bthost_get16(d) + 4);
	} else if (!h->rx_want) {
		return; /* suite sans début */
	}
	if (h->rx_len + dl > (int)sizeof(h->rx) || h->rx_len + dl > h->rx_want) {
		h->rx_overflow = 1;
		h->rx_want = 0;
		return;
	}
	CPY(h->rx + h->rx_len, d, dl);
	h->rx_len = (uint16_t)(h->rx_len + dl);
	if (h->rx_len == h->rx_want) {
		h->rx_want = 0;
		l2cap_rx(h, h->rx, h->rx_len);
	}
	bthost_pump(h);
}

/* ---- événements HCI ---- */

static void init_next(struct bt_host *h);

static void conn_up(struct bt_host *h, const uint8_t *e, int n, int enhanced)
{
	(void)enhanced;
	if (n < 11 || e[0]) /* statut */
		return;
	if (e[3] != 1) /* rôle : nous sommes périphérique (1) */
		return;
	h->conn = (uint16_t)(bthost_get16(e + 1) & 0x0FFF);
	h->peer_type = e[4];
	CPY(h->peer, e + 5, 6);
	h->att_mtu = 23;
	h->rx_len = h->rx_want = 0;
	h->prep_handle = h->prep_len = 0;
	h->adv_on = 0; /* le contrôleur arrête l'annonce à la connexion */
	for (int i = 0; i < h->nattr; i++)
		if (h->attr[i].kind == BT_K_CCCD)
			h->attr[i].cccd = 0; /* pas de liaison : rien ne survit */
	if (h->ops.on_connect)
		h->ops.on_connect(h->ops.ctx, h->peer, h->peer_type);
}

static void le_meta(struct bt_host *h, const uint8_t *e, int n)
{
	if (n < 1)
		return;
	const uint8_t *p = e + 1;
	int k = n - 1;
	switch (e[0]) {
	case 0x01: /* LE Connection Complete */
		conn_up(h, p, k, 0);
		return;
	case 0x0A: /* LE Enhanced Connection Complete (mêmes premiers champs) */
		conn_up(h, p, k, 1);
		return;
	case 0x05: /* LE Long Term Key Request : pas de clé (pas de liaison) */
		if (k >= 2) {
			uint8_t b[2];
			bthost_put16(b, bthost_get16(p));
			cmd(h, OP_LE_LTK_NEG_REPLY, b, 2);
		}
		return;
	case 0x06: /* LE Remote Connection Parameter Request : accepté tel quel */
		if (k >= 10) {
			uint8_t b[14];
			CPY(b, p, 10);
			SET(b + 10, 0, 4);
			cmd(h, OP_LE_CONN_PARAM_REPLY, b, 14);
		}
		return;
	default:
		return;
	}
}

static void cmd_done(struct bt_host *h, uint16_t op, const uint8_t *r, int n)
{
	if (op == h->cmd_inflight)
		h->cmd_inflight = 0;
	if (op == OP_LE_SET_ADV_ENABLE && n >= 1 && r[0] && h->ops.on_error)
		h->ops.on_error(h->ops.ctx, "annonce refusée par le contrôleur", r[0]);
	if (h->state == BT_ST_INIT && op == h->init_wait) {
		switch (op) {
		case OP_READ_LOCAL_VERSION:
			if (n >= 9) {
				h->hci_version = r[1];
				h->manufacturer = bthost_get16(r + 5);
			}
			break;
		case OP_READ_BD_ADDR:
			if (n >= 7 && !r[0])
				CPY(h->addr, r + 1, 6);
			break;
		case OP_LE_READ_BUFFER_SIZE:
			if (n >= 4 && !r[0]) {
				h->acl_mtu = bthost_get16(r + 1);
				h->acl_total = r[3];
			}
			if (!h->acl_mtu || !h->acl_total)
				h->init_step = 50; /* tampons partagés avec le BR/EDR : Read Buffer Size */
			break;
		case OP_READ_BUFFER_SIZE:
			if (n >= 8 && !r[0]) {
				h->acl_mtu = bthost_get16(r + 1);
				h->acl_total = bthost_get16(r + 4);
			}
			break;
		case OP_RESET:
		case OP_SET_EVENT_MASK:
		case OP_LE_SET_EVENT_MASK:
		case OP_LE_SET_RANDOM_ADDR:
			if (n >= 1 && r[0] && op != OP_LE_SET_RANDOM_ADDR && op != OP_SET_EVENT_MASK) {
				h->state = BT_ST_ERROR;
				if (h->ops.on_error)
					h->ops.on_error(h->ops.ctx, "initialisation du contrôleur refusée", op);
				return;
			}
			break;
		default:
			break;
		}
		init_next(h);
	}
}

void bthost_on_event(struct bt_host *h, const uint8_t *e, int n)
{
	if (n < 2 || e[1] + 2 > n)
		return;
	h->n_evt++;
	const uint8_t *p = e + 2;
	int k = e[1];
	switch (e[0]) {
	case 0x0E: /* Command Complete */
		if (k >= 3) {
			h->cmd_credits = p[0];
			cmd_done(h, bthost_get16(p + 1), p + 3, k - 3);
		}
		break;
	case 0x0F: /* Command Status */
		if (k >= 4) {
			h->cmd_credits = p[1];
			uint16_t op = bthost_get16(p + 2);
			if (op == h->cmd_inflight)
				h->cmd_inflight = 0;
			if (p[0] && h->ops.on_error)
				h->ops.on_error(h->ops.ctx, "commande HCI refusée", op);
		}
		break;
	case 0x05: /* Disconnection Complete */
		if (k >= 4 && !p[0] && (bthost_get16(p + 1) & 0x0FFF) == h->conn) {
			h->conn = 0xFFFF;
			h->pdu_count = h->pdu_head = h->pdu_sent = 0;
			h->acl_inflight = 0; /* le contrôleur oublie les paquets de la connexion */
			h->rx_want = h->rx_len = 0;
			if (h->ops.on_disconnect)
				h->ops.on_disconnect(h->ops.ctx, p[3]);
			adv_apply(h); /* l'annonce reprend si on la veut */
		}
		break;
	case 0x13: /* Number Of Completed Packets */
		if (k >= 1) {
			int c = p[0];
			for (int i = 0; i < c && 1 + 4 * i + 4 <= k; i++) {
				uint16_t done = bthost_get16(p + 1 + 4 * i + 2);
				h->acl_inflight = (uint16_t)(done > h->acl_inflight ? 0 : h->acl_inflight - done);
			}
		}
		break;
	case 0x3E:
		le_meta(h, p, k);
		break;
	case 0x10: /* Hardware Error */
		if (h->ops.on_error)
			h->ops.on_error(h->ops.ctx, "erreur matérielle du contrôleur", k ? p[0] : 0);
		break;
	default:
		break;
	}
	bthost_pump(h);
}

/* ---- initialisation du contrôleur ---- */

static void init_next(struct bt_host *h)
{
	uint8_t b[8];
	for (;;) {
		int s = h->init_step++;
		switch (s) {
		case 0:
			h->init_wait = OP_RESET;
			cmd(h, OP_RESET, 0, 0);
			return;
		case 1:
			h->init_wait = OP_READ_LOCAL_VERSION;
			cmd(h, OP_READ_LOCAL_VERSION, 0, 0);
			return;
		case 2:
			h->init_wait = OP_READ_BD_ADDR;
			cmd(h, OP_READ_BD_ADDR, 0, 0);
			return;
		case 3: /* masque : défaut + LE Meta (bit 61) */
			SET(b, 0xFF, 8);
			b[5] = 0x1F;
			b[6] = 0x00;
			b[7] = 0x20;
			h->init_wait = OP_SET_EVENT_MASK;
			cmd(h, OP_SET_EVENT_MASK, b, 8);
			return;
		case 4: /* LE : connexion, mise à jour, LTK, paramètres demandés, longueur des données */
			SET(b, 0, 8);
			b[0] = 0x7F;
			h->init_wait = OP_LE_SET_EVENT_MASK;
			cmd(h, OP_LE_SET_EVENT_MASK, b, 8);
			return;
		case 5:
			h->init_wait = OP_LE_READ_BUFFER_SIZE;
			cmd(h, OP_LE_READ_BUFFER_SIZE, 0, 0);
			return;
		case 6:
		case 51: {
			if (s == 51)
				h->init_step = 7;
			static const uint8_t zero[6];
			if (!__builtin_memcmp(h->addr, zero, 6)) { /* pas d'adresse publique : statique aléatoire */
				if (h->ops.random)
					h->ops.random(h->ops.ctx, h->addr, 6);
				h->addr[5] |= 0xC0;
				h->random_addr = 1;
				h->init_wait = OP_LE_SET_RANDOM_ADDR;
				cmd(h, OP_LE_SET_RANDOM_ADDR, h->addr, 6);
				return;
			}
			continue;
		}
		case 50:
			h->init_wait = OP_READ_BUFFER_SIZE;
			cmd(h, OP_READ_BUFFER_SIZE, 0, 0);
			return;
		default:
			if (h->acl_mtu > 1024)
				h->acl_mtu = 1024;
			if (!h->acl_mtu)
				h->acl_mtu = 27;
			if (!h->acl_total)
				h->acl_total = 1;
			h->state = BT_ST_READY;
			h->init_wait = 0;
			logs(h, "bthost : contrôleur prêt");
			if (h->ops.on_ready)
				h->ops.on_ready(h->ops.ctx, h->addr, h->random_addr);
			adv_apply(h);
			return;
		}
	}
}

/* ---- vie ---- */

void bthost_init(struct bt_host *h, const struct bt_host_ops *ops)
{
	SET(h, 0, sizeof(*h));
	h->ops = *ops;
	h->conn = 0xFFFF;
	h->att_mtu = 23;
	h->cmd_credits = 1;
	h->adv_interval = 160; /* 100 ms */
	gatt_base(h);
}

void bthost_start(struct bt_host *h)
{
	h->state = BT_ST_INIT;
	h->init_step = 0;
	h->cmd_count = h->cmd_head = 0;
	h->cmd_inflight = 0;
	h->cmd_credits = 1;
	init_next(h);
	bthost_pump(h);
}

void bthost_pump(struct bt_host *h)
{
	if (h->cmd_inflight && now(h) - h->cmd_sent_ms > CMD_TIMEOUT_MS) {
		uint16_t op = h->cmd_inflight;
		h->cmd_inflight = 0;
		h->cmd_credits = 1;
		if (h->state == BT_ST_INIT)
			h->state = BT_ST_ERROR;
		if (h->ops.on_error)
			h->ops.on_error(h->ops.ctx, "pas de réponse du contrôleur", op);
	}
	cmd_pump(h);
	acl_pump(h);
}

int bthost_notify(struct bt_host *h, uint16_t hd, const uint8_t *d, int n)
{
	if (h->conn == 0xFFFF)
		return BT_ENOTCONN;
	if (!hd || hd >= h->nattr)
		return BT_EINVAL;
	struct bt_attr *v = &h->attr[hd - 1], *c = &h->attr[hd];
	if (v->kind != BT_K_VALUE || c->kind != BT_K_CCCD)
		return BT_EINVAL;
	if (n < 0 || n > v->cap || n > h->att_mtu - 3)
		return BT_EINVAL;
	CPY(val(h, v), d, n); /* une lecture rend la dernière valeur notifiée */
	v->len = (uint16_t)n;
	if (!(c->cccd & 1))
		return BT_ENOTSUB;
	if (bthost_queue_room(h) <= 4) /* de la place pour les réponses ATT */
		return BT_EAGAIN;
	uint8_t b[BT_ATT_MTU_MAX];
	b[0] = ATT_NOTIFY;
	bthost_put16(b + 1, hd);
	CPY(b + 3, d, n);
	int r = pdu_send(h, CID_ATT, b, 3 + n);
	bthost_pump(h);
	return r;
}

int bthost_disconnect(struct bt_host *h)
{
	if (h->conn == 0xFFFF)
		return BT_ENOTCONN;
	uint8_t b[3];
	bthost_put16(b, h->conn);
	b[2] = 0x13; /* Remote User Terminated Connection */
	cmd(h, OP_DISCONNECT, b, 3);
	bthost_pump(h);
	return BT_OK;
}

int bthost_connected(const struct bt_host *h)
{
	return h->conn != 0xFFFF;
}
