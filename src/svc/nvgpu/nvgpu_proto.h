/* nvgpu_proto.h : le protocole du service « nvgpu » (la NVIDIA T1200 du ZBook, docs/etude/NVIDIA-T1200.md,
 * étape 4), partagé par le service (src/svc/nvgpu/svc.h), son essai (« nvgpu test », test.h) et son client à venir,
 * le backend nvkmd « korin » de NVK (tools/mesa/nvk/nvkmd_korin, étape 5). Calqué sur nvkmd.h de Mesa : une
 * opération par appel du backend (pdev, dev, mem, va, ctx).
 *
 * Message de 512 o (SYS_SVC_CALL), comme intelgpu (igproto.h) : +0 op, +8 a, +16 b, +24 c, +32 d, +40 longueur
 * des données (u32), +44 pid de l'appelant (posé par le noyau), +48 données (464 o). Le résultat de SVC_CALL et
 * m[0] : 0 ou une erreur E_* (négative) ; les valeurs rendues sont dans a, b, c, d (m[1..4]) et les données.
 *
 * Ce qu'a un client (un process : le pid du message), à lui seul, vérifié à chaque appel :
 *   - des « morceaux » de mémoire du PC : des tampons partagés (BUF_CREATE, contigus, 64 Mo au plus, en écriture
 *     différée : le PCIe du PC est cohérent) qu'il donne au service (BUF_GRANT au pid de NVG_OP_INFO, puis
 *     NVG_OP_CHUNK) ; sa mémoire GART (nvkmd NVKMD_MEM_GART) en est des tranches, qu'il découpe lui-même ;
 *   - des appareils (nvkmd_dev) : chacun son espace d'adressage du GPU (FERMI_VASPACE_A « externe », tables de
 *     pages tenues par le service) ; les adresses [NVG_VA_START, NVG_VA_END) sont au client, celles d'au-dessus au
 *     service (instance, GPFIFO, tampons de contexte : jamais vues du client) ;
 *   - de la VRAM (nvkmd NVKMD_MEM_VRAM) : NVG_OP_VRAM_ALLOC, remise à zéro ; pas de projection pour le processeur
 *     (bar_size 0 dans NVG_OP_INFO) : la VRAM ne se lit et ne s'écrit que par le GPU ;
 *   - des liaisons (nvkmd_va bind/unbind) : NVG_OP_BIND, une page de 4 Ko au moins, par lots ; le TLB du GPU est
 *     vidé à la fin de chaque lot ;
 *   - des contextes (nvkmd_ctx) : un canal du GPU. Moteurs (les bits de nvkmd_engines) : COPY seul -> un canal
 *     sur un moteur de copie sans graphique ; sinon un canal sur le moteur graphique (GR) avec les objets demandés,
 *     dans l'ordre de nouveau_ws_context_create : copie (TURING_DMA_COPY_A, sous-canal 4 pour NVK), 2D
 *     (FERMI_TWOD_A, 3), 3D (TURING_A, 0), M2MF (KEPLER_INLINE_TO_MEMORY_B, 2), calcul (TURING_COMPUTE_A, 1) ; le
 *     client lie lui-même les sous-canaux (SET_OBJECT dans ses commandes, comme NVK). BIND n'est pas un canal :
 *     le client fait ses liaisons par NVG_OP_BIND ;
 *   - la fin : chaque contexte a une « barrière » (struct nvg_fence) dans un de ses morceaux : le GPU y écrit la
 *     valeur de 64 bits de chaque lot fini (sémaphore de l'hôte après le lot, avec attente de l'inactivité du
 *     moteur), le service y écrit la raison d'une perte. Le client y lit sans appel où en est le GPU ;
 *     NVG_OP_WAIT attend sans tourner.
 * Un client qui finit : ses canaux sont libérés chez RM (le GPU n'y touche plus), puis tout ce qu'il a est rendu.
 * Les adresses physiques ne sortent pas du service. */
#ifndef NVGPU_PROTO_H
#define NVGPU_PROTO_H

#include <stdint.h>

#define NVG_SVC_NAME "nvgpu"
#define NVG_VERSION 1

#define NVG_MSG_DATA 48
#define NVG_DATA_MAX 464

/* -> données : struct nvg_info */
#define NVG_OP_INFO 1
/* -> a = VRAM prise (tous les clients), b = taille du tas, c = VRAM prise par l'appelant */
#define NVG_OP_VRAM_USED 2
/* -> a = appareil */
#define NVG_OP_DEV_CREATE 3
/* a = appareil (sans contexte : E_BUSY) ; sa VRAM est rendue */
#define NVG_OP_DEV_DESTROY 4
/* a = numéro du tampon (BUF_GRANT au service fait) -> b = octets */
#define NVG_OP_CHUNK 5
/* a = numéro : délié de tous les appareils du client, rendu ; E_BUSY si un contexte du client tourne encore ou si
 * une barrière y est */
#define NVG_OP_CHUNK_FREE 6
/* a = appareil, b = octets, c = alignement (puissance de 2, 0 : 4 Ko) -> a = mémoire, b = octets (arrondis) */
#define NVG_OP_VRAM_ALLOC 7
/* a = appareil, b = mémoire : déliée tout de suite, rendue au tas quand les lots déjà donnés sont finis */
#define NVG_OP_VRAM_FREE 8
/* a = appareil, b = n (NVG_BIND_MAX au plus) ; données : n x struct nvg_bind ; tout est vérifié avant d'écrire */
#define NVG_OP_BIND 9
/* a = appareil, b = moteurs (NVG_ENGINE_*), c = morceau de la barrière, d = sa position dans le morceau (16 o,
 * alignée sur 16) -> a = contexte, b = moteurs servis, c = numéro du canal (journal) */
#define NVG_OP_CTX_CREATE 10
/* a = contexte : attend la fin de ses lots (5 s au plus), puis tout est libéré */
#define NVG_OP_CTX_DESTROY 11
/* a = contexte, b = n (NVG_EXEC_MAX au plus), c = NVG_EXEC_MORE ou 0 ; données : n x struct nvg_exec -> a = la
 * valeur que la barrière prendra à la fin de ce lot (0 avec NVG_EXEC_MORE : la suite vient dans l'appel suivant,
 * sans barrière entre deux, pour les commandes coupées de nvkmd_ctx_exec.incomplete) ; E_AGAIN : la GPFIFO est
 * pleine (attendre une valeur plus ancienne, puis redonner) ; E_IO : contexte perdu */
#define NVG_OP_EXEC 12
/* a = contexte, b = valeur, c = délai en ms (20000 au plus) -> 0 (atteinte), E_TIMEDOUT, E_IO (contexte perdu :
 * b = raison) */
#define NVG_OP_WAIT 13
/* a = contexte -> a = valeur atteinte, b = valeur donnée, c = raison de la perte (0 : vivant) */
#define NVG_OP_CTX_STATUS 14
/* -> a = l'heure du GPU (PTIMER, ns) */
#define NVG_OP_TIMESTAMP 15
/* -> données : texte (nvgpu status) */
#define NVG_OP_STATUS 16
/* l'arrêt propre (sudo nvgpu stop : droits de /sys ou uid 0) */
#define NVG_OP_STOP 17

/* les moteurs (les bits de enum nvkmd_engines) */
#define NVG_ENGINE_COPY (1u << 0)
#define NVG_ENGINE_2D (1u << 1)
#define NVG_ENGINE_3D (1u << 2)
#define NVG_ENGINE_M2MF (1u << 3)
#define NVG_ENGINE_COMPUTE (1u << 4)
#define NVG_ENGINE_ALL 0x1fu

/* NVG_OP_BIND */
#define NVG_BIND_VRAM 1	  /* [va, va + bytes) -> la mémoire handle, à partir de offset */
#define NVG_BIND_GART 2	  /* -> le morceau handle (numéro du tampon), à partir de offset */
#define NVG_UNBIND 3	  /* [va, va + bytes) n'est plus lié */
#define NVG_BIND_RO 1	  /* (flags) lecture seule pour le GPU */
#define NVG_BIND_MAX 11

struct nvg_bind {
	uint64_t va;
	uint64_t bytes;
	uint32_t op;
	uint32_t handle;
	uint64_t offset;
	uint32_t pte_kind; /* la sorte de la PTE (nvkmd_va.pte_kind ; VRAM seulement, 0 pour la GART) */
	uint32_t flags;
};

/* NVG_OP_EXEC */
#define NVG_EXEC_MORE 1	      /* (c) la suite dans l'appel suivant */
#define NVG_PUSH_NO_PREFETCH 1 /* (flags) nvkmd_ctx_exec.no_prefetch */
#define NVG_EXEC_MAX 29

struct nvg_exec {
	uint64_t va;	/* les commandes, dans l'espace du client (alignées sur 4) */
	uint32_t bytes; /* multiple de 4, 8 Mo au plus */
	uint32_t flags;
};

/* la barrière d'un contexte, dans un morceau du client */
struct nvg_fence {
	uint64_t value; /* écrit par le GPU : le dernier lot fini */
	uint32_t lost;	/* écrit par le service : NVG_LOST_* << 16 | détail (0 : vivant) */
	uint32_t pad;
};

#define NVG_LOST_RC 1	   /* RC_TRIGGERED de GSP-RM (détail : le type, le numéro « Xid ») */
#define NVG_LOST_MMU 2	   /* faute de la MMU */
#define NVG_LOST_TIMEOUT 3 /* un lot sans fin (détail : secondes) */
#define NVG_LOST_STOP 4	   /* le service s'arrête */

/* l'espace d'adressage d'un appareil : ce qui est au client (comme nouveau : NVK a [4 Ko, 2^39), le noyau garde
 * [2^39, 2^40) : NOUVEAU_WS_DEVICE_KERNEL_RESERVATION_START ; au-delà de 2^40, une entrée GPFIFO ou un sémaphore de
 * l'hôte ne peut plus désigner l'adresse : SEM_ADDR_HI et GP_ENTRY1 n'en ont que 8 bits hauts) */
#define NVG_VA_START 0x1000ull
#define NVG_VA_END (1ull << 39)

/* NVG_OP_INFO */
struct nvg_info {
	uint32_t version;
	uint32_t state;		 /* 1 : prêt ; 0 : GPU perdu */
	uint32_t pid;		 /* du service : BUF_GRANT des morceaux */
	uint32_t pci_addr;	 /* bus << 8 | appareil << 3 | fonction */
	uint16_t vendor, device;
	uint8_t revision, pad0[3];
	uint32_t boot0;		 /* PMC_BOOT_0 */
	uint32_t chipset;	 /* 0x167 : TU117 */
	uint32_t sm;		 /* 75 */
	uint32_t gpc_count, tpc_count, mp_per_tpc, max_warps_per_mp;
	uint32_t cls_copy, cls_2d, cls_3d, cls_m2mf, cls_compute, cls_gpfifo;
	uint32_t bind_align;	 /* 4096 */
	uint32_t l2_kb, fb_bus_width;
	uint64_t vram_size;	 /* le tas de VRAM que le service donne */
	uint64_t vram_total;	 /* toute la VRAM (fb_length) */
	uint64_t bar_size;	 /* 0 : pas de projection de la VRAM pour le processeur */
	uint64_t va_start, va_end;
	char name[64];		 /* « NVIDIA T1200 Laptop GPU » */
};

#ifdef __cplusplus
#define _Static_assert static_assert
#endif
_Static_assert(sizeof(struct nvg_bind) == 40, "nvg_bind");
_Static_assert(sizeof(struct nvg_exec) == 16, "nvg_exec");
_Static_assert(sizeof(struct nvg_fence) == 16, "nvg_fence");
_Static_assert(NVG_BIND_MAX * sizeof(struct nvg_bind) <= NVG_DATA_MAX, "NVG_BIND_MAX");
_Static_assert(NVG_EXEC_MAX * sizeof(struct nvg_exec) <= NVG_DATA_MAX, "NVG_EXEC_MAX");
_Static_assert(sizeof(struct nvg_info) <= NVG_DATA_MAX, "nvg_info");

#endif
