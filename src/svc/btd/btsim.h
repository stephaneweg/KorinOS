/* btsim.h - contrôleur Bluetooth LE simulé, avec un central (le « téléphone ») attaché.
 *
 * Sert au banc d'essai de l'hôte (tools/bt/) et au transport « sim » de btd : on peut essayer toute la
 * pile, le service bt et l'app sans radio. Ce n'est pas un contrôleur complet : il répond aux commandes
 * qu'envoie bthost, tient les crédits ACL (Number Of Completed Packets), et laisse un programme d'essai
 * jouer le central : connexion, PDU L2CAP découpées en petits fragments, déconnexion.
 *
 * Les paquets vers l'hôte attendent dans une file (btsim_poll) : pas d'appel en retour, donc pas de
 * réentrance dans bthost. */
#ifndef BTSIM_H
#define BTSIM_H

#include <stdint.h>

#define BTSIM_OUT 128 /* paquets en attente vers l'hôte */
#define BTSIM_PKT 264 /* un paquet (événement de 255 octets au plus, ACL de 251 au plus) */
#define BTSIM_RX 32 /* PDU reçues de l'hôte, gardées pour le central */

struct btsim_pkt {
	uint8_t type; /* BT_PKT_EVT ou BT_PKT_ACL */
	uint16_t len;
	uint8_t p[BTSIM_PKT];
};

struct btsim_pdu {
	uint16_t cid, len;
	uint8_t p[1024];
};

struct btsim {
	/* réglages (avant le premier paquet) */
	uint16_t acl_mtu; /* octets de données par ACL, dans les deux sens (27 : le minimum LE) */
	uint8_t acl_total; /* paquets que le contrôleur garde */
	uint8_t public_addr; /* 1 : une adresse publique ; 0 : aucune (l'hôte doit poser une adresse aléatoire) */
	uint8_t le_buffers; /* 0 : LE Read Buffer Size rend 0 (tampons partagés) */
	uint8_t fail_op_hi, fail_op_lo; /* une commande à refuser (statut 0x0C), 0 : aucune */
	uint8_t silent; /* 1 : ne répond plus à aucune commande (essai du délai) */

	/* état vu par l'essai */
	int reset_seen;
	uint8_t addr[6], random_addr[6];
	int adv_enabled;
	uint8_t adv_params[15];
	uint8_t adv_data[31], rsp_data[31];
	int adv_len, rsp_len;
	uint16_t conn; /* 0xFFFF : aucune */
	int disconnect_reason; /* raison reçue de l'hôte (HCI Disconnect), -1 : aucune */
	uint16_t last_ltk_neg, last_param_reply; /* dernières poignées vues dans ces réponses */
	uint32_t n_cmd, n_acl_from_host, max_inflight_seen;
	int acl_inflight; /* ACL de l'hôte reçus mais pas encore « terminés » */
	int hold_completed; /* 1 : retient les Number Of Completed Packets (essai des crédits) */
	uint8_t ack_count; /* paquets retenus */
	int bad_acl; /* fragments hors règles reçus de l'hôte */

	/* rassemblage de la PDU de l'hôte en cours */
	uint8_t rx[1100];
	int rx_len, rx_want;

	struct btsim_pdu pdus[BTSIM_RX];
	int pdu_head, pdu_count;

	struct btsim_pkt out[BTSIM_OUT];
	int out_head, out_count;
	int overflow;
};

void btsim_init(struct btsim *s);
/* un paquet de l'hôte (type BT_PKT_CMD ou BT_PKT_ACL, sans l'octet H4) */
void btsim_from_host(struct btsim *s, int type, const uint8_t *p, int n);
/* prochain paquet pour l'hôte -> sa longueur, 0 : rien ; *type reçoit BT_PKT_EVT ou BT_PKT_ACL */
int btsim_poll(struct btsim *s, int *type, uint8_t *buf, int cap);

/* -- le central -- */
int btsim_connect(struct btsim *s, const uint8_t peer[6]); /* 0, ou -1 si l'annonce est arrêtée */
int btsim_disconnect(struct btsim *s, int reason); /* le central coupe */
/* une PDU L2CAP du central vers l'hôte, découpée en fragments de frag octets (0 : acl_mtu) */
int btsim_send(struct btsim *s, uint16_t cid, const uint8_t *p, int n, int frag);
/* prochaine PDU reçue de l'hôte -> sa longueur, -1 : rien */
int btsim_recv(struct btsim *s, uint16_t *cid, uint8_t *buf, int cap);
/* rend les crédits retenus (hold_completed) */
void btsim_release(struct btsim *s);

/* événements bruts (essais : LTK, paramètres de connexion, erreur matérielle) */
void btsim_event(struct btsim *s, uint8_t code, const uint8_t *p, int n);

#endif
