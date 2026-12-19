/* iwlfw.h : la partie du pilote iwl qui ne touche pas au matériel (docs/etude/WIFI-PC.md) :
 *   fw.c     le fichier du micrologiciel (en-tête TLV, sections, capacités, versions des commandes) ;
 *   cmds.c   les charges utiles des commandes envoyées au micrologiciel et la lecture de ses réponses
 *            (vivant, NVM, MCC, trames reçues, fin de balayage), à l'octet près ;
 *   ieee.c   les trames 802.11 reçues pendant un balayage (balises, réponses de sonde : SSID, canal,
 *            sécurité RSN/WPA) ;
 *   crypto.c SHA-1, HMAC-SHA1, PBKDF2 (PMK), PRF-SHA1 (PTK), AES-128 et son déballage de clé
 *            (RFC 3394) : le supplicant WPA2 de l'étape suivante.
 * Ces fichiers se compilent aussi sur la machine de construction (IWL_HOST) : tools/pc/iwltest les
 * essaie contre le vrai fichier .ucode, les vecteurs de la norme et des trames d'exemple.
 *
 * Les structures et numéros viennent de la documentation publique et ont été comparés, valeur par
 * valeur, au pilote iwlwifi de Linux (v6.12) ; rien n'en est recopié : tout est réécrit ici, en
 * octets (décalages explicites, petit-boutiste), sans structures « packed ». */
#ifndef IWLFW_H
#define IWLFW_H

#ifdef IWL_HOST
#include <stddef.h>
#include <stdint.h>
#include <string.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
#else
#include "korinrt.h"
#endif

/* ---- petit-boutiste */
static inline u16 le16(const u8 *p) { return (u16)(p[0] | p[1] << 8); }
static inline u32 le32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static inline u64 le64(const u8 *p) { return (u64)le32(p) | (u64)le32(p + 4) << 32; }
static inline void put16(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
static inline void put32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }
static inline void put64(u8 *p, u64 v) { put32(p, (u32)v); put32(p + 4, (u32)(v >> 32)); }

/* ======================================================================== fw.c */

#define FW_MAGIC 0x0a4c5749u       /* « IWL\n » */
#define FW_HDR_SIZE 88             /* 0, magic, texte (64), ver, build, 8 o ignorés */
#define FW_SEC_CPU_SEPARATOR 0xFFFFCCCCu /* entre les sections du LMAC et de l'UMAC */
#define FW_SEC_PAGING_SEPARATOR 0xAAAABBBBu /* entre l'UMAC et la pagination */
#define FW_MAX_SEC 96
#define FW_MAX_DRAM 64             /* entrées de chaque tableau du « context info » */

/* types de TLV utilisés (les autres sont comptés et laissés) */
#define TLV_FLAGS 18
#define TLV_SEC_RT 19
#define TLV_SEC_INIT 20
#define TLV_DEF_CALIB 22
#define TLV_PHY_SKU 23
#define TLV_SECURE_SEC_RT 24
#define TLV_NUM_OF_CPU 27
#define TLV_API_CHANGES_SET 29
#define TLV_ENABLED_CAPABILITIES 30
#define TLV_N_SCAN_CHANNELS 31
#define TLV_PAGING 32
#define TLV_FW_VERSION 36
#define TLV_CMD_VERSIONS 48
#define TLV_IML 52
#define TLV_FW_NUM_STATIONS 0x100

/* capacités (TLV 30) et changements d'API (TLV 29) : numéros de bit */
#define CAPA_LAR_SUPPORT 1
#define CAPA_UMAC_SCAN 2
#define CAPA_DS_PARAM_SET_IE 9
#define CAPA_DQA_SUPPORT 12
#define CAPA_SOC_LATENCY 37
#define CAPA_ULTRA_HB_CHANNELS 48
#define CAPA_SET_LTR_GEN2 50
#define CAPA_FW_RESET_HANDSHAKE 57
#define CAPA_BT_MPLUT 67
#define CAPA_MCC_UPDATE_11AX 89
#define CAPA_TLC_OFFLOAD 43  /* le micrologiciel choisit le débit (TLC_MNG_CONFIG_CMD) */
#define CAPA_BAID_ML 63      /* sessions block ack de réception par RX_BAID_ALLOCATION_CONFIG_CMD */
#define API_WIFI_MCC_UPDATE 9
#define API_STA_TYPE 30
#define API_ADAPTIVE_DWELL 32
#define API_REGULATORY_NVM_INFO 48
#define API_REDUCED_SCAN_CONFIG 56
#define API_MBSSID_HE 52 /* STA_HE_CTXT_CMD v2 */

struct fw_sec {
	const u8 *data; /* charge utile (après le décalage de 4 o) */
	u32 len;
	u32 offset;     /* adresse dans la puce, ou un séparateur */
};

struct fw_image {
	char human[65];          /* « release/core74::3cda2a2c » */
	u32 ucode_ver, build;    /* de l'en-tête */
	u32 ver[3];              /* TLV 36 : 77, 0x3cda2a2c, 0 → « 77.3cda2a2c.0 » */
	int has_ver;
	int nsec;
	struct fw_sec sec[FW_MAX_SEC];
	int n_lmac, n_umac, n_paging; /* sections de chaque part (séparateurs exclus) */
	int umac_first, paging_first; /* rang de la première section de l'UMAC, de la pagination */
	int n_init;              /* sections INIT (TLV 20) : 0 pour un micrologiciel « unifié » */
	u32 capa[4], api[4];     /* 128 bits chacun */
	u32 phy_config;          /* TLV 23 */
	u32 calib_flow, calib_event; /* TLV 22 de l'image REGULAR (0) */
	u32 n_scan_channels, num_stations, num_cpu, flags;
	const u8 *cmd_versions;  /* TLV 48 : (cmd, groupe, version, version de la notification) */
	u32 n_cmd_versions;
	int paging_tlv, iml;
	u32 n_tlv, n_dbg_tlv;
};

#define FWE_SHORT -1   /* fichier trop court */
#define FWE_MAGIC -2   /* pas un fichier TLV d'iwlwifi */
#define FWE_TLV -3     /* un TLV dépasse la fin */
#define FWE_MANY -4    /* trop de sections */
#define FWE_LAYOUT -5  /* séparateurs absents (pas le format « gen2 ») */

int fw_parse(struct fw_image *fw, const u8 *d, u32 len);
const char *fw_err(int e);
int fw_capa(const struct fw_image *fw, unsigned bit);
int fw_api(const struct fw_image *fw, unsigned bit);
/* version de la commande (groupe, cmd) ; dflt si absente ou 99 (« inconnue ») */
int fw_cmd_ver(const struct fw_image *fw, u8 grp, u8 cmd, int dflt);
int fw_notif_ver(const struct fw_image *fw, u8 grp, u8 cmd, int dflt);
u32 fw_total_bytes(const struct fw_image *fw);

/* ---- le nom du fichier, d'après CSR_HW_REV et CSR_HW_RF_ID (comme iwlwifi : type du MAC
 * (bits 15:4) et étape (bits 3:0) ; type de RF (bits 23:12)) → « iwlwifi-QuZ-a0-hr-b0 » ou 0 */
const char *fw_name_for(u32 hw_rev, u32 rf_id);

/* ======================================================================== cmds.c */

/* groupes et commandes (identifiants publics de l'API des commandes hôtes) */
#define GRP_LEGACY 0x0
#define GRP_LONG 0x1
#define GRP_SYSTEM 0x2
#define GRP_MAC_CONF 0x3
#define GRP_PHY_OPS 0x4
#define GRP_DATA_PATH 0x5
#define GRP_REGULATORY 0xc
#define GRP_DEBUG 0xf

#define C_ALIVE 0x01
#define C_REPLY_ERROR 0x02
#define C_INIT_COMPLETE 0x04
#define C_SCAN_CFG 0x0c
#define C_SCAN_REQ_UMAC 0x0d
#define C_SCAN_ABORT_UMAC 0x0e
#define C_SCAN_COMPLETE_UMAC 0x0f
#define C_TX_ANT_CFG 0x98
#define C_BT_CONFIG 0x9b
#define C_SCAN_ITER_COMPLETE_UMAC 0xb5
#define C_RX_MPDU 0xc1
#define C_MCC_UPDATE 0xc8
#define C_MCC_CHUB_UPDATE 0xc9
#define C_DEBUG_LOG_MSG 0xf7
#define C_SYS_SOC_CONFIG 0x01
#define C_SYS_INIT_EXT_CFG 0x03
#define C_DP_DQA_ENABLE 0x00
#define C_REG_NVM_ACCESS_COMPLETE 0x00
#define C_REG_NVM_GET_INFO 0x02
#define C_REG_PNVM_INIT_COMPLETE 0xfe

#define ALIVE_OK 0xCAFE

struct alive_info {
	u16 status, flags;
	u32 lmac_major, lmac_minor, umac_major, umac_minor;
	u32 lmac_err, umac_err, scd_base, lmac_log;
	u32 sku_id[3];
	int version_by_len; /* 3, 4, 5/6 : d'après la longueur */
};
int parse_alive(const u8 *p, u32 len, struct alive_info *a);

#define NVM_CHANNELS 51 /* 1-14 puis 36…181 (les canaux « ext » des 22000) */
extern const u8 nvm_channel_list[NVM_CHANNELS];
struct nvm_info {
	u32 flags, mac_sku, tx_chains, rx_chains, lar, n_channels;
	u16 nvm_version;
	u8 board_type, n_hw_addrs;
	u32 ch_flags[NVM_CHANNELS];
};
#define NVM_INFO_V4_LEN 468
int parse_nvm_info(const u8 *p, u32 len, struct nvm_info *n);
#define NVM_CH_VALID 0x01
#define NVM_CH_ACTIVE 0x08
#define NVM_CH_RADAR 0x10
#define NVM_SKU_24 0x01
#define NVM_SKU_52 0x02
#define NVM_SKU_11N 0x04
#define NVM_SKU_11AC 0x08
#define NVM_SKU_11AX 0x10

/* tailles exactes des charges des commandes envoyées (versions du TLV 48 du micrologiciel 77) : une taille fausse
 * fait tomber le micrologiciel (3e essai du 13/11 : MCC_UPDATE en 32 octets au lieu de 28, assertion 0x201002fd) */
#define INIT_EXT_CFG_LEN 4  /* init_flags */
#define NVM_ACCESS_COMPLETE_LEN 4
#define NVM_GET_INFO_LEN 4
#define TX_ANT_CFG_LEN 4    /* valid */
#define BT_CONFIG_LEN 8     /* mode, enabled_modules (v6) */
#define SOC_CONFIG_LEN 8    /* flags, latency (v2) */
#define MCC_CMD_LEN 28      /* mcc 16, source 8, réservé 8, key 32, réservé 20 o (LAR_UPDATE_MCC_CMD v2 ; v1 au TLV) */
#define SCAN_CFG_LEN 12
/* la station (assoc.c) */
#define MAC_CTX_LEN 148     /* MAC_CONTEXT_CMD : en-tête, données communes, 5 AC, données de la station */
#define PHY_CTX_LEN 32      /* PHY_CONTEXT_CMD v4 (canal sur 32 bits) */
#define RLC_LEN 32          /* RLC_CONFIG_CMD v2 */
#define BINDING_LEN 28      /* BINDING_CONTEXT_CMD v2 (avec lmac_id) */
#define SESSION_PROT_LEN 24 /* SESSION_PROTECTION_CMD */
#define ADD_STA_LEN 48      /* ADD_STA v12 */
#define ADD_STA_KEY_LEN 76  /* ADD_STA_KEY v3 */
#define SCD_QUEUE_LEN 36    /* SCD_QUEUE_CONFIG_CMD v3 */
#define RX_BAID_CFG_LEN 16 /* RX_BAID_ALLOCATION_CONFIG_CMD v2 : action, union (alloc : sta_mask, tid, 3, ssn, win) */
#define TX_CMD_LEN 20       /* commande TX gen2 (sans l'en-tête 802.11) */     /* cam, promisc, bcast_sta_id, réservé, tx_chains, rx_chains (v5) */

struct mcc_info {
	u32 status, n_channels;
	char alpha2[3];
	u8 source;
};
int parse_mcc_resp(const u8 *p, u32 len, int v4, struct mcc_info *m);

/* MAC : CSR « strap » puis OTP (deux mots lus à 0x388/0x38C puis 0x380/0x384) */
void mac_from_csr(u32 w0, u32 w1, u8 mac[6]);
int mac_valid(const u8 mac[6]);

/* ---- le balayage (SCAN_REQ_UMAC versions 14 à 17 : même disposition, 1940 octets) */
#define SCAN_REQ_V14_LEN 1940
#define SCAN_MAX_CH 67
struct scan_params {
	int version;       /* 14..17 */
	int passive;       /* aucune sonde (balises seulement) */
	const u8 *mac;     /* adresse source des sondes */
	int n_ch;
	u8 ch[SCAN_MAX_CH];
	const u8 *ssid;    /* sonde dirigée (0 : générique) */
	int ssid_len;
	u32 uid;
	int assoc;         /* associé : temps hors canal et suspension (120 et 30 TU), comme iwlwifi */
};
/* -> longueur écrite (SCAN_REQ_V14_LEN) ; buf de 2048 octets au moins */
u32 build_scan_req(u8 *buf, const struct scan_params *sp);
/* décalages publics, pour l'essai */
#define SR_GENERAL 8
#define SR_CHANNEL (SR_GENERAL + 36)
#define SR_PERIODIC (SR_CHANNEL + 4 + 67 * 8)
#define SR_PROBE (SR_PERIODIC + 12)
#define SR_PREQ_BUF (SR_PROBE + 20)
#define SR_DIRECT (SR_PROBE + 532 + 4)

struct scan_done {
	u32 uid;
	u8 last_schedule, last_iter, status, ebs_status;
	u32 time_from_last_iter;
};
int parse_scan_complete(const u8 *p, u32 len, struct scan_done *d);

/* ---- une trame reçue (REPLY_RX_MPDU_CMD, descripteur de 48 o des 22000) */
#define RX_DESC_V1 48
struct rx_frame {
	const u8 *frame;  /* l'en-tête 802.11 */
	u32 len;          /* sans le bourrage */
	u32 status;
	int signal;       /* dBm (le plus fort des deux chaînes), -128 inconnu */
	u8 channel;
	int pad;          /* 2 octets de bourrage après l'en-tête (enlevés par rx_frame_copy) */
	u32 reorder;      /* réordonnancement (DW6) : NSSN 0-11, SN 12-23, BAID 24-30, « SN ancien » 31 */
	u8 amsdu;         /* sous-trame d'un A-MSDU défait par la puce */
	u8 amsdu_info;    /* n° de la sous-trame (bits 0-6), dernière (bit 7) */
	u32 hdrlen;
	u32 gp2;          /* horloge de la puce (µs) au début de la trame */
	u32 rate;         /* rate_n_flags de la réception (format 2, comme le TLC : notification TX_CMD v7) */
};
#define RX_MIC_OK 0x40
#define RX_SEC_MASK 0x700
#define RX_SEC_NONE 0x000
#define RX_SEC_CCM 0x200
#define RX_SEC_TKIP 0x300
#define RX_DECRYPTED 0x800
int parse_rx_mpdu(const u8 *p, u32 len, struct rx_frame *f);
#define RX_CRC_OK 0x1
#define RX_OVERRUN_OK 0x2
#define RX_DUPLICATE (1u << 22) /* doublon vu par la puce (session block ack) */
#define RX_BAID_NONE 0x7f       /* (pas de session block ack pour cette trame) */

/* ---- context info (1792 o) : version (mac_id, 0, taille en mots), contrôle (TFD longs, taille de l'anneau
 * de réception en log2, taille des RB), RBD libres, utilisés, statut, file des commandes (adresse, log2 - 3),
 * puis les adresses des sections : UMAC à +192, LMAC à +704, pages à +1216 (64 entrées de 8 o chacune).
 * rings_pa : trois pages (RBD libres, utilisés, statut) ; sec_pa[i] : adresse de la section i de fw */
#define CTXT_INFO_SIZE 1792
#define CI_RXQ_LOG2 9 /* 512 RBD */
#define CI_RB_4K 4
void build_ctxt_info(u8 *c, u32 hw_rev, u64 rings_pa, u64 tfd_pa, const struct fw_image *fw, const u64 *sec_pa);

/* ======================================================================== ieee.c */

#define SEC_OPEN 0  /* (même codage que l'entrée de 48 o de wifi_scan, docs/RESEAU.md 4.3) */
#define SEC_WEP 1
#define SEC_WPA 2
#define SEC_WPA2 3
#define SEC_WPA3 4  /* proposé : SAE seulement (WPA2/WPA3 de transition : SEC_WPA2, drapeau AKM) */
#define SEC_ENT 5   /* proposé : 802.1X (entreprise), pas pris en charge */

#define AKM_PSK 0x01
#define AKM_SAE 0x02
#define AKM_8021X 0x04
#define AKM_PSK256 0x08
#define AKM_OWE 0x10
#define AKM_OTHER 0x80
#define CIPH_CCMP 0x01
#define CIPH_TKIP 0x02
#define CIPH_GCMP 0x04
#define CIPH_WEP 0x08
#define CIPH_OTHER 0x80

struct bss {
	u8 bssid[6];
	u8 ssid[33];
	u8 ssid_len;
	u8 channel;     /* de l'élément DS (2,4 GHz) ou HT, sinon celui de la réception */
	int signal;     /* dBm */
	u16 capab, beacon_int;
	u8 sec;         /* SEC_* */
	u8 akm, pairwise, group, wpa1, rsn, mfpc, mfpr;
	u8 ht, vht, he;
	int probe_resp;
	int seen;
	u8 rates[16];   /* débits annoncés (500 kb/s, bit 7 : de base), éléments 1 et 50 */
	u8 n_rates;
	u8 dtim_count, dtim_period; /* élément TIM (balises) */
	u64 tsf;        /* horodatage de la trame */
	/* ce que le point d'accès offre au-delà de 802.11a/g (ht.c s'en sert pour l'association) */
	u16 ht_cap;     /* HT Capabilities Info (élément 45) */
	u8 ht_ampdu;    /* paramètres A-MPDU : facteur (bits 0-1), densité (bits 2-4) */
	u8 ht_mcs[2];   /* MCS que le point d'accès reçoit : 0-7, 8-15 */
	u8 ht_op, ht_op_sec; /* élément 61 vu ; secondaire (bits 0-1 : 0 aucun, 1 au-dessus, 3 au-dessous), bit 2 : 40 MHz */
	u16 ht_op_mode; /* protection HT (bits 0-1) */
	u32 vht_cap;    /* VHT Capabilities Info (élément 191) */
	u16 vht_rx_mcs; /* MCS VHT reçus (2 bits par flux) */
	u8 vht_op, vht_op_width, vht_seg0, vht_seg1; /* élément 192 */
	u8 erp;         /* élément ERP (2,4 GHz) : bit 1 « Use_Protection » */
	u8 wmm, wmm_params; /* WMM annoncé ; ses paramètres EDCA connus */
	u8 wmm_ac[4][4];    /* par ACI (BE, BK, VI, VO) : ACI/AIFSN, ECWmin/max, TXOP (32 µs) */
	/* HE (802.11ax-2021 9.4.2.248 à 9.4.2.251 : éléments d'extension 35, 36, 38) */
	u8 he_mac[6], he_phy[11]; /* HE MAC et PHY Capabilities Information */
	u16 he_rx_mcs80;  /* MCS HE que le point d'accès reçoit jusqu'à 80 MHz (2 bits par flux : 0-7, 0-9, 0-11, aucun) */
	u8 he_ppe[24], he_ppe_len; /* seuils PPE (s'il y en a : he_phy[6] bit 7) */
	u8 he_op;         /* élément HE Operation vu */
	u32 he_op_params; /* paramètres (bits 0-23 : PE par défaut, seuil RTS…) et couleur BSS (bits 24-31) */
	u8 mu_edca;       /* élément MU EDCA Parameter Set vu */
	u8 mu_edca_ac[4][3]; /* par ACI (BE, BK, VI, VO) : ACI/AIFSN, ECWmin/max, minuteur MU EDCA (8 TU) */
};
/* une balise (sous-type 8) ou une réponse de sonde (5) : l'en-tête (24 o) et le corps (après le
 * bourrage éventuel) → 1 et *b rempli ; 0 sinon */
int parse_beacon(const u8 *hdr, const u8 *body, u32 blen, int rx_channel, int signal, struct bss *b);
const char *sec_name(const struct bss *b);
/* RSN (élément 48) ou WPA (élément 221 00:50:F2:01) -> 0 ou < 0 si illisible */
int parse_rsn(const u8 *ie, u32 len, int wpa1, struct bss *b);

/* ======================================================================== crypto.c */

void sha1(const u8 *data, u32 len, u8 out[20]);
void hmac_sha1(const u8 *key, u32 klen, const u8 *data, u32 len, u8 out[20]);
void hmac_sha1_v(const u8 *key, u32 klen, int n, const u8 *const *data, const u32 *lens, u8 out[20]);
/* PMK de WPA2-personnel : PBKDF2-HMAC-SHA1(phrase, SSID, 4096, 32) */
void wpa_pmk(const char *pass, const u8 *ssid, u32 ssid_len, u8 pmk[32]);
void pbkdf2_sha1(const u8 *pass, u32 plen, const u8 *salt, u32 slen, u32 iter, u8 *out, u32 olen);
/* PRF-SHA1 de 802.11i (clé, étiquette, données) -> olen octets */
void prf_sha1(const u8 *key, u32 klen, const char *label, const u8 *data, u32 dlen, u8 *out, u32 olen);
/* PTK = PRF-384(PMK, « Pairwise key expansion », min/max(AA,SPA) || min/max(ANonce,SNonce)) :
 * KCK 16, KEK 16, TK 16 (CCMP) */
void wpa_ptk(const u8 pmk[32], const u8 aa[6], const u8 spa[6], const u8 anonce[32], const u8 snonce[32],
	     u8 ptk[48]);
/* MIC d'une trame EAPOL-Key (champ MIC à zéro) : HMAC-SHA1 tronqué à 16 octets (version 2) */
void eapol_mic(const u8 kck[16], const u8 *eapol, u32 len, u8 mic[16]);
void aes128_encrypt(const u8 key[16], const u8 in[16], u8 out[16]);
/* RFC 3394 : n blocs de 8 o chiffrés (n+1 en entrée) -> 0 si l'IV est juste */
int aes_unwrap(const u8 kek[16], const u8 *in, u32 inlen, u8 *out);
/* RFC 3394 : emballage (pour les essais : le rôle du point d'accès) ; inlen multiple de 8 */
void aes_wrap(const u8 kek[16], const u8 *in, u32 inlen, u8 *out);

/* ======================================================================== mlme.c */

/* trames de gestion et de données (802.11-2020 9.3), supplicant WPA2-personnel (12.7.6) */
#define FC_AUTH 0x00b0
#define FC_ASSOC_REQ 0x0000
#define FC_ASSOC_RESP 0x0010
#define FC_DEAUTH 0x00c0
#define FC_DISASSOC 0x00a0
#define FC_DATA 0x0008
#define FC_QOS_DATA 0x0088
#define FC_ACTION 0x00d0
#define FC_RETRY 0x0800
#define FC_TODS 0x0100
#define FC_FROMDS 0x0200
#define FC_PROTECTED 0x4000
#define ETH_P_EAPOL 0x888e

/* authentification « système ouvert », n° 1 -> longueur */
u32 build_auth(u8 *f, const u8 bssid[6], const u8 sa[6], u16 seq);
/* demande d'association (sans HT ni WMM : station 802.11a/g) ; rsn : l'élément RSN (0 : réseau
 * ouvert) -> longueur */
u32 build_assoc_req(u8 *f, const struct bss *b, const u8 sa[6], u16 seq, const u8 *rsn, u32 rsn_len);
/* la même, suivie des éléments extra (HT, VHT, WMM : ht_assoc_ies) */
u32 build_assoc_req_ex(u8 *f, const struct bss *b, const u8 sa[6], u16 seq, const u8 *rsn, u32 rsn_len,
		       const u8 *extra, u32 extra_len);
/* l'élément RSN que la station annonce : CCMP par paire, le chiffrement de groupe du point d'accès,
 * PSK -> longueur (22), 0 si le réseau ne s'y prête pas */
u32 build_rsn_ie(u8 *out, const struct bss *b);
/* réponse d'authentification ou d'association : statut (0 : réussi), AID ; -> 0, < 0 illisible */
int parse_auth_resp(const u8 *f, u32 len, u16 *status);
int parse_assoc_resp(const u8 *f, u32 len, u16 *status, u16 *aid);
/* trame Ethernet (dst, src, type, données) -> trame 802.11 de données vers le point d'accès (en-tête
 * 24 o + LLC/SNAP) -> longueur ; 0 si trop longue */
u32 eth_to_80211(u8 *f, const u8 *eth, u32 len, const u8 bssid[6], const u8 sa[6], u16 seq, int prot);
/* en QoS data (en-tête de 26 o, TID) */
u32 eth_to_80211_qos(u8 *f, const u8 *eth, u32 len, const u8 bssid[6], const u8 sa[6], u16 seq, int prot, u8 tid);
/* A-MSDU vers le point d'accès (802.11-2020 9.3.2.2) : en-tête QoS data de 26 octets, bit « A-MSDU présent »,
 * adresse 3 = BSSID (comme ieee80211_amsdu_prepare_head) -> 26 ; puis des sous-trames DA, SA, longueur (gros
 * boutiste), LLC/SNAP, données, chacune bourrée à 4 octets avant la suivante. amsdu_add -> nouvelle longueur
 * de la trame, 0 si le corps dépasserait max octets (la trame est alors inchangée) */
#define AMSDU_HDR 26
u32 amsdu_hdr(u8 *f, const u8 bssid[6], const u8 sa[6], int prot, u8 tid);
u32 amsdu_add(u8 *f, u32 n, const u8 *eth, u32 len, u32 max);
/* trame 802.11 de données reçue (en-tête de hdrlen octets, crypt octets d'en-tête CCMP à sauter)
 * -> trame Ethernet dans out (1544 o au moins) -> longueur, 0 si ce n'est pas une trame à remettre */
u32 wlan_to_eth(u8 *out, const u8 *f, u32 len, u32 hdrlen, u32 crypt);
/* la même pour une trame reçue : les 2 octets de bourrage que la puce met après un en-tête de 26 o (QoS) sont
 * sautés, sans rien retirer de la fin (f->len est la longueur sans le bourrage) */
u32 rx_to_eth(u8 *out, const struct rx_frame *f, u32 crypt);

/* ---- le supplicant (4 voies, puis renouvellement de la clé de groupe) */
#define SUP_IDLE 0
#define SUP_WAIT_M1 1
#define SUP_WAIT_M3 2
#define SUP_DONE 3
#define SUP_FAIL 4
#define SUP_EV_NONE 0
#define SUP_EV_SEND 1   /* une trame EAPOL à envoyer (out) */
#define SUP_EV_PTK 2    /* message 4 à envoyer, puis PTK et GTK à installer */
#define SUP_EV_GTK 4    /* nouvelle GTK (et sa réponse à envoyer) */
#define SUP_EV_BAD 8    /* trame refusée (MIC faux, compteur rejoué…) */
struct supplicant {
	int state;
	u8 pmk[32], ptk[48]; /* KCK 0-15, KEK 16-31, TK 32-47 */
	u8 aa[6], spa[6];
	u8 anonce[32], snonce[32];
	u8 replay[8];
	int have_replay;
	u8 rsn_ie[64];
	u32 rsn_len;
	u8 gtk[32];
	u32 gtk_len;
	u8 gtk_idx;
	u8 gtk_rsc[8];
	u8 group_cipher; /* CIPH_* */
	int bad_mic;
	u8 tptk[48];  /* E65 : la PTK du message 1, adoptée seulement après un message 3 au MIC juste */
	int rx_plain; /* (posé par l'appelant) cette trame est arrivée en clair alors que les clés sont posées */
};
void sup_init(struct supplicant *s, const u8 pmk[32], const u8 aa[6], const u8 spa[6], const u8 *rsn_ie,
	      u32 rsn_len, u8 group_cipher, const u8 snonce[32]);
/* une trame EAPOL reçue (du champ version) -> SUP_EV_* ; *out_len : la réponse à envoyer (EAPOL) */
int sup_rx(struct supplicant *s, const u8 *eapol, u32 len, u8 *out, u32 *out_len);

/* ======================================================================== ht.c */

/* Au-delà de 802.11a/g, comme iwlwifi (mvm) avec mac80211 : HT, VHT et HE annoncés à l'association, la
 * largeur du canal (20, 40, 80 MHz), le débit choisi par le micrologiciel (TLC), les sessions block ack
 * de réception (ADDBA) et le réordonnancement des trames agrégées. Sans matériel (essayé par iwltest). */

#define LM_AG 0   /* 802.11a/g : débit fixé par l'hôte (comme avant) */
#define LM_HT 1   /* 802.11n */
#define LM_VHT 2  /* 802.11ac (5 GHz) */
#define LM_HE 3   /* 802.11ax voulu (link_choose) : le lien reste HT ou VHT, avec lc->he en plus */
#define LW_20 0
#define LW_40 1
#define LW_80 2

/* ce que la puce annonce (iwlwifi, iwl_init_ht_hw_capab et iwl_init_vht_hw_capab pour les 22000 à deux
 * antennes ; A-MSDU de 3839/3895 octets au plus : RB de 4 Ko) */
#define OUR_HT_CAP 0x11ed    /* LDPC, 20/40, SM PS coupé, SGI 20 et 40, TX STBC, RX STBC 1, DSSS/CCK 40 */
#define OUR_HT_AMPDU 0x17    /* 64 Ko, densité 4 µs */
#define OUR_VHT_CAP 0x038071b0u /* RX LDPC, SGI 80, TX STBC, RX STBC 1, SU beamformee (4 STS), A-MPDU 1 Mo */
#define OUR_VHT_MCS 0xfffau  /* MCS 0-9 sur 1 et 2 flux */
/* HE (iwl_iftype_cap, station, et iwl_nvm_fixup_sband_iftd pour une AX201 2x2, RF « HR ») sans 160 MHz, que
 * le pilote ne fait pas : plus de 160 MHz ni d'UL 2x996 ni de PPDU 20/80 dans 160 ; la largeur et
 * l'exposant A-MPDU (bande) sont posés à l'envoi */
#define OUR_HE_MAC {0x01, 0x78, 0x20, 0x82, 0xc0, 0xa3}
#define OUR_HE_PHY {0x00, 0x3f, 0x0e, 0x09, 0xfd, 0x09, 0x8c, 0x16, 0x02, 0xf0, 0x01}
#define OUR_HE_MCS 0xfffau   /* MCS 0-11 sur 1 et 2 flux, en réception et en émission */
#define OUR_HE_PPE {0x61, 0x1c, 0xc7, 0x71} /* seuils PPE de iwlwifi (PPET16 0, PPET8 7) */

struct link_conf {
	int mode;          /* LM_* */
	int wmm;           /* station QoS (WMM) */
	int width;         /* LW_* */
	u8 primary;        /* canal primaire (celui du contexte PHY) */
	u8 center;         /* canal central (40 : primaire ± 2, 80 : le bloc de 4 canaux) */
	u8 ctrl_pos;       /* position du primaire, codée pour le contexte PHY */
	int nss;           /* flux que le point d'accès reçoit (1 ou 2) */
	int smps;          /* économie MIMO du point d'accès : 0 statique, 1 dynamique, 3 coupée */
	u32 agg_size;      /* exposant de la taille A-MPDU du point d'accès (0 : 8 Ko … 7 : 1 Mo) */
	u32 dens;          /* densité MPDU du point d'accès */
	u8 sgi;            /* SGI permis : bit 0 20 MHz, bit 1 40, bit 2 80 */
	int ldpc, stbc;
	u16 ht_rates[2];   /* MCS de l'émission vers le point d'accès, par flux (TLC) */
	u16 non_ht;        /* débits a/b/g (indices TLC 0-11) */
	u8 prot;           /* protection : bit 0 TGG (ERP), bit 1 HT */
	u16 max_mpdu;      /* MPDU le plus long que le point d'accès reçoit (A-MSDU à l'émission ; 0 : aucun) */
	int he;            /* 802.11ax en plus de HT/VHT */
	u16 he_rates[2];   /* MCS HE de l'émission vers le point d'accès, par flux (TLC) */
	u8 he_stbc, he_ldpc, he_dcm; /* le point d'accès reçoit STBC (≤ 80 MHz), LDPC, DCM */
};
/* allowed : largeurs permises par la régulation sur ce canal (bit LW_*) ; want : mode et largeur voulus
 * (/etc/iwl.txt) ; -> 0 */
int link_choose(const struct bss *b, int want_mode, int want_width, u32 allowed, struct link_conf *lc);
const char *link_name(const struct link_conf *lc); /* « VHT 80 MHz », « HT 20 MHz », « a/g » */
/* éléments ajoutés à la demande d'association (HT, VHT, WMM) -> longueur */
u32 ht_assoc_ies(u8 *out, const struct bss *b, const struct link_conf *lc);
/* STA_HE_CTXT_CMD (comme iwl_mvm_cfg_he_sta) : versions 1 (80 octets), 2 (88) et 3 (92 : seuils PPE sur 5
 * largeurs) ; drapeaux HTC, seuils PPE (ou remplissage nominal), couleur BSS, PE par défaut, seuil RTS,
 * MU EDCA -> longueur, 0 si version inconnue */
#define HE_STA_CTXT_MAX 92
u32 build_he_sta_cmd(u8 *c, const struct bss *b, u8 sta_id, int ver);
/* débit théorique le plus haut du lien (Mb/s) */
u32 link_max_mbps(const struct link_conf *lc);

/* TLC_MNG_CONFIG_CMD v4 (28 octets) ; width : LW_* annoncée (20 MHz tant que la station n'est pas autorisée) */
#define TLC_CFG_LEN 28
u32 build_tlc_cmd(u8 *c, const struct link_conf *lc, u8 sta_id, u8 chains, int width);
/* débit rate_n_flags (format 2 des 22000 : MCS 0-3, NSS 4, type 8-10, largeur 11-13, GI 20-22) ->
 * Mb/s × 10, et sa description (« VHT MCS 7 2x2 80 MHz ») */
u32 rate_mbps10(u32 rate);
void rate_name(u32 rate, char *out, u32 max);

/* ---- block ack (802.11-2020 9.6.4) : action « Block Ack » (catégorie 3) */
struct addba {
	u8 dialog, tid, policy, amsdu;
	u16 buf_size, timeout, ssn;
};
#define BA_ADDBA_REQ 0
#define BA_ADDBA_RESP 1
#define BA_DELBA 2
/* corps de la trame d'action (après l'en-tête de 24 o) -> action (BA_*), -1 si ce n'est pas un block ack */
int parse_ba_action(const u8 *body, u32 len, struct addba *a, u16 *delba_tid);
/* réponse ADDBA (statut 0 : accepté) -> longueur */
u32 build_addba_resp(u8 *f, const u8 bssid[6], const u8 sa[6], u16 seq, const struct addba *a, u16 win, u16 status);
/* DELBA (destinataire : nous) -> longueur */
u32 build_delba(u8 *f, const u8 bssid[6], const u8 sa[6], u16 seq, u8 tid, u16 reason);

/* ---- émission agrégée (A-MPDU) : avec le TLC, la puce ouvre elle-même les sessions block ack d'émission
 * (ADDBA vers le point d'accès, comme TX_AMPDU_SETUP_IN_HW de mvm) et rend les places des trames agrégées par
 * la notification de block ack compressée (BA_NOTIF 0xc5, COMPRESSED_BA_RES v4 à v7), pas par des réponses TX */
#define BA_NOTIF_TFD_MAX 8
struct ba_notif {
	u32 flags;       /* 0 : block ack reçu, 1 : après un BAR, 2 : pas de block ack… */
	u8 sta_id;
	u16 txed, done;  /* trames de l'A-MPDU, accusées */
	u16 n;           /* files décrites (au plus BA_NOTIF_TFD_MAX gardées) */
	struct {
		u16 qid, idx; /* file, indice de la première trame non accusée */
		u8 tid;
	} q[BA_NOTIF_TFD_MAX];
};
/* -> 0, -1 si trop courte */
int parse_ba_notif(const u8 *p, u32 len, struct ba_notif *o);
/* places rendues jusqu'à idx (exclu, n° de TFD donné modulo la taille n de la file, une puissance de 2) : le
 * nouveau pointeur de lecture (r et w tournent modulo wrap, n <= wrap) ; r tel quel si idx est hors de ]r, w]
 * (réponse en retard sur un block ack, comme iwl_txq_reclaim) */
u32 txq_reclaim(u32 r, u32 w, u32 idx, u32 n, u32 wrap);

/* ---- réordonnancement (comme iwl_mvm_reorder) : la puce garde la session (accusés, BAR) et donne pour
 * chaque trame son SN et le NSSN ; on retient les trames jusqu'à ce que le NSSN les libère. Les trames
 * sont gardées converties en Ethernet, dans une réserve commune. */
#define RO_WIN 64        /* fenêtre accordée au point d'accès */
#define RO_POOL 512      /* trames retenues en tout (64 places x 2 sous-trames d'A-MSDU x 4 sessions) */
#define RO_FRAME 1544
typedef void (*ro_deliver_fn)(const u8 *eth, u32 len);
struct ro_buf {
	int on, valid;
	u8 tid, baid;
	u16 size, head;    /* taille de la fenêtre, prochain SN attendu */
	int stored;
	short first[RO_WIN], last[RO_WIN]; /* trames retenues par place (-1 : aucune) */
	u32 n_held, n_drop, n_old;
	u32 n_full; /* réserve pleine : ce qui était retenu est parti dans le désordre */
};
void ro_init(void);
void ro_start(struct ro_buf *r, u8 tid, u8 baid, u16 ssn, u16 size);
/* une trame de la session (déjà convertie) -> 0 : à remettre tout de suite par l'appelant, 1 : retenue
 * ou jetée ; peut libérer d'autres trames par deliver */
int ro_rx(struct ro_buf *r, u32 reorder, int dup, int amsdu, int last_sub, const u8 *eth, u32 len,
	  ro_deliver_fn deliver);
/* libère tout jusqu'à nssn (notification FRAME_RELEASE ou BAR) */
void ro_release(struct ro_buf *r, u16 nssn, ro_deliver_fn deliver);
/* fin de session : tout ce qui est retenu est remis, dans l'ordre */
void ro_stop(struct ro_buf *r, ro_deliver_fn deliver);

#endif
