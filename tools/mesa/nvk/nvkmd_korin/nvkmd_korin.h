/* nvkmd_korin.h : le backend noyau de NVK pour Korin (remplace nvkmd/nouveau, qui parle au DRM de Linux).
 * docs/etude/NVIDIA-T1200.md, etapes 4 et 5. Copie dans src/nouveau/vulkan/nvkmd/korin par configure-nvk.sh.
 *
 * Deux modes :
 *  - le service nvgpu (src/svc/nvgpu, protocole nvgpu_proto.h) : le vrai GPU. Les appareils, la VRAM, les
 *    liaisons, les contextes et les lots passent par le service ; la memoire GART est faite de « morceaux »
 *    (tampons partages donnes au service) que ce backend decoupe ; chaque contexte a une barriere de 64 bits
 *    (struct nvg_fence) que le GPU ecrit en fin de lot et que l'on lit sans appel ;
 *  - a blanc (NVK_KORIN_DRY=1) : un TU117 decrit (celui du ZBook), la memoire en RAM, les adresses du GPU
 *    tenues ici, et un « GPU » qui finit tout a la soumission sans rien executer. Sert a essayer NVK et NAK
 *    sans la carte (instance, appareil, memoire, compilation des shaders, soumissions, synchros).
 * Sans NVK_KORIN_DRY ni service, pas de GPU : une app ne voit jamais un faux GPU par accident.
 *
 * Les synchros (nvkmd_korin_sync) : une valeur atteinte, plus des « points » en attente : (valeur, contexte,
 * barriere N) — la valeur est atteinte quand la barriere du contexte arrive a N. Voir nvkmd_korin.c. */
#ifndef NVKMD_KORIN_H
#define NVKMD_KORIN_H 1

#include "nvkmd/nvkmd.h"
#include "vk_sync.h"
#include "util/vma.h"
#include "util/list.h"
#include "c11/threads.h"
#include "nvgpu_proto.h"   /* src/svc/nvgpu, copie a cote par configure-nvk.sh */

struct nvkmd_korin_pdev {
   struct nvkmd_pdev base;
   bool dry;
   const struct vk_sync_type *sync_types[2];
};

NVKMD_DECL_SUBCLASS(pdev, korin);

VkResult nvkmd_korin_try_create_pdev(struct vk_object_base *log_obj,
                                     enum nvk_debug debug_flags,
                                     struct nvkmd_pdev **pdev_out);

/* l'espace d'adresses du GPU : comme nouveau (le tas, puis celui du rejeu de captures) ; c'est aussi ce que le
 * service laisse au client : [NVG_VA_START, NVG_VA_END) = [4 Ko, 2^39) */
#define NVKMD_KORIN_HEAP_START ((uint64_t)4096)
#define NVKMD_KORIN_HEAP_END ((uint64_t)(1ull << 38))
#define NVKMD_KORIN_REPLAY_HEAP_START NVKMD_KORIN_HEAP_END
#define NVKMD_KORIN_REPLAY_HEAP_END ((uint64_t)(1ull << 39))

struct nvkmd_korin_mem;

struct nvkmd_korin_dev {
   struct nvkmd_dev base;

   simple_mtx_t heap_mutex;
   struct util_vma_heap heap;
   struct util_vma_heap replay_heap;

   uint64_t serial;              /* un numero propre a cet appareil (les attentes par le GPU) */

   /* le service */
   uint64_t handle;              /* l'appareil du service (NVG_OP_DEV_CREATE) */
   simple_mtx_t fence_mutex;
   struct nvkmd_korin_mem *fences; /* les barrieres des contextes : une page GART liee, 256 places */
   uint32_t fence_next;
};

NVKMD_DECL_SUBCLASS(dev, korin);

enum korin_place {
   KORIN_DRY,    /* a blanc : de la RAM */
   KORIN_GART,   /* une tranche d'un morceau (memoire du PC, vue du processeur) */
   KORIN_VRAM,   /* de la VRAM du service, pas vue du processeur */
};

struct korin_chunk;

struct nvkmd_korin_mem {
   struct nvkmd_mem base;
   enum korin_place place;
   void *cpu;              /* a blanc : la RAM ; GART : la projection du morceau ; VRAM : NULL */
   uint32_t handle;        /* pour NVK_DEBUG_VM */
   struct korin_chunk *chunk;
   uint64_t chunk_off;     /* GART : la tranche dans le morceau */
   uint64_t vram;          /* VRAM : la memoire du service (NVG_OP_VRAM_ALLOC) */
};

NVKMD_DECL_SUBCLASS(mem, korin);

struct nvkmd_korin_va {
   struct nvkmd_va base;
   bool bound;             /* quelque chose y a ete lie (a delier a la fin) */
};

NVKMD_DECL_SUBCLASS(va, korin);

/* la chronologie d'un contexte : sa barriere, vue d'ici (comptee : les points des synchros la citent) */
struct korin_tl {
   uint32_t refs;
   uint64_t handle;                 /* le contexte du service */
   volatile struct nvg_fence *fence; /* NULL : le contexte est fini (done est la valeur finale) */
   uint64_t done, submitted;
   uint32_t lost;                   /* NVG_LOST_* << 16 | detail ; 0 : vivant */
   uint64_t dev_serial;
   uint64_t fence_va;               /* la barriere vue du GPU, dans l'espace de l'appareil */
};

/* une attente a faire par le GPU (semaphore de l'hote ACQ_STRICT_GEQ) avant le prochain lot */
struct korin_acq {
   struct korin_tl *tl;
   uint64_t seq;
};

#define KORIN_RING_SLOTS 60      /* des cases de 256 o pour les commandes du backend (liaisons d'objets, attentes) */

struct nvkmd_korin_ctx {
   struct nvkmd_ctx base;
   enum nvkmd_engines engines;
   uint64_t exec_count, push_B;

   /* le service */
   bool bind_only;               /* NVKMD_ENGINE_BIND : pas de canal, tout se fait tout de suite */
   struct korin_tl *tl;
   struct nvkmd_korin_mem *ring; /* GART : KORIN_RING_SLOTS cases */
   uint32_t ring_next;
   struct {
      uint64_t seq;              /* la barriere du lot qui l'a lue (0 : libre) */
      struct korin_acq acq[10];  /* les chronologies citees (gardees jusqu'a ce lot fini) */
      uint32_t n_acq;
   } slot[KORIN_RING_SLOTS];
   struct korin_acq *acq;        /* les attentes en suspens (avant le prochain lot) */
   uint32_t n_acq, cap_acq;
   uint64_t gpu_waits, cpu_waits;
};

NVKMD_DECL_SUBCLASS(ctx, korin);

/* un point d'une synchro : la valeur est atteinte quand la barriere de tl arrive a seq */
struct korin_point {
   uint64_t value;
   struct korin_tl *tl;
   uint64_t seq;
};

/* la synchro de Korin : binaire ou chronologique ; tout est sous un verrou commun (nvkmd_korin.c) */
struct nvkmd_korin_sync {
   struct vk_sync base;
   uint64_t value;
   struct korin_point *points;
   uint32_t n_points, cap_points;
};

extern const struct vk_sync_type nvkmd_korin_sync_type;

#endif /* NVKMD_KORIN_H */
