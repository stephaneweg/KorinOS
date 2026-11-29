/* nvkmd_korin.c : le backend noyau de NVK pour Korin (voir nvkmd_korin.h). Ici le mode a blanc : un TU117
 * decrit, la memoire en RAM, un GPU qui finit tout a la soumission. Le mode du service nvgpu (etape 4) reprendra
 * ces structures : alloc_mem, bind_mem et exec deviendront des requetes au service. */
#include "nvkmd_korin.h"

#include "nv_push.h"
#include "util/cache_ops.h"
#include "util/log.h"
#include "util/os_misc.h"
#include "util/os_time.h"
#include "util/u_debug.h"
#include "util/u_math.h"
#include "util/u_memory.h"
#include "vk_log.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cl902d.h"
#include "cla140.h"
#include "clc46f.h"
#include "clc597.h"
#include "clc5b5.h"
#include "clc5c0.h"

/* --- la synchro ------------------------------------------------------------------------------------------ */

static struct nvkmd_korin_sync *
korin_sync(struct vk_sync *sync)
{
   assert(sync->type == &nvkmd_korin_sync_type);
   return container_of(sync, struct nvkmd_korin_sync, base);
}

static VkResult
korin_sync_init(struct vk_device *device, struct vk_sync *_sync, uint64_t initial_value)
{
   struct nvkmd_korin_sync *sync = korin_sync(_sync);
   if (mtx_init(&sync->mtx, mtx_plain) != thrd_success)
      return VK_ERROR_OUT_OF_HOST_MEMORY;
   if (u_cnd_monotonic_init(&sync->cnd) != thrd_success) {
      mtx_destroy(&sync->mtx);
      return VK_ERROR_OUT_OF_HOST_MEMORY;
   }
   sync->value = initial_value;
   return VK_SUCCESS;
}

static void
korin_sync_finish(struct vk_device *device, struct vk_sync *_sync)
{
   struct nvkmd_korin_sync *sync = korin_sync(_sync);
   u_cnd_monotonic_destroy(&sync->cnd);
   mtx_destroy(&sync->mtx);
}

static void
korin_sync_set(struct vk_sync *_sync, uint64_t value)
{
   struct nvkmd_korin_sync *sync = korin_sync(_sync);
   mtx_lock(&sync->mtx);
   if (_sync->flags & VK_SYNC_IS_TIMELINE) {
      /* une valeur chronologique ne recule jamais */
      if (value > sync->value)
         sync->value = value;
   } else {
      sync->value = 1;
   }
   u_cnd_monotonic_broadcast(&sync->cnd);
   mtx_unlock(&sync->mtx);
}

static VkResult
korin_sync_signal(struct vk_device *device, struct vk_sync *sync, uint64_t value)
{
   korin_sync_set(sync, value);
   return VK_SUCCESS;
}

static VkResult
korin_sync_get_value(struct vk_device *device, struct vk_sync *_sync, uint64_t *value)
{
   struct nvkmd_korin_sync *sync = korin_sync(_sync);
   mtx_lock(&sync->mtx);
   *value = sync->value;
   mtx_unlock(&sync->mtx);
   return VK_SUCCESS;
}

static VkResult
korin_sync_reset(struct vk_device *device, struct vk_sync *_sync)
{
   struct nvkmd_korin_sync *sync = korin_sync(_sync);
   mtx_lock(&sync->mtx);
   sync->value = 0;
   mtx_unlock(&sync->mtx);
   return VK_SUCCESS;
}

static VkResult
korin_sync_move(struct vk_device *device, struct vk_sync *_dst, struct vk_sync *_src)
{
   struct nvkmd_korin_sync *src = korin_sync(_src);
   uint64_t v;
   mtx_lock(&src->mtx);
   v = src->value;
   src->value = 0;
   mtx_unlock(&src->mtx);
   struct nvkmd_korin_sync *dst = korin_sync(_dst);
   mtx_lock(&dst->mtx);
   dst->value = v;
   u_cnd_monotonic_broadcast(&dst->cnd);
   mtx_unlock(&dst->mtx);
   return VK_SUCCESS;
}

static bool
korin_sync_reached(struct vk_sync *_sync, uint64_t wait_value)
{
   struct nvkmd_korin_sync *sync = korin_sync(_sync);
   if (_sync->flags & VK_SYNC_IS_TIMELINE)
      return sync->value >= wait_value;
   return sync->value != 0;
}

/* Une synchro a la fois sous son verrou ; pour « n'importe laquelle », un tour sur toutes puis une courte
 * attente (pas de condition commune a plusieurs synchros ici ; le mode du service attendra par le service). */
static VkResult
korin_sync_wait_many(struct vk_device *device, uint32_t wait_count, const struct vk_sync_wait *waits,
                     enum vk_sync_wait_flags wait_flags, uint64_t abs_timeout_ns)
{
   const bool any = wait_flags & VK_SYNC_WAIT_ANY;
   if (wait_count == 0)
      return VK_SUCCESS;

   if (!any) {
      for (uint32_t i = 0; i < wait_count; i++) {
         struct nvkmd_korin_sync *sync = korin_sync(waits[i].sync);
         mtx_lock(&sync->mtx);
         while (!korin_sync_reached(waits[i].sync, waits[i].wait_value)) {
            if (abs_timeout_ns == 0 || os_time_get_nano() >= abs_timeout_ns) {
               mtx_unlock(&sync->mtx);
               return VK_TIMEOUT;
            }
            struct timespec ts;
            uint64_t t = abs_timeout_ns == UINT64_MAX ? os_time_get_nano() + 100000000ull : abs_timeout_ns;
            ts.tv_sec = t / 1000000000ull;
            ts.tv_nsec = t % 1000000000ull;
            u_cnd_monotonic_timedwait(&sync->cnd, &sync->mtx, &ts);
         }
         mtx_unlock(&sync->mtx);
      }
      return VK_SUCCESS;
   }

   for (;;) {
      for (uint32_t i = 0; i < wait_count; i++) {
         struct nvkmd_korin_sync *sync = korin_sync(waits[i].sync);
         mtx_lock(&sync->mtx);
         const bool done = korin_sync_reached(waits[i].sync, waits[i].wait_value);
         mtx_unlock(&sync->mtx);
         if (done)
            return VK_SUCCESS;
      }
      if (abs_timeout_ns == 0 || os_time_get_nano() >= abs_timeout_ns)
         return VK_TIMEOUT;
      struct timespec ts = { 0, 1000000 };   /* 1 ms */
      nanosleep(&ts, NULL);
   }
}

const struct vk_sync_type nvkmd_korin_sync_type = {
   .size = sizeof(struct nvkmd_korin_sync),
   /* WAIT_PENDING : a blanc, soumis = fini ; le mode du service tiendra la valeur soumise a part */
   .features = VK_SYNC_FEATURE_BINARY |
               VK_SYNC_FEATURE_TIMELINE |
               VK_SYNC_FEATURE_GPU_WAIT |
               VK_SYNC_FEATURE_GPU_MULTI_WAIT |
               VK_SYNC_FEATURE_CPU_WAIT |
               VK_SYNC_FEATURE_CPU_RESET |
               VK_SYNC_FEATURE_CPU_SIGNAL |
               VK_SYNC_FEATURE_WAIT_ANY |
               VK_SYNC_FEATURE_WAIT_PENDING,
   .init = korin_sync_init,
   .finish = korin_sync_finish,
   .signal = korin_sync_signal,
   .get_value = korin_sync_get_value,
   .reset = korin_sync_reset,
   .move = korin_sync_move,
   .wait_many = korin_sync_wait_many,
};

/* --- l'appareil physique ----------------------------------------------------------------------------------- */

/* Le TU117 du ZBook (sonde du 29/11 : 10de:1fbc rev. a1 a 01:00.0, PMC_BOOT_0 167000a1, 4096 Mo de VRAM).
 * GPC et TPC : ceux d'un TU117 complet (2 GPC, 8 TPC, 16 SM) ; le service les lira de GSP-RM. */
static void
korin_tu117_info(struct nv_device_info *info)
{
   memset(info, 0, sizeof(*info));
   info->type = NV_DEVICE_TYPE_DIS;
   info->device_id = 0x1fbc;
   info->chipset = 0x167;
   snprintf(info->device_name, sizeof(info->device_name), "NVIDIA T1200 Laptop GPU (a blanc)");
   snprintf(info->chipset_name, sizeof(info->chipset_name), "TU117");
   info->pci.domain = 0;
   info->pci.bus = 1;
   info->pci.dev = 0;
   info->pci.func = 0;
   info->pci.revision_id = 0xa1;
   info->sm = 75;
   info->gpc_count = 2;
   info->tpc_count = 8;
   info->mp_per_tpc = 2;          /* Volta et apres */
   info->max_warps_per_mp = 32;   /* Turing (guide de reglage de Turing) */
   info->has_transfer_queue = false;
   info->cls_copy = TURING_DMA_COPY_A;
   info->cls_eng2d = FERMI_TWOD_A;
   info->cls_eng3d = TURING_A;
   info->cls_m2mf = KEPLER_INLINE_TO_MEMORY_B;
   info->cls_compute = TURING_COMPUTE_A;
   info->cls_gpfifo = TURING_CHANNEL_GPFIFO_A;
   info->vram_size_B = 4096ull << 20;
   info->bar_size_B = 256ull << 20;
   /* Turing : 32 ou 64 Ko de memoire partagee par SM, 64 Ko pour un groupe (nouveau_device.c) */
   info->sm_smem_sizes_kB[0] = 32;
   info->sm_smem_sizes_kB[1] = 64;
   info->sm_smem_size_count = 2;
   info->max_smem_per_wg_kB = 64;
   info->has_zcull_info = false;
}

static VkResult nvkmd_korin_create_dev(struct nvkmd_pdev *pdev, struct vk_object_base *log_obj,
                                       struct nvkmd_dev **dev_out);

VkResult
nvkmd_korin_try_create_pdev(struct vk_object_base *log_obj, enum nvk_debug debug_flags,
                            struct nvkmd_pdev **pdev_out)
{
   /* le service nvgpu viendra ici d'abord (etape 4) ; pour l'instant, le mode a blanc sur demande seulement */
   if (!debug_get_bool_option("NVK_KORIN_DRY", false))
      return VK_ERROR_INCOMPATIBLE_DRIVER;

   struct nvkmd_korin_pdev *pdev = CALLOC_STRUCT(nvkmd_korin_pdev);
   if (pdev == NULL)
      return vk_error(log_obj, VK_ERROR_OUT_OF_HOST_MEMORY);

   pdev->dry = true;
   pdev->base.ops = &nvkmd_korin_pdev_ops;
   pdev->base.debug_flags = debug_flags;
   korin_tu117_info(&pdev->base.dev_info);
   pdev->base.dev_info.nc_atom_size_B = util_cache_granularity();
   pdev->base.kmd_info = (struct nvkmd_info) {
      .has_dma_buf = false,
      .has_get_vram_used = true,
      .has_alloc_tiled = false,
      .has_map_fixed = false,
      .has_overmap = false,
      .has_compression = false,
   };
   uint64_t os_page_size;
   os_get_page_size(&os_page_size);
   pdev->base.bind_align_B = os_page_size;
   pdev->sync_types[0] = &nvkmd_korin_sync_type;
   pdev->sync_types[1] = NULL;
   pdev->base.sync_types = pdev->sync_types;

   mesa_logi("nvk : Korin, GPU a blanc (NVK_KORIN_DRY) : %s, rien n'est execute",
             pdev->base.dev_info.device_name);
   *pdev_out = &pdev->base;
   return VK_SUCCESS;
}

static void
nvkmd_korin_pdev_destroy(struct nvkmd_pdev *_pdev)
{
   FREE(nvkmd_korin_pdev(_pdev));
}

/* la VRAM tenue par les appareils : un seul compteur, l'appareil physique n'en a qu'un a blanc */
static uint64_t korin_dry_vram_used;

static uint64_t
nvkmd_korin_pdev_get_vram_used(struct nvkmd_pdev *pdev)
{
   return p_atomic_read(&korin_dry_vram_used);
}

const struct nvkmd_pdev_ops nvkmd_korin_pdev_ops = {
   .destroy = nvkmd_korin_pdev_destroy,
   .get_vram_used = nvkmd_korin_pdev_get_vram_used,
   .create_dev = nvkmd_korin_create_dev,
};

/* --- l'appareil ----------------------------------------------------------------------------------------- */

static VkResult nvkmd_korin_alloc_mem(struct nvkmd_dev *dev, struct vk_object_base *log_obj,
                                      uint64_t size_B, uint64_t align_B, enum nvkmd_mem_flags flags,
                                      struct nvkmd_mem **mem_out);
static VkResult nvkmd_korin_alloc_tiled_mem(struct nvkmd_dev *dev, struct vk_object_base *log_obj,
                                            uint64_t size_B, uint64_t align_B, uint8_t pte_kind,
                                            uint16_t tile_mode, enum nvkmd_mem_flags flags,
                                            struct nvkmd_mem **mem_out);
static VkResult nvkmd_korin_import_dma_buf(struct nvkmd_dev *dev, struct vk_object_base *log_obj,
                                           int fd, struct nvkmd_mem **mem_out);
static VkResult nvkmd_korin_alloc_va(struct nvkmd_dev *dev, struct vk_object_base *log_obj,
                                     enum nvkmd_va_flags flags, uint8_t pte_kind, uint64_t size_B,
                                     uint64_t align_B, uint64_t fixed_addr, struct nvkmd_va **va_out);
static VkResult nvkmd_korin_create_ctx(struct nvkmd_dev *dev, struct vk_object_base *log_obj,
                                       enum nvkmd_engines engines, struct nvkmd_ctx **ctx_out);

static VkResult
nvkmd_korin_create_dev(struct nvkmd_pdev *pdev, struct vk_object_base *log_obj,
                       struct nvkmd_dev **dev_out)
{
   struct nvkmd_korin_dev *dev = CALLOC_STRUCT(nvkmd_korin_dev);
   if (dev == NULL)
      return vk_error(log_obj, VK_ERROR_OUT_OF_HOST_MEMORY);

   dev->base.ops = &nvkmd_korin_dev_ops;
   dev->base.pdev = pdev;
   dev->base.va_start = 0;
   dev->base.va_end = NVKMD_KORIN_REPLAY_HEAP_END;
   list_inithead(&dev->base.mems);
   simple_mtx_init(&dev->base.mems_mutex, mtx_plain);

   simple_mtx_init(&dev->heap_mutex, mtx_plain);
   util_vma_heap_init(&dev->heap, NVKMD_KORIN_HEAP_START,
                      NVKMD_KORIN_HEAP_END - NVKMD_KORIN_HEAP_START);
   util_vma_heap_init(&dev->replay_heap, NVKMD_KORIN_REPLAY_HEAP_START,
                      NVKMD_KORIN_REPLAY_HEAP_END - NVKMD_KORIN_REPLAY_HEAP_START);

   *dev_out = &dev->base;
   return VK_SUCCESS;
}

static void
nvkmd_korin_dev_destroy(struct nvkmd_dev *_dev)
{
   struct nvkmd_korin_dev *dev = nvkmd_korin_dev(_dev);
   util_vma_heap_finish(&dev->replay_heap);
   util_vma_heap_finish(&dev->heap);
   simple_mtx_destroy(&dev->heap_mutex);
   simple_mtx_destroy(&dev->base.mems_mutex);
   FREE(dev);
}

static uint64_t
nvkmd_korin_dev_get_gpu_timestamp(struct nvkmd_dev *dev)
{
   /* a blanc : l'horloge du CPU, en ns comme PTIMER */
   return os_time_get_nano();
}

const struct nvkmd_dev_ops nvkmd_korin_dev_ops = {
   .destroy = nvkmd_korin_dev_destroy,
   .get_gpu_timestamp = nvkmd_korin_dev_get_gpu_timestamp,
   .alloc_mem = nvkmd_korin_alloc_mem,
   .alloc_tiled_mem = nvkmd_korin_alloc_tiled_mem,
   .import_dma_buf = nvkmd_korin_import_dma_buf,
   .alloc_va = nvkmd_korin_alloc_va,
   .create_ctx = nvkmd_korin_create_ctx,
};

/* --- les adresses du GPU ----------------------------------------------------------------------------------- */

static VkResult
alloc_heap_addr(struct nvkmd_korin_dev *dev, struct vk_object_base *log_obj, enum nvkmd_va_flags flags,
                uint64_t size_B, uint64_t align_B, uint64_t fixed_addr, uint64_t *addr_out)
{
   VkResult result = VK_SUCCESS;
   simple_mtx_lock(&dev->heap_mutex);
   if (flags & NVKMD_VA_ALLOC_FIXED) {
      assert(flags & NVKMD_VA_REPLAY);
      if (fixed_addr < NVKMD_KORIN_REPLAY_HEAP_START || fixed_addr >= NVKMD_KORIN_REPLAY_HEAP_END ||
          size_B > NVKMD_KORIN_REPLAY_HEAP_END - fixed_addr)
         result = vk_errorf(log_obj, VK_ERROR_INVALID_OPAQUE_CAPTURE_ADDRESS,
                            "adresse de capture 0x%" PRIx64 " hors du tas de rejeu", fixed_addr);
      else if (fixed_addr & (align_B - 1))
         result = vk_errorf(log_obj, VK_ERROR_INVALID_OPAQUE_CAPTURE_ADDRESS,
                            "adresse de capture non alignee : 0x%" PRIx64, fixed_addr);
      else if (!util_vma_heap_alloc_addr(&dev->replay_heap, fixed_addr, size_B))
         result = vk_errorf(log_obj, VK_ERROR_INVALID_OPAQUE_CAPTURE_ADDRESS,
                            "adresse de capture deja prise : 0x%" PRIx64, fixed_addr);
      else
         *addr_out = fixed_addr;
   } else {
      struct util_vma_heap *heap = (flags & NVKMD_VA_REPLAY) ? &dev->replay_heap : &dev->heap;
      *addr_out = util_vma_heap_alloc(heap, size_B, align_B);
      if (*addr_out == 0)
         result = vk_errorf(log_obj, VK_ERROR_OUT_OF_DEVICE_MEMORY,
                            "plus d'adresses du GPU (%" PRIu64 " octets)", size_B);
   }
   simple_mtx_unlock(&dev->heap_mutex);
   return result;
}

static VkResult
nvkmd_korin_alloc_va(struct nvkmd_dev *_dev, struct vk_object_base *log_obj, enum nvkmd_va_flags flags,
                     uint8_t pte_kind, uint64_t size_B, uint64_t align_B, uint64_t fixed_addr,
                     struct nvkmd_va **va_out)
{
   struct nvkmd_korin_dev *dev = nvkmd_korin_dev(_dev);
   struct nvkmd_korin_va *va = CALLOC_STRUCT(nvkmd_korin_va);
   if (va == NULL)
      return vk_error(log_obj, VK_ERROR_OUT_OF_HOST_MEMORY);

   /* comme nouveau : au moins l'alignement des liaisons, la taille arrondie */
   assert(util_is_power_of_two_or_zero64(align_B));
   align_B = MAX2(align_B, _dev->pdev->bind_align_B);
   size_B = align64(size_B, align_B);
   assert((fixed_addr == 0) == !(flags & NVKMD_VA_ALLOC_FIXED));

   VkResult result = alloc_heap_addr(dev, log_obj, flags, size_B, align_B, fixed_addr, &va->base.addr);
   if (result != VK_SUCCESS) {
      FREE(va);
      return result;
   }
   va->base.ops = &nvkmd_korin_va_ops;
   va->base.dev = _dev;
   va->base.flags = flags;
   va->base.pte_kind = pte_kind;
   va->base.size_B = size_B;
   *va_out = &va->base;
   return VK_SUCCESS;
}

static void
nvkmd_korin_va_free(struct nvkmd_va *_va)
{
   struct nvkmd_korin_dev *dev = nvkmd_korin_dev(_va->dev);
   simple_mtx_lock(&dev->heap_mutex);
   if (_va->flags & NVKMD_VA_REPLAY)
      util_vma_heap_free(&dev->replay_heap, _va->addr, _va->size_B);
   else
      util_vma_heap_free(&dev->heap, _va->addr, _va->size_B);
   simple_mtx_unlock(&dev->heap_mutex);
   FREE(nvkmd_korin_va(_va));
}

static VkResult
nvkmd_korin_va_bind_mem(struct nvkmd_va *va, struct vk_object_base *log_obj, uint64_t va_offset_B,
                        struct nvkmd_mem *mem, uint64_t mem_offset_B, uint64_t range_B)
{
   /* a blanc : pas de tables de pages ; les bornes, elles, sont celles du vrai */
   if (va_offset_B > va->size_B || range_B > va->size_B - va_offset_B ||
       mem_offset_B > mem->size_B || range_B > mem->size_B - mem_offset_B)
      return vk_errorf(log_obj, VK_ERROR_UNKNOWN, "liaison hors des bornes");
   return VK_SUCCESS;
}

static VkResult
nvkmd_korin_va_unbind(struct nvkmd_va *va, struct vk_object_base *log_obj, uint64_t va_offset_B,
                      uint64_t range_B)
{
   if (va_offset_B > va->size_B || range_B > va->size_B - va_offset_B)
      return vk_errorf(log_obj, VK_ERROR_UNKNOWN, "deliaison hors des bornes");
   return VK_SUCCESS;
}

const struct nvkmd_va_ops nvkmd_korin_va_ops = {
   .free = nvkmd_korin_va_free,
   .bind_mem = nvkmd_korin_va_bind_mem,
   .unbind = nvkmd_korin_va_unbind,
};

/* --- la memoire ------------------------------------------------------------------------------------------ */

static uint32_t korin_next_handle = 1;

static VkResult
nvkmd_korin_alloc_tiled_mem(struct nvkmd_dev *_dev, struct vk_object_base *log_obj, uint64_t size_B,
                            uint64_t align_B, uint8_t pte_kind, uint16_t tile_mode,
                            enum nvkmd_mem_flags flags, struct nvkmd_mem **mem_out)
{
   const uint64_t page = _dev->pdev->bind_align_B;
   align_B = MAX2(align_B, page);
   size_B = align64(size_B, page);

   /* a blanc, la VRAM du TU117 est une limite comme une autre */
   const bool vram = !(flags & NVKMD_MEM_GART);
   if (vram && p_atomic_read(&korin_dry_vram_used) + size_B > _dev->pdev->dev_info.vram_size_B)
      return vk_errorf(log_obj, VK_ERROR_OUT_OF_DEVICE_MEMORY, "VRAM a blanc pleine");

   struct nvkmd_korin_mem *mem = CALLOC_STRUCT(nvkmd_korin_mem);
   if (mem == NULL)
      return vk_error(log_obj, VK_ERROR_OUT_OF_HOST_MEMORY);
   void *cpu = NULL;
   if (posix_memalign(&cpu, MIN2(align_B, (uint64_t)1 << 21), size_B) != 0) {
      FREE(mem);
      return vk_errorf(log_obj, VK_ERROR_OUT_OF_DEVICE_MEMORY,
                       "pas de RAM pour %" PRIu64 " octets a blanc", size_B);
   }
   memset(cpu, 0, size_B);   /* le noyau rend une memoire du GPU remise a zero */
   mem->cpu = cpu;
   mem->handle = p_atomic_inc_return(&korin_next_handle);

   nvkmd_mem_init(_dev, &mem->base, &nvkmd_korin_mem_ops, flags | NVKMD_MEM_COHERENT, size_B, align_B);

   enum nvkmd_va_flags va_flags = (flags & NVKMD_MEM_GART) ? NVKMD_VA_GART : 0;
   VkResult result = nvkmd_dev_alloc_va(_dev, log_obj, va_flags, pte_kind, size_B, align_B, 0,
                                        &mem->base.va);
   if (result == VK_SUCCESS) {
      result = nvkmd_va_bind_mem(mem->base.va, log_obj, 0, &mem->base, 0, size_B);
      if (result != VK_SUCCESS)
         nvkmd_va_free(mem->base.va);
   }
   if (result != VK_SUCCESS) {
      free(cpu);
      FREE(mem);
      return result;
   }
   if (vram)
      p_atomic_add(&korin_dry_vram_used, size_B);
   *mem_out = &mem->base;
   return VK_SUCCESS;
}

static VkResult
nvkmd_korin_alloc_mem(struct nvkmd_dev *dev, struct vk_object_base *log_obj, uint64_t size_B,
                      uint64_t align_B, enum nvkmd_mem_flags flags, struct nvkmd_mem **mem_out)
{
   return nvkmd_korin_alloc_tiled_mem(dev, log_obj, size_B, align_B, 0, 0, flags, mem_out);
}

static VkResult
nvkmd_korin_import_dma_buf(struct nvkmd_dev *dev, struct vk_object_base *log_obj, int fd,
                           struct nvkmd_mem **mem_out)
{
   return vk_errorf(log_obj, VK_ERROR_INVALID_EXTERNAL_HANDLE, "Korin : pas de dma-buf");
}

static void
nvkmd_korin_mem_free(struct nvkmd_mem *_mem)
{
   struct nvkmd_korin_mem *mem = nvkmd_korin_mem(_mem);
   if (!(_mem->flags & NVKMD_MEM_GART))
      p_atomic_add(&korin_dry_vram_used, -(int64_t)_mem->size_B);
   nvkmd_va_free(_mem->va);
   free(mem->cpu);
   FREE(mem);
}

static VkResult
nvkmd_korin_mem_map(struct nvkmd_mem *_mem, struct vk_object_base *log_obj,
                    enum nvkmd_mem_map_flags flags, void *fixed_addr, void **map_out)
{
   if (flags & NVKMD_MEM_MAP_FIXED)
      return vk_errorf(log_obj, VK_ERROR_MEMORY_MAP_FAILED, "Korin : pas de projection a adresse fixe");
   *map_out = nvkmd_korin_mem(_mem)->cpu;
   return VK_SUCCESS;
}

static void
nvkmd_korin_mem_unmap(struct nvkmd_mem *mem, enum nvkmd_mem_map_flags flags, void *map)
{
   /* a blanc, la projection est la memoire elle-meme */
}

static VkResult
nvkmd_korin_mem_overmap(struct nvkmd_mem *mem, struct vk_object_base *log_obj,
                        enum nvkmd_mem_map_flags flags, void *map)
{
   return vk_errorf(log_obj, VK_ERROR_MEMORY_MAP_FAILED, "Korin : pas de reprojection");
}

static VkResult
nvkmd_korin_mem_export_dma_buf(struct nvkmd_mem *mem, struct vk_object_base *log_obj, int *fd_out)
{
   return vk_errorf(log_obj, VK_ERROR_TOO_MANY_OBJECTS, "Korin : pas de dma-buf");
}

static uint32_t
nvkmd_korin_mem_log_handle(struct nvkmd_mem *mem)
{
   return nvkmd_korin_mem(mem)->handle;
}

const struct nvkmd_mem_ops nvkmd_korin_mem_ops = {
   .free = nvkmd_korin_mem_free,
   .map = nvkmd_korin_mem_map,
   .unmap = nvkmd_korin_mem_unmap,
   .overmap = nvkmd_korin_mem_overmap,
   .export_dma_buf = nvkmd_korin_mem_export_dma_buf,
   .log_handle = nvkmd_korin_mem_log_handle,
};

/* --- les contextes (canaux) -------------------------------------------------------------------------------- */

static VkResult
nvkmd_korin_create_ctx(struct nvkmd_dev *dev, struct vk_object_base *log_obj, enum nvkmd_engines engines,
                       struct nvkmd_ctx **ctx_out)
{
   struct nvkmd_korin_ctx *ctx = CALLOC_STRUCT(nvkmd_korin_ctx);
   if (ctx == NULL)
      return vk_error(log_obj, VK_ERROR_OUT_OF_HOST_MEMORY);
   ctx->base.ops = &nvkmd_korin_ctx_ops;
   ctx->base.dev = dev;
   ctx->engines = engines;
   *ctx_out = &ctx->base;
   return VK_SUCCESS;
}

static void
nvkmd_korin_ctx_destroy(struct nvkmd_ctx *_ctx)
{
   struct nvkmd_korin_ctx *ctx = nvkmd_korin_ctx(_ctx);
   if (debug_get_bool_option("NVK_KORIN_TRACE", false))
      mesa_logi("nvk : Korin a blanc, contexte %#x : %" PRIu64 " lots, %" PRIu64 " octets de commandes",
                ctx->engines, ctx->exec_count, ctx->push_B);
   FREE(ctx);
}

static VkResult
nvkmd_korin_ctx_wait(struct nvkmd_ctx *ctx, struct vk_object_base *log_obj, uint32_t wait_count,
                     const struct vk_sync_wait *waits)
{
   /* a blanc, tout ce qui a ete soumis est fini : une attente sur une synchro deja soumise est vide (le
    * runtime de Vulkan attend lui-meme une synchro pas encore soumise, WAIT_PENDING) */
   return VK_SUCCESS;
}

static VkResult
nvkmd_korin_ctx_exec(struct nvkmd_ctx *_ctx, struct vk_object_base *log_obj, uint32_t exec_count,
                     const struct nvkmd_ctx_exec *execs)
{
   struct nvkmd_korin_ctx *ctx = nvkmd_korin_ctx(_ctx);
   for (uint32_t i = 0; i < exec_count; i++) {
      ctx->exec_count++;
      ctx->push_B += execs[i].size_B;
   }
   return VK_SUCCESS;
}

static VkResult
nvkmd_korin_ctx_bind(struct nvkmd_ctx *ctx, struct vk_object_base *log_obj, uint32_t bind_count,
                     const struct nvkmd_ctx_bind *binds)
{
   for (uint32_t i = 0; i < bind_count; i++) {
      VkResult result;
      if (binds[i].op == NVKMD_BIND_OP_BIND)
         result = nvkmd_va_bind_mem(binds[i].va, log_obj, binds[i].va_offset_B, binds[i].mem,
                                    binds[i].mem_offset_B, binds[i].range_B);
      else
         result = nvkmd_va_unbind(binds[i].va, log_obj, binds[i].va_offset_B, binds[i].range_B);
      if (result != VK_SUCCESS)
         return result;
   }
   return VK_SUCCESS;
}

static VkResult
nvkmd_korin_ctx_signal(struct nvkmd_ctx *ctx, struct vk_object_base *log_obj, uint32_t signal_count,
                       const struct vk_sync_signal *signals)
{
   for (uint32_t i = 0; i < signal_count; i++)
      korin_sync_set(signals[i].sync, signals[i].signal_value);
   return VK_SUCCESS;
}

static VkResult
nvkmd_korin_ctx_flush(struct nvkmd_ctx *ctx, struct vk_object_base *log_obj)
{
   return VK_SUCCESS;
}

static VkResult
nvkmd_korin_ctx_sync(struct nvkmd_ctx *ctx, struct vk_object_base *log_obj)
{
   return VK_SUCCESS;
}

const struct nvkmd_ctx_ops nvkmd_korin_ctx_ops = {
   .destroy = nvkmd_korin_ctx_destroy,
   .wait = nvkmd_korin_ctx_wait,
   .exec = nvkmd_korin_ctx_exec,
   .bind = nvkmd_korin_ctx_bind,
   .signal = nvkmd_korin_ctx_signal,
   .flush = nvkmd_korin_ctx_flush,
   .sync = nvkmd_korin_ctx_sync,
};
