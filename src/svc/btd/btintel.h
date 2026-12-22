/* btintel.h - mise en route d'un contrôleur Bluetooth Intel à chargeur (« bootloader ») : AX201 (HrP,
 * variante 0x13), AX200/AX210 de la même famille ancienne (lecture de version au format « legacy »).
 *
 * Écrit d'après le comportement documenté du protocole (étude docs/etude/MUSE-GADGET.md §4.3) ; le pilote
 * btintel de Linux a servi de référence pour l'ordre des commandes, sans en reprendre le code.
 *
 *  1. 0xFC05 (lire la version) ; fw_variant 0x23 : micrologiciel déjà en marche (redémarrage à chaud de
 *     Windows) -> rien à charger ; 0x06 : chargeur -> suite ;
 *  2. 0xFC0D (paramètres de démarrage) ;
 *  3. fichier intel/ibt-<variante>-<révision matérielle>-<révision fw>.sfi, envoyé par « Secure Send »
 *     0xFC09 (en-tête CSS, clé publique, signature, puis les commandes du micrologiciel par paquets
 *     alignés sur 4 octets) ; on attend l'événement fournisseur 0xFF/0x06 ;
 *  4. Intel Reset 0xFC01 avec l'adresse de démarrage trouvée dans le fichier (commande 0xFC0E) ; on
 *     attend l'événement 0xFF/0x02 ;
 *  5. fichier .ddc (réglages), commande 0xFC8B par enregistrement (un échec n'arrête rien).
 *
 * C portable, sans Korin ni libc : les entrées-sorties passent par struct btintel_io (btd : USB ; banc
 * d'essai : un chargeur simulé, tools/bt/test_btintel.c). */
#ifndef BTINTEL_H
#define BTINTEL_H

#include <stdint.h>

#define BTI_OK 0
#define BTI_EIO -5        /* l'envoi a échoué */
#define BTI_ETIMEDOUT -110 /* pas de réponse */
#define BTI_ENOFW -2      /* chargeur en attente, fichier absent : le nom est dans info.fw_name */
#define BTI_EUNSUPP -95   /* contrôleur ou réponse inconnus (format TLV, variante non prise en charge) */
#define BTI_EREFUSED -13  /* une commande refusée (statut non nul) */
#define BTI_EBADFW -74    /* fichier trop court ou mal formé */

struct btintel_io {
	void *ctx;
	/* une commande HCI (opcode, longueur, paramètres), par le point de contrôle ou, bulk = 1, par le
	 * point bulk OUT (Secure Send en mode chargeur) -> 0 ou < 0 */
	int (*cmd)(void *ctx, const uint8_t *pkt, int n, int bulk);
	/* le prochain événement HCI (code, longueur, paramètres), d'où qu'il vienne (interruption ou bulk
	 * IN) -> sa longueur, 0 : rien dans le délai, < 0 : erreur */
	int (*event)(void *ctx, uint8_t *buf, int cap, int timeout_ms);
	/* un fichier entier ; name sans dossier (« ibt-19-0-4.sfi ») -> 0, < 0 : absent */
	int (*load)(void *ctx, const char *name, const uint8_t **data, long *len);
	void (*unload)(void *ctx, const uint8_t *data, long len);
	void (*log)(void *ctx, const char *msg);
};

struct btintel_version { /* réponse de 0xFC05, format « legacy » */
	uint8_t status, hw_platform, hw_variant, hw_revision, fw_variant, fw_revision;
	uint8_t fw_build_num, fw_build_ww, fw_build_yy, fw_patch_num;
};

struct btintel_info {
	struct btintel_version before, after;
	int loaded; /* 1 : micrologiciel envoyé par nous ; 0 : déjà en marche */
	int ddc_records, ddc_failed;
	uint32_t boot_addr;
	uint8_t fw_build_num, fw_build_ww, fw_build_yy; /* version lue dans le fichier (0xFC0E) */
	uint8_t otp_bdaddr[6];
	char fw_name[40]; /* « ibt-19-0-4.sfi » */
};

int btintel_setup(const struct btintel_io *io, struct btintel_info *info);
/* 1 si VID:PID est un contrôleur Intel à chargeur que btintel_setup connaît */
int btintel_known(uint16_t vid, uint16_t pid);

#endif
