/* nvkmd_korin.h : le backend noyau de NVK pour Korin (remplace nvkmd/nouveau, qui parle au DRM de Linux).
 * docs/etude/NVIDIA-T1200.md, etapes 4 et 5. Copie dans src/nouveau/vulkan/nvkmd/korin par configure-nvk.sh.
 *
 * Deux modes, un seul pour l'instant :
 *  - a blanc (NVK_KORIN_DRY=1) : un TU117 decrit (celui du ZBook), la memoire en RAM, les adresses du GPU
 *    tenues ici, et un « GPU » qui finit tout a la soumission sans rien executer. Sert a essayer NVK et NAK
 *    sans la carte (instance, appareil, memoire, compilation des shaders, soumissions, synchros) ;
 *  - le service nvgpu (etape 4) : memes structures, la memoire, les liaisons et les soumissions par le service.
 * Sans NVK_KORIN_DRY ni service, pas de GPU : une app ne voit jamais un faux GPU par accident. */
#ifndef NVKMD_KORIN_H
#define NVKMD_KORIN_H 1

#include "nvkmd/nvkmd.h"
#include "vk_sync.h"
#include "util/vma.h"
#include "util/cnd_monotonic.h"
#include "c11/threads.h"

struct nvkmd_korin_pdev {
   struct nvkmd_pdev base;
   bool dry;
   const struct vk_sync_type *sync_types[2];
};

NVKMD_DECL_SUBCLASS(pdev, korin);

VkResult nvkmd_korin_try_create_pdev(struct vk_object_base *log_obj,
                                     enum nvk_debug debug_flags,
                                     struct nvkmd_pdev **pdev_out);

/* l'espace d'adresses du GPU : comme nouveau (le tas, puis celui du rejeu de captures) */
#define NVKMD_KORIN_HEAP_START ((uint64_t)4096)
#define NVKMD_KORIN_HEAP_END ((uint64_t)(1ull << 38))
#define NVKMD_KORIN_REPLAY_HEAP_START NVKMD_KORIN_HEAP_END
#define NVKMD_KORIN_REPLAY_HEAP_END ((uint64_t)(1ull << 39))

struct nvkmd_korin_dev {
   struct nvkmd_dev base;

   simple_mtx_t heap_mutex;
   struct util_vma_heap heap;
   struct util_vma_heap replay_heap;

   /* a blanc : la memoire tenue (pour get_vram_used) */
   uint64_t mem_used_B;
};

NVKMD_DECL_SUBCLASS(dev, korin);

struct nvkmd_korin_mem {
   struct nvkmd_mem base;
   void *cpu;              /* a blanc : la RAM qui tient lieu de memoire du GPU */
   uint32_t handle;
};

NVKMD_DECL_SUBCLASS(mem, korin);

struct nvkmd_korin_va {
   struct nvkmd_va base;
};

NVKMD_DECL_SUBCLASS(va, korin);

struct nvkmd_korin_ctx {
   struct nvkmd_ctx base;
   enum nvkmd_engines engines;
   uint64_t exec_count, push_B;
};

NVKMD_DECL_SUBCLASS(ctx, korin);

/* la synchro de Korin : une valeur de 64 bits sous verrou, binaire ou chronologique. A blanc, la soumission la
 * fait avancer aussitot ; avec le service, ce sera la valeur du semaphore que le GPU ecrit en fin de lot. */
struct nvkmd_korin_sync {
   struct vk_sync base;
   mtx_t mtx;
   struct u_cnd_monotonic cnd;
   uint64_t value;
};

extern const struct vk_sync_type nvkmd_korin_sync_type;

#endif /* NVKMD_KORIN_H */
