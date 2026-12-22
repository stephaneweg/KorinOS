/* test_bthost.c - banc d'essai de l'hôte BLE (src/svc/btd/bthost.c) contre le contrôleur simulé.
 * Se construit et tourne sur Linux (WSL) : sh tools/bt/test.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bthost.h"
#include "btsim.h"

static int fails, checks;
#define CHECK(c)                                                                     \
	do {                                                                         \
		checks++;                                                            \
		if (!(c)) {                                                          \
			fails++;                                                     \
			fprintf(stderr, "ÉCHEC %s:%d : %s\n", __FILE__, __LINE__, #c); \
		}                                                                    \
	} while (0)

static struct bt_host H;
static struct btsim S;
static uint64_t clock_ms;

/* ce que l'application a vu */
static int ready, connected, disconnected, last_reason, mtu_seen, errors;
static uint16_t last_sub_handle, last_sub_value;
static uint8_t wrote[2048];
static int wrote_len, wrote_count, wrote_rsp;
static uint16_t wrote_handle;

static void h_send(void *c, int type, const uint8_t *p, int n)
{
	(void)c;
	btsim_from_host(&S, type, p, n);
}
static uint64_t h_now(void *c)
{
	(void)c;
	return clock_ms;
}
static void h_log(void *c, const char *m)
{
	(void)c;
	(void)m;
}
static void h_random(void *c, uint8_t *b, int n)
{
	(void)c;
	for (int i = 0; i < n; i++)
		b[i] = (uint8_t)rand();
}
static void h_ready(void *c, const uint8_t a[6], int r)
{
	(void)c;
	(void)a;
	(void)r;
	ready++;
}
static void h_connect(void *c, const uint8_t p[6], int t)
{
	(void)c;
	(void)p;
	(void)t;
	connected++;
}
static void h_disconnect(void *c, int r)
{
	(void)c;
	disconnected++;
	last_reason = r;
}
static void h_mtu(void *c, int m)
{
	(void)c;
	mtu_seen = m;
}
static void h_write(void *c, uint16_t hd, const uint8_t *d, int n, int rsp)
{
	(void)c;
	wrote_handle = hd;
	wrote_len = n;
	wrote_rsp = rsp;
	wrote_count++;
	memcpy(wrote, d, (size_t)n);
}
static void h_sub(void *c, uint16_t hd, uint16_t v)
{
	(void)c;
	last_sub_handle = hd;
	last_sub_value = v;
}
static void h_error(void *c, const char *w, int code)
{
	(void)c;
	(void)w;
	(void)code;
	errors++;
}

static const struct bt_host_ops OPS = {
	0, h_send, h_now, h_log, h_random, h_ready, h_connect, h_disconnect, h_mtu, h_write, h_sub, h_error,
};

/* fait passer les paquets du contrôleur à l'hôte jusqu'au calme */
static void run(void)
{
	uint8_t b[300];
	int type, n;
	for (int guard = 0; guard < 100000; guard++) {
		n = btsim_poll(&S, &type, b, sizeof(b));
		if (!n) {
			bthost_pump(&H);
			if (!S.out_count)
				return;
			continue;
		}
		if (type == BT_PKT_EVT)
			bthost_on_event(&H, b, n);
		else
			bthost_on_acl(&H, b, n);
	}
	fprintf(stderr, "run : pas de calme\n");
	fails++;
}

/* une requête ATT du central, et sa réponse */
static int att(const uint8_t *q, int n, uint8_t *r, int cap)
{
	uint16_t cid;
	while (btsim_recv(&S, &cid, r, cap) >= 0) /* vide ce qui traîne (notifications) */
		;
	btsim_send(&S, 4, q, n, 0);
	run();
	int k = btsim_recv(&S, &cid, r, cap);
	if (k >= 0 && cid != 4)
		return -2;
	return k;
}

static void setup(void (*tweak)(void))
{
	memset(&H, 0, sizeof(H));
	btsim_init(&S);
	if (tweak)
		tweak();
	ready = connected = disconnected = mtu_seen = errors = 0;
	wrote_count = 0;
	bthost_init(&H, &OPS);
	bthost_start(&H);
	run();
}

/* les UUID de l'installation Muse Link (SDK, linux/src/musegadget/ble_setup.py) */
static const char *SVC = "7fdd3d1c-38ea-46cf-8b46-314ecf5f240c";
static const char *RX = "4d593029-28a2-4a6e-a1f0-3c2d5e8f9b01";
static const char *TX = "d75dc4ca-7b2b-4e9c-8f0a-1d2e3f4a5b6c";
static int h_svc, h_rx, h_tx;

static void muse_gatt(void)
{
	struct bt_uuid u;
	CHECK(bt_uuid_parse(&u, SVC) == 0);
	h_svc = bthost_gatt_service(&H, &u);
	CHECK(h_svc > 0);
	CHECK(bt_uuid_parse(&u, RX) == 0);
	h_rx = bthost_gatt_char(&H, &u, BT_PROP_WRITE | BT_PROP_WRITE_NR, 512);
	CHECK(h_rx > 0);
	CHECK(bt_uuid_parse(&u, TX) == 0);
	h_tx = bthost_gatt_char(&H, &u, BT_PROP_READ | BT_PROP_NOTIFY, 512);
	CHECK(h_tx > 0);
	CHECK(bthost_set_name(&H, "MuseGadgetABC123", 16) == 0);
}

static int muse_adv(void)
{
	static const uint8_t svc_le[16] = {0x0c, 0x24, 0x5f, 0xcf, 0x4e, 0x31, 0x46, 0x8b,
					   0xcf, 0x46, 0xea, 0x38, 0x1c, 0x3d, 0xdd, 0x7f};
	uint8_t adv[31], rsp[31];
	int n = 0;
	adv[n++] = 2, adv[n++] = 0x01, adv[n++] = 0x06;
	adv[n++] = 17, adv[n++] = 0x07;
	memcpy(adv + n, svc_le, 16);
	n += 16;
	adv[n++] = 4, adv[n++] = 0xFF, adv[n++] = 0xFF, adv[n++] = 0xFF, adv[n++] = 0x00;
	int r = 0;
	rsp[r++] = 17, rsp[r++] = 0x09;
	memcpy(rsp + r, "MuseGadgetABC123", 16);
	r += 16;
	CHECK(n == 26);
	CHECK(bthost_adv(&H, adv, n, rsp, r, 100) == 0);
	CHECK(bthost_adv_enable(&H, 1) == 0);
	run();
	CHECK(S.adv_enabled == 1);
	CHECK(S.adv_len == 26 && !memcmp(S.adv_data, adv, 26));
	CHECK(S.rsp_len == r && !memcmp(S.rsp_data, rsp, (size_t)r));
	CHECK(S.adv_params[4] == 0 && S.adv_params[13] == 7);
	CHECK((S.adv_params[0] | S.adv_params[1] << 8) == 160);
	return 0;
}

static void connect_peer(void)
{
	static const uint8_t peer[6] = {1, 2, 3, 4, 5, 0xC6};
	CHECK(btsim_connect(&S, peer) == 0);
	run();
	CHECK(bthost_connected(&H));
}

static void t_init(void)
{
	setup(0);
	CHECK(H.state == BT_ST_READY);
	CHECK(ready == 1);
	CHECK(S.reset_seen == 1);
	CHECK(!memcmp(H.addr, S.addr, 6));
	CHECK(H.random_addr == 0);
	CHECK(H.acl_mtu == 27 && H.acl_total == 4);
	CHECK(H.manufacturer == 2);
	CHECK(errors == 0);
}

static void no_public(void)
{
	S.public_addr = 0;
}
static void shared_buffers(void)
{
	S.le_buffers = 0;
	S.acl_total = 3;
}
static void fail_reset(void)
{
	S.fail_op_hi = 0x0C;
	S.fail_op_lo = 0x03;
}
static void silent(void)
{
	S.silent = 1;
}

static void t_init_variants(void)
{
	setup(no_public);
	CHECK(H.state == BT_ST_READY);
	CHECK(H.random_addr == 1);
	CHECK((H.addr[5] & 0xC0) == 0xC0);
	CHECK(!memcmp(S.random_addr, H.addr, 6));

	setup(shared_buffers);
	CHECK(H.state == BT_ST_READY);
	CHECK(H.acl_mtu == 27 && H.acl_total == 3);

	setup(fail_reset);
	CHECK(H.state == BT_ST_ERROR);
	CHECK(errors >= 1);

	setup(silent);
	CHECK(H.state == BT_ST_INIT);
	clock_ms += 6000;
	bthost_pump(&H);
	CHECK(H.state == BT_ST_ERROR);
	CHECK(errors == 1);
}

static void t_uuid(void)
{
	struct bt_uuid u;
	CHECK(bt_uuid_parse(&u, "1800") == 0 && u.len == 2 && u.b[0] == 0x00 && u.b[1] == 0x18);
	CHECK(bt_uuid_parse(&u, SVC) == 0 && u.len == 16 && u.b[0] == 0x0c && u.b[15] == 0x7f);
	CHECK(bt_uuid_parse(&u, "18") != 0);
	CHECK(bt_uuid_parse(&u, "xyz0") != 0);
	CHECK(bt_uuid_parse(&u, "7fdd3d1c-38ea-46cf-8b46-314ecf5f240c00") != 0);
}

/* découverte complète, comme un client GATT */
static void t_discovery(void)
{
	uint8_t q[32], r[600];
	int n;
	/* services primaires */
	int found = 0, h = 1, muse_start = 0, muse_end = 0;
	while (h <= 0xFFFF) {
		q[0] = 0x10;
		bthost_put16(q + 1, (uint16_t)h);
		bthost_put16(q + 3, 0xFFFF);
		bthost_put16(q + 5, 0x2800);
		n = att(q, 7, r, sizeof(r));
		if (n < 1 || r[0] != 0x11)
			break;
		int each = r[1], last = 0;
		for (int i = 2; i + each <= n; i += each) {
			found++;
			if (each == 20) {
				muse_start = bthost_get16(r + i);
				muse_end = bthost_get16(r + i + 2);
				struct bt_uuid u;
				bt_uuid_parse(&u, SVC);
				CHECK(!memcmp(r + i + 4, u.b, 16));
			}
			last = bthost_get16(r + i + 2);
		}
		h = last + 1;
	}
	CHECK(r[0] == 0x01 && r[4] == 0x0A); /* fin : Attribute Not Found */
	CHECK(found == 3);
	CHECK(muse_start == h_svc);
	CHECK(muse_end == h_tx + 1); /* le CCCD de TX ferme le service */

	/* caractéristiques du service Muse */
	int chars = 0, rx_props = 0, tx_props = 0;
	h = muse_start;
	while (h <= muse_end) {
		q[0] = 0x08;
		bthost_put16(q + 1, (uint16_t)h);
		bthost_put16(q + 3, (uint16_t)muse_end);
		bthost_put16(q + 5, 0x2803);
		n = att(q, 7, r, sizeof(r));
		if (n < 1 || r[0] != 0x09)
			break;
		int each = r[1], last = 0;
		CHECK(each == 21);
		for (int i = 2; i + each <= n; i += each) {
			chars++;
			int vh = bthost_get16(r + i + 3);
			if (vh == h_rx)
				rx_props = r[i + 2];
			if (vh == h_tx)
				tx_props = r[i + 2];
			last = bthost_get16(r + i);
		}
		h = last + 1;
	}
	CHECK(chars == 2);
	CHECK(rx_props == (BT_PROP_WRITE | BT_PROP_WRITE_NR));
	CHECK(tx_props == (BT_PROP_READ | BT_PROP_NOTIFY));

	/* descripteurs de TX */
	q[0] = 0x04;
	bthost_put16(q + 1, (uint16_t)(h_tx + 1));
	bthost_put16(q + 3, (uint16_t)muse_end);
	n = att(q, 5, r, sizeof(r));
	CHECK(n == 6 && r[0] == 0x05 && r[1] == 1);
	CHECK(bthost_get16(r + 2) == h_tx + 1 && bthost_get16(r + 4) == 0x2902);

	/* le nom GAP, par Read By Type 0x2A00 */
	q[0] = 0x08;
	bthost_put16(q + 1, 1);
	bthost_put16(q + 3, 0xFFFF);
	bthost_put16(q + 5, 0x2A00);
	n = att(q, 7, r, sizeof(r));
	CHECK(n == 2 + 2 + 16 && r[0] == 0x09 && r[1] == 18);
	CHECK(!memcmp(r + 4, "MuseGadgetABC123", 16));

	/* Find By Type Value : le service Muse par son UUID */
	struct bt_uuid su;
	bt_uuid_parse(&su, SVC);
	q[0] = 0x06;
	bthost_put16(q + 1, 1);
	bthost_put16(q + 3, 0xFFFF);
	bthost_put16(q + 5, 0x2800);
	memcpy(q + 7, su.b, 16);
	n = att(q, 23, r, sizeof(r));
	CHECK(n == 5 && r[0] == 0x07 && bthost_get16(r + 1) == muse_start && bthost_get16(r + 3) == muse_end);

	/* Read By Type 0x2803 avec un UUID de 128 bits de la base Bluetooth : même résultat qu'en 16 bits */
	static const uint8_t decl128[16] = {0xFB, 0x34, 0x9B, 0x5F, 0x80, 0x00, 0x00, 0x80,
					    0x00, 0x10, 0x00, 0x00, 0x03, 0x28, 0x00, 0x00};
	q[0] = 0x08;
	bthost_put16(q + 1, (uint16_t)muse_start);
	bthost_put16(q + 3, (uint16_t)muse_end);
	memcpy(q + 5, decl128, 16);
	n = att(q, 21, r, sizeof(r));
	CHECK(n >= 2 && r[0] == 0x09);
}

static void t_mtu(void)
{
	uint8_t q[3] = {0x02, 163, 0}, r[8];
	int n = att(q, 3, r, sizeof(r));
	CHECK(n == 3 && r[0] == 0x03 && bthost_get16(r + 1) == BT_ATT_MTU_MAX);
	CHECK(H.att_mtu == 163 && mtu_seen == 163);
}

static void t_writes(void)
{
	uint8_t q[600], r[600];
	int n;
	/* Write Request de 160 octets, découpée en ACL de 27 */
	q[0] = 0x12;
	bthost_put16(q + 1, (uint16_t)h_rx);
	for (int i = 0; i < 160; i++)
		q[3 + i] = (uint8_t)(i * 7);
	q[3] = 0xFE;
	n = att(q, 163, r, sizeof(r));
	CHECK(n == 1 && r[0] == 0x13);
	CHECK(wrote_count == 1 && wrote_handle == h_rx && wrote_len == 160 && wrote_rsp == 1);
	CHECK(!memcmp(wrote, q + 3, 160));

	/* Write Command : pas de réponse */
	q[0] = 0x52;
	n = att(q, 10, r, sizeof(r));
	CHECK(n == -1);
	CHECK(wrote_count == 2 && wrote_len == 7 && wrote_rsp == 0);

	/* écrire TX (lecture + notification seulement) : refusé */
	q[0] = 0x12;
	bthost_put16(q + 1, (uint16_t)h_tx);
	n = att(q, 5, r, sizeof(r));
	CHECK(n == 5 && r[0] == 0x01 && r[1] == 0x12 && r[4] == 0x03);

	/* poignée inconnue */
	q[0] = 0x0A;
	bthost_put16(q + 1, 0x0700);
	n = att(q, 3, r, sizeof(r));
	CHECK(n == 5 && r[0] == 0x01 && r[4] == 0x01);

	/* lire RX (écriture seulement) : refusé */
	bthost_put16(q + 1, (uint16_t)h_rx);
	n = att(q, 3, r, sizeof(r));
	CHECK(n == 5 && r[0] == 0x01 && r[4] == 0x02);

	/* requête inconnue : Request Not Supported ; commande inconnue : silence */
	q[0] = 0x20;
	n = att(q, 3, r, sizeof(r));
	CHECK(n == 5 && r[0] == 0x01 && r[1] == 0x20 && r[4] == 0x06);
	q[0] = 0x7E;
	n = att(q, 3, r, sizeof(r));
	CHECK(n == -1);

	/* écriture préparée en deux morceaux */
	int before = wrote_count;
	q[0] = 0x16;
	bthost_put16(q + 1, (uint16_t)h_rx);
	bthost_put16(q + 3, 0);
	memset(q + 5, 0xAA, 100);
	n = att(q, 105, r, sizeof(r));
	CHECK(n == 105 && r[0] == 0x17 && !memcmp(r + 1, q + 1, 104));
	bthost_put16(q + 3, 100);
	memset(q + 5, 0xBB, 50);
	n = att(q, 55, r, sizeof(r));
	CHECK(n == 55 && r[0] == 0x17);
	CHECK(wrote_count == before); /* rien avant l'exécution */
	q[0] = 0x18;
	q[1] = 1;
	n = att(q, 2, r, sizeof(r));
	CHECK(n == 1 && r[0] == 0x19);
	CHECK(wrote_count == before + 1 && wrote_len == 150 && wrote[0] == 0xAA && wrote[149] == 0xBB);

	/* morceau hors suite : Invalid Offset */
	q[0] = 0x16;
	bthost_put16(q + 1, (uint16_t)h_rx);
	bthost_put16(q + 3, 40);
	n = att(q, 10, r, sizeof(r));
	CHECK(n == 5 && r[0] == 0x01 && r[4] == 0x07);
	q[0] = 0x18; /* annuler */
	q[1] = 0;
	n = att(q, 2, r, sizeof(r));
	CHECK(n == 1 && r[0] == 0x19);
	CHECK(wrote_count == before + 1);
}

static void t_notify(void)
{
	uint8_t q[8], r[600], d[160];
	for (int i = 0; i < 160; i++)
		d[i] = (uint8_t)(255 - i);
	CHECK(bthost_notify(&H, (uint16_t)h_tx, d, 160) == BT_ENOTSUB);
	/* abonnement */
	q[0] = 0x12;
	bthost_put16(q + 1, (uint16_t)(h_tx + 1));
	bthost_put16(q + 3, 1);
	int n = att(q, 5, r, sizeof(r));
	CHECK(n == 1 && r[0] == 0x13);
	CHECK(last_sub_handle == h_tx && last_sub_value == 1);
	/* relire le CCCD */
	q[0] = 0x0A;
	bthost_put16(q + 1, (uint16_t)(h_tx + 1));
	n = att(q, 3, r, sizeof(r));
	CHECK(n == 3 && r[0] == 0x0B && bthost_get16(r + 1) == 1);

	CHECK(bthost_notify(&H, (uint16_t)h_tx, d, 160) == 0);
	run();
	uint16_t cid;
	n = btsim_recv(&S, &cid, r, sizeof(r));
	CHECK(n == 163 && cid == 4 && r[0] == 0x1B && bthost_get16(r + 1) == h_tx);
	CHECK(!memcmp(r + 3, d, 160));
	CHECK(S.bad_acl == 0);

	/* crédits : le contrôleur retient ses « terminés », l'hôte s'arrête à acl_total */
	S.hold_completed = 1;
	for (int i = 0; i < 5; i++)
		CHECK(bthost_notify(&H, (uint16_t)h_tx, d, 160) == 0);
	run();
	CHECK(S.acl_inflight == H.acl_total);
	CHECK(S.bad_acl == 0);
	int got = 0;
	for (int round = 0; round < 50 && got < 5; round++) {
		btsim_release(&S);
		S.hold_completed = 1;
		run();
		while ((n = btsim_recv(&S, &cid, r, sizeof(r))) >= 0) {
			CHECK(n == 163 && !memcmp(r + 3, d, 160));
			got++;
		}
	}
	S.hold_completed = 0;
	btsim_release(&S);
	run();
	CHECK(got == 5);
	CHECK(S.bad_acl == 0);
	CHECK(S.max_inflight_seen <= H.acl_total);

	/* trop long pour la MTU (163 - 3 = 160) */
	uint8_t big[200] = {0};
	CHECK(bthost_notify(&H, (uint16_t)h_tx, big, 161) == BT_EINVAL);

	/* une lecture longue (blob) rend la dernière valeur notifiée */
	q[0] = 0x0C;
	bthost_put16(q + 1, (uint16_t)h_tx);
	bthost_put16(q + 3, 150);
	n = att(q, 5, r, sizeof(r));
	CHECK(n == 11 && r[0] == 0x0D && !memcmp(r + 1, d + 150, 10));

	/* la file pleine rend BT_EAGAIN, sans casser la connexion */
	S.hold_completed = 1;
	int again = 0;
	for (int i = 0; i < 64; i++)
		if (bthost_notify(&H, (uint16_t)h_tx, d, 20) == BT_EAGAIN)
			again++;
	CHECK(again > 0);
	S.hold_completed = 0;
	for (int i = 0; i < 100; i++) {
		btsim_release(&S);
		run();
	}
	while (btsim_recv(&S, &cid, r, sizeof(r)) >= 0)
		;
	CHECK(H.pdu_count == 0);
	CHECK(S.bad_acl == 0);
}

static void t_refusals(void)
{
	uint8_t r[64];
	uint16_t cid;
	/* SMP : Pairing Request -> Pairing Failed (Pairing Not Supported) */
	static const uint8_t preq[7] = {0x01, 0x03, 0x00, 0x01, 0x10, 0x07, 0x07};
	btsim_send(&S, 6, preq, 7, 0);
	run();
	int n = btsim_recv(&S, &cid, r, sizeof(r));
	CHECK(n == 2 && cid == 6 && r[0] == 0x05 && r[1] == 0x05);

	/* LE Credit Based Connection Request -> refus (SPSM non pris en charge) */
	static const uint8_t creq[14] = {0x14, 0x07, 10, 0, 0x80, 0, 0x40, 0, 0x00, 0x02, 0xF7, 0x00, 10, 0};
	btsim_send(&S, 5, creq, 14, 0);
	run();
	n = btsim_recv(&S, &cid, r, sizeof(r));
	CHECK(n == 14 && cid == 5 && r[0] == 0x15 && r[1] == 0x07 && bthost_get16(r + 12) == 2);

	/* code inconnu -> Command Reject */
	static const uint8_t unk[8] = {0x0B, 0x09, 4, 0, 1, 2, 3, 4};
	btsim_send(&S, 5, unk, 8, 0);
	run();
	n = btsim_recv(&S, &cid, r, sizeof(r));
	CHECK(n == 6 && cid == 5 && r[0] == 0x01 && r[1] == 0x09);

	/* le contrôleur demande une LTK : réponse négative */
	uint8_t e[13] = {0x05};
	bthost_put16(e + 1, H.conn);
	btsim_event(&S, 0x3E, e, 13);
	run();
	CHECK(S.last_ltk_neg == H.conn);

	/* le central demande d'autres paramètres : acceptés */
	uint8_t p[11] = {0x06};
	bthost_put16(p + 1, H.conn);
	bthost_put16(p + 3, 6);
	bthost_put16(p + 5, 12);
	bthost_put16(p + 9, 400);
	btsim_event(&S, 0x3E, p, 11);
	run();
	CHECK(S.last_param_reply == H.conn);
	CHECK(bthost_connected(&H));
}

static void t_reconnect(void)
{
	uint8_t q[8], r[64];
	CHECK(btsim_disconnect(&S, 0x13) == 0);
	run();
	CHECK(!bthost_connected(&H));
	CHECK(disconnected == 1 && last_reason == 0x13);
	CHECK(S.adv_enabled == 1); /* l'annonce reprend */
	CHECK(bthost_notify(&H, (uint16_t)h_tx, q, 1) == BT_ENOTCONN);

	connect_peer();
	CHECK(H.att_mtu == 23);
	CHECK(bthost_notify(&H, (uint16_t)h_tx, q, 1) == BT_ENOTSUB); /* pas de liaison : abonnement oublié */
	/* notification à MTU 23 : 20 octets au plus */
	q[0] = 0x12;
	bthost_put16(q + 1, (uint16_t)(h_tx + 1));
	bthost_put16(q + 3, 1);
	int n = att(q, 5, r, sizeof(r));
	CHECK(n == 1 && r[0] == 0x13);
	uint8_t d[21] = {0};
	CHECK(bthost_notify(&H, (uint16_t)h_tx, d, 21) == BT_EINVAL);
	CHECK(bthost_notify(&H, (uint16_t)h_tx, d, 20) == 0);

	/* la base ne change pas en connexion */
	struct bt_uuid u;
	bt_uuid_parse(&u, "180F");
	CHECK(bthost_gatt_service(&H, &u) == BT_EBUSY);

	/* l'hôte coupe */
	CHECK(bthost_disconnect(&H) == 0);
	run();
	CHECK(S.disconnect_reason == 0x13);
	CHECK(!bthost_connected(&H));
	CHECK(disconnected == 2);
	CHECK(S.adv_enabled == 1);

	/* annonce arrêtée par l'application : pas de reprise */
	CHECK(bthost_adv_enable(&H, 0) == 0);
	run();
	CHECK(S.adv_enabled == 0);
	CHECK(bthost_adv_enable(&H, 1) == 0);
	run();
	CHECK(S.adv_enabled == 1);
}

/* PDU au hasard : l'hôte ne doit ni planter ni sortir de ses tampons (ASan) */
static void t_fuzz(void)
{
	uint8_t b[600];
	uint16_t cid;
	srand(1234);
	for (int i = 0; i < 40000; i++) {
		if (!bthost_connected(&H) || S.conn == 0xFFFF) {
			static const uint8_t peer[6] = {1, 2, 3, 4, 5, 0xC6};
			btsim_disconnect(&S, 0x08);
			run();
			bthost_adv_enable(&H, 1);
			run();
			btsim_connect(&S, peer);
			run();
		}
		int n = rand() % 80;
		for (int k = 0; k < n; k++)
			b[k] = (uint8_t)rand();
		int kind = rand() % 10;
		if (kind < 6) {
			static const uint8_t ops[] = {0x02, 0x04, 0x06, 0x08, 0x0A, 0x0C, 0x10, 0x12, 0x16, 0x18, 0x52, 0x1E};
			if (n)
				b[0] = ops[rand() % sizeof(ops)];
			if (n >= 3 && rand() % 2)
				bthost_put16(b + 1, (uint16_t)(rand() % (H.nattr + 3)));
			btsim_send(&S, 4, b, n, 1 + rand() % 27);
		} else if (kind < 7) {
			btsim_send(&S, (uint16_t)(rand() % 8), b, n, 1 + rand() % 27);
		} else if (kind < 9) {
			bthost_on_acl(&H, b, n); /* fragment brut, en-tête au hasard */
		} else {
			/* événement brut ; pas de crédits de commande faux ni de connexion fantôme (le banc ne
			 * suivrait plus), le reste au hasard */
			if (n >= 2) {
				if (b[0] == 0x0E || b[0] == 0x0F)
					b[0] = 0x10;
				if (b[0] == 0x3E && n >= 3 && (b[2] == 0x01 || b[2] == 0x0A))
					b[2] = 0x02;
				bthost_on_event(&H, b, n);
			}
		}
		run();
		while (btsim_recv(&S, &cid, b, sizeof(b)) >= 0)
			;
		if (rand() % 500 == 0)
			btsim_disconnect(&S, 0x08);
	}
	CHECK(1);
}

int main(void)
{
	t_uuid();
	t_init();
	t_init_variants();

	setup(0);
	muse_gatt();
	muse_adv();
	connect_peer();
	CHECK(connected == 1);
	CHECK(S.adv_enabled == 0);
	t_mtu();
	t_discovery();
	t_writes();
	t_notify();
	t_refusals();
	t_reconnect();
	t_fuzz();

	printf("bthost : %d vérifications, %d échecs\n", checks, fails);
	return fails ? 1 : 0;
}
