/* bthost.h - hôte Bluetooth LE minimal, rôle périphérique seulement (docs/etude/MUSE-GADGET.md,
 * docs/BLUETOOTH.md) : HCI (crédits de commandes et d'ACL), L2CAP (canaux fixes ATT 4, signalisation 5,
 * SMP 6), serveur ATT/GATT, refus de l'appairage (« Pairing Not Supported »), annonce héritée.
 *
 * C portable, sans Korin ni libc (memcpy et memset seulement) : le même code tourne dans btd (Korin)
 * et dans le banc d'essai de l'hôte (tools/bt/). Écrit d'après la spécification Bluetooth Core 5.x
 * (vol. 3 parties A, F, G, H ; vol. 4 partie E) ; aucun code repris d'une autre pile.
 *
 * Un seul process, un seul fil : l'appelant donne les événements et l'ACL reçus (bthost_on_event,
 * bthost_on_acl), appelle bthost_pump après chaque lot et de temps en temps (délais), et reçoit les
 * paquets à envoyer par ops->send. */
#ifndef BTHOST_H
#define BTHOST_H

#include <stdint.h>
#include <stddef.h>

/* types de paquets HCI (H4) */
#define BT_PKT_CMD 1
#define BT_PKT_ACL 2
#define BT_PKT_EVT 4

/* propriétés d'une caractéristique (Core vol. 3 G 3.3.1.1) */
#define BT_PROP_READ 0x02
#define BT_PROP_WRITE_NR 0x04
#define BT_PROP_WRITE 0x08
#define BT_PROP_NOTIFY 0x10
#define BT_PROP_INDICATE 0x20

#define BT_ATT_MTU_MAX 517   /* la plus grande MTU ATT offerte */
#define BT_VALUE_MAX 512     /* la plus grande valeur d'attribut (Core vol. 3 F 3.2.9) */
#define BT_ATTR_MAX 64       /* attributs de la base GATT */
#define BT_POOL 8192         /* octets des valeurs (déclarations comprises) */
#define BT_CMD_QUEUE 16      /* commandes HCI en attente */
#define BT_PDU_QUEUE 32      /* PDU L2CAP en attente d'envoi */
#define BT_PDU_MAX (4 + BT_ATT_MTU_MAX)

/* codes de retour */
#define BT_OK 0
#define BT_ENOTCONN -107
#define BT_EAGAIN -11
#define BT_EINVAL -22
#define BT_ENOSPC -28
#define BT_EBUSY -16
#define BT_ENOTSUB -13 /* le client ne s'est pas abonné (CCCD) */

/* état de l'hôte */
enum bt_state { BT_ST_OFF, BT_ST_INIT, BT_ST_READY, BT_ST_ERROR };

struct bt_uuid {
	uint8_t len; /* 2 ou 16 */
	uint8_t b[16]; /* petit-boutiste, comme sur le fil */
};

struct bt_host_ops {
	void *ctx;
	/* un paquet à donner au contrôleur : type BT_PKT_CMD ou BT_PKT_ACL, sans l'octet H4 */
	void (*send)(void *ctx, int type, const uint8_t *p, int n);
	uint64_t (*now_ms)(void *ctx);
	void (*log)(void *ctx, const char *msg);
	/* octets aléatoires (adresse statique quand le contrôleur n'a pas d'adresse publique) */
	void (*random)(void *ctx, uint8_t *b, int n);
	/* événements pour l'application (tous facultatifs) */
	void (*on_ready)(void *ctx, const uint8_t addr[6], int random_addr);
	void (*on_connect)(void *ctx, const uint8_t peer[6], int peer_type);
	void (*on_disconnect)(void *ctx, int reason);
	void (*on_mtu)(void *ctx, int mtu);
	void (*on_write)(void *ctx, uint16_t handle, const uint8_t *d, int n, int with_rsp);
	void (*on_subscribe)(void *ctx, uint16_t handle, uint16_t cccd);
	void (*on_error)(void *ctx, const char *what, int code);
};

struct bt_attr {
	uint16_t handle;
	uint8_t kind; /* BT_K_* */
	uint8_t props; /* caractéristique : ses propriétés (aussi sur sa valeur et son CCCD) */
	struct bt_uuid type; /* le type de l'attribut */
	uint16_t len, cap; /* valeur : longueur, capacité dans le réservoir */
	uint16_t off; /* valeur : décalage dans le réservoir */
	uint16_t end; /* service : dernière poignée du groupe */
	uint16_t cccd; /* CCCD : valeur */
};

struct bt_pdu {
	uint16_t len; /* octets en p (en-tête L2CAP compris) */
	uint8_t p[BT_PDU_MAX];
};

struct bt_host {
	struct bt_host_ops ops;
	enum bt_state state;
	int init_step;
	uint16_t init_wait; /* opcode attendu par l'étape d'initialisation */
	uint64_t cmd_sent_ms; /* commande en vol (délai) */
	uint16_t cmd_inflight; /* opcode en vol, 0 sinon */

	/* contrôleur */
	uint8_t addr[6];
	int random_addr;
	uint16_t acl_mtu; /* octets de données par paquet ACL vers le contrôleur */
	uint16_t acl_total; /* paquets que le contrôleur garde */
	uint16_t acl_inflight;
	uint8_t hci_version;
	uint16_t manufacturer;

	/* commandes HCI : crédits et file */
	int cmd_credits;
	int cmd_head, cmd_count;
	uint16_t cmd_len[BT_CMD_QUEUE];
	uint8_t cmd_buf[BT_CMD_QUEUE][3 + 255];

	/* annonce */
	int adv_wanted, adv_on, adv_dirty;
	uint16_t adv_interval; /* unités de 0,625 ms */
	uint8_t adv_data[31], rsp_data[31];
	uint8_t adv_len, rsp_len;

	/* connexion (une seule) */
	uint16_t conn; /* poignée, 0xFFFF : aucune */
	uint8_t peer[6];
	int peer_type;
	uint16_t att_mtu;
	uint16_t rx_len, rx_want; /* rassemblage d'une PDU L2CAP reçue */
	uint8_t rx[BT_PDU_MAX + 64];
	int rx_overflow;
	/* écriture préparée (Prepare/Execute Write) */
	uint16_t prep_handle, prep_len;
	uint8_t prep[BT_VALUE_MAX];

	/* PDU à envoyer : file, et la PDU en cours de découpe */
	int pdu_head, pdu_count;
	struct bt_pdu pdus[BT_PDU_QUEUE];
	uint16_t pdu_sent; /* octets de la PDU de tête déjà partis */

	/* base GATT */
	int nattr;
	struct bt_attr attr[BT_ATTR_MAX];
	uint16_t pool_used;
	uint8_t pool[BT_POOL];
	uint16_t name_handle; /* valeur du nom GAP (0x2A00) */
	uint16_t user_start; /* première poignée des services de l'application */

	/* compteurs (bttest, journal) */
	uint32_t n_evt, n_acl_in, n_acl_out, n_cmd;
};

/* -- vie -- */
void bthost_init(struct bt_host *h, const struct bt_host_ops *ops);
/* lance l'initialisation du contrôleur (HCI Reset, adresse, tampons, masques) */
void bthost_start(struct bt_host *h);
/* un événement HCI reçu (sans l'octet H4) */
void bthost_on_event(struct bt_host *h, const uint8_t *e, int n);
/* un paquet ACL reçu (sans l'octet H4) */
void bthost_on_acl(struct bt_host *h, const uint8_t *a, int n);
/* envoie ce qui peut partir (commandes, fragments ACL) et surveille les délais ; à appeler souvent */
void bthost_pump(struct bt_host *h);

/* -- base GATT de l'application (avant l'annonce, hors connexion) --
 * Les services GAP (nom, apparence) et GATT viennent d'abord, posés par bthost_init. */
int bthost_gatt_reset(struct bt_host *h);
int bthost_gatt_service(struct bt_host *h, const struct bt_uuid *uuid); /* -> poignée du service */
/* une caractéristique : -> poignée de sa valeur (le CCCD suit si notify/indicate) */
int bthost_gatt_char(struct bt_host *h, const struct bt_uuid *uuid, int props, int cap);
int bthost_set_name(struct bt_host *h, const char *name, int n);
int bthost_set_value(struct bt_host *h, uint16_t handle, const uint8_t *d, int n);

/* -- annonce -- données d'annonce et de réponse au scan (31 octets au plus chacune), intervalle en ms */
int bthost_adv(struct bt_host *h, const uint8_t *adv, int adv_len, const uint8_t *rsp, int rsp_len,
	       int interval_ms);
int bthost_adv_enable(struct bt_host *h, int on);

/* -- connexion -- */
int bthost_notify(struct bt_host *h, uint16_t handle, const uint8_t *d, int n);
int bthost_disconnect(struct bt_host *h);
int bthost_connected(const struct bt_host *h);
int bthost_queue_room(const struct bt_host *h); /* PDU libres dans la file d'envoi */

/* -- outils -- */
int bt_uuid_parse(struct bt_uuid *u, const char *text); /* « 1800 » ou « 7fdd3d1c-38ea-… » -> 0 */
void bthost_put16(uint8_t *p, uint16_t v);
uint16_t bthost_get16(const uint8_t *p);

#endif
