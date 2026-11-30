/* nvkmd_korin.c : le backend noyau de NVK pour Korin (voir nvkmd_korin.h). Deux modes : le service nvgpu (le
 * vrai GPU, protocole src/svc/nvgpu/nvgpu_proto.h) et le mode a blanc (NVK_KORIN_DRY : un TU117 decrit, la
 * memoire en RAM, un GPU qui finit tout a la soumission).
 *
 * Avec le service, ce que fait le DRM de nouveau pour NVK est fait ici, en client du service :
 *   pdev      NVG_OP_INFO (le GPU, ses classes, sa VRAM ; pas de BAR : la VRAM n'est pas vue du processeur)
 *   dev       NVG_OP_DEV_CREATE : un espace d'adressage du GPU ; les adresses [4 Ko, 2^39) sont tenues ici
 *             (deux tas, comme nouveau)
 *   mem       VRAM (NVG_OP_VRAM_ALLOC) ou GART : une tranche d'un « morceau », tampon partage (BUF_CREATE)
 *             donne au service (BUF_GRANT, NVG_OP_CHUNK). Tout ce qui doit etre vu du processeur (CAN_MAP)
 *             va en GART ; le reste en VRAM ;
 *   va        bind/unbind : NVG_OP_BIND, par lots de NVG_BIND_MAX ; pte_kind pour la VRAM (le service refuse
 *             une sorte pour la GART : la GART est liee en sorte 0, voir korin_bind_mem)
 *   ctx       NVG_OP_CTX_CREATE (COPY seul : un canal de copie ; sinon un canal GR) ; le backend lie lui-meme
 *             les sous-canaux de copie, 2D et M2MF (NVK ne fait SET_OBJECT que pour la 3D et le calcul : sous
 *             Linux, c'est le noyau) ; exec : NVG_OP_EXEC (NVG_EXEC_MORE entre deux appels d'une meme
 *             soumission), chaque fin de lot fait avancer la barriere du contexte
 *   synchros  une valeur, et des points (valeur, contexte, barriere N) : atteint quand la barriere lue dans le
 *             morceau arrive a N. ctx_signal ajoute un point pour la derniere barriere donnee ; les attentes du
 *             processeur relisent les barrieres et dorment par NVG_OP_WAIT. ctx_wait (l'attente d'un lot sur une
 *             synchro) : une attente par le GPU, un semaphore de l'hote (ACQ_STRICT_GEQ, 64 bits) sur la
 *             barriere de l'autre contexte, mis devant le prochain lot ; pour un autre appareil, le contexte
 *             BIND, ou NVK_KORIN_CPU_WAIT=1 : une attente du processeur avant de soumettre. Le runtime de
 *             Vulkan ne donne a driver_submit que des attentes deja soumises (WAIT_PENDING, fil de soumission
 *             a la demande) : chaque attente a deja son point. */
#include "nvkmd_korin.h"

#include "nv_push.h"
#include "util/cache_ops.h"
#include "util/log.h"
#include "util/os_misc.h"
#include "util/os_time.h"
#include "util/u_debug.h"
#include "util/u_math.h"
#include "util/u_memory.h"
#include "util/cnd_monotonic.h"
#include "vk_device.h"
#include "vk_log.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <armpi/syscall.h>

#include "cl902d.h"
#include "cla140.h"
#include "clc46f.h"
#include "clc597.h"
#include "clc5b5.h"
#include "clc5c0.h"

/* les appels de Korin (src/inc/syscalls.inc) */
#define KSYS_BUF_CREATE 0x01
#define KSYS_BUF_GRANT 0x02
#define KSYS_BUF_MAP 0x03
#define KSYS_BUF_FREE 0x04
#define KSYS_SVC_OPEN 0x31
#define KSYS_SVC_CALL 0x32
#define KBUF_VA_BASE 0x6800000000ull  /* le tampon n est projete a KBUF_VA_BASE + n x KBUF_SLOT */
#define KBUF_SLOT (64ull << 20)        /* le plus grand tampon */
#define KE_AGAIN (-11)
#define KE_IO (-5)
#define KE_NOMEM (-12)
#define KE_INVAL (-22)
#define KE_BUSY (-16)
#define KE_TIMEDOUT (-110)

#define KORIN_PAGE 4096ull

static bool korin_trace;

/* --- le service ---------------------------------------------------------------------------------------- */

static struct {
   long chan;                    /* SVC_OPEN */
   struct nvg_info info;
   bool gpu_wait;                /* attentes entre contextes par le GPU (sinon par le processeur) */
} svc = { .chan = -1 };

/* un appel au service -> 0, E_* (< 0 : aussi un service parti) ; out : a b c d ; dout : les donnees */
static long
korin_call(uint64_t op, uint64_t a, uint64_t b, uint64_t c, uint64_t d, const void *data, uint32_t len,
           uint64_t out[4], void *dout, uint32_t dmax)
{
   uint64_t m[64];
   memset(m, 0, NVG_MSG_DATA);
   m[0] = op;
   m[1] = a;
   m[2] = b;
   m[3] = c;
   m[4] = d;
   if (len > NVG_DATA_MAX)
      len = NVG_DATA_MAX;
   *(uint32_t *)((uint8_t *)m + 40) = len;
   if (len)
      memcpy((uint8_t *)m + NVG_MSG_DATA, data, len);
   long r = armpi_syscall(KSYS_SVC_CALL, svc.chan, (long)m, 0, 0, 0, 0);
   if (r >= 0)
      r = (long)m[0];
   if (out)
      memcpy(out, m + 1, 32);
   if (dout)
      memcpy(dout, (uint8_t *)m + NVG_MSG_DATA, MIN2(dmax, NVG_DATA_MAX));
   return r;
}

static VkResult
korin_vk_error(struct vk_object_base *log_obj, long r, const char *what)
{
   /* E_NOMEM : la memoire du GPU ; E_INVAL : une demande fausse (un defaut d'ici) ; le reste : le contexte
    * perdu, le GPU perdu, ou le service parti (SVC_CALL refuse) */
   VkResult res = r == KE_NOMEM ? VK_ERROR_OUT_OF_DEVICE_MEMORY :
                  r == KE_INVAL ? VK_ERROR_UNKNOWN : VK_ERROR_DEVICE_LOST;
   return vk_errorf(log_obj, res, "nvgpu : %s refuse (%ld)", what, r);
}

/* --- le verrou des synchros et des chronologies --------------------------------------------------------- */

static once_flag korin_once = ONCE_FLAG_INIT;
static mtx_t korin_mtx;
static struct u_cnd_monotonic korin_cnd;

static void
korin_init_once(void)
{
   mtx_init(&korin_mtx, mtx_plain);
   u_cnd_monotonic_init(&korin_cnd);
   korin_trace = debug_get_bool_option("NVK_KORIN_TRACE", false);
}

static struct korin_tl *
tl_ref(struct korin_tl *tl)
{
   p_atomic_inc(&tl->refs);
   return tl;
}

static void
tl_unref(struct korin_tl *tl)
{
   if (tl && p_atomic_dec_zero(&tl->refs))
      FREE(tl);
}

/* la barriere relue (verrou pris) */
static void
tl_refresh(struct korin_tl *tl)
{
   if (tl->fence == NULL)
      return;
   const uint64_t v = tl->fence->value;
   if (v > tl->done && v <= tl->submitted)
      tl->done = v;
   if (tl->fence->lost && !tl->lost)
      tl->lost = tl->fence->lost;
}

static bool
tl_reached(struct korin_tl *tl, uint64_t seq)
{
   tl_refresh(tl);
   return tl->done >= seq;
}

/* attend (verrou NON pris, tl tenu) que tl arrive a seq, au plus ms -> 0 atteint, 1 pas encore, -1 perdu */
static int
tl_block(struct korin_tl *tl, uint64_t seq, uint32_t ms)
{
   /* d'abord quelques tours sur la barriere (un lot court finit souvent avant qu'un appel n'aboutisse) */
   for (int i = 0; i < 64; i++) {
      mtx_lock(&korin_mtx);
      const bool done = tl_reached(tl, seq), lost = tl->lost != 0;
      mtx_unlock(&korin_mtx);
      if (done)
         return 0;
      if (lost)
         return -1;
      thrd_yield();
   }
   uint64_t out[4] = { 0 };
   long r = korin_call(NVG_OP_WAIT, tl->handle, seq, ms ? ms : 1, 0, NULL, 0, out, NULL, 0);
   mtx_lock(&korin_mtx);
   if (r == KE_IO && !tl->lost)
      tl->lost = out[1] ? (uint32_t)out[1] : (NVG_LOST_STOP << 16);
   const bool done = tl_reached(tl, seq), lost = tl->lost != 0;
   mtx_unlock(&korin_mtx);
   if (done)
      return 0;
   if (lost || (r < 0 && r != KE_TIMEDOUT && r != KE_INVAL))
      return -1;
   if (r == KE_INVAL) {
      /* (le contexte n'est plus au service : fini entre-temps, voir nvkmd_korin_ctx_destroy) */
      struct timespec ts = { 0, 1000000 };
      nanosleep(&ts, NULL);
   }
   return 1;
}

/* attend sans fin (verrou NON pris) -> VK_SUCCESS, VK_ERROR_DEVICE_LOST */
static VkResult
tl_wait(struct korin_tl *tl, uint64_t seq)
{
   for (;;) {
      int r = tl_block(tl, seq, 1000);
      if (r == 0)
         return VK_SUCCESS;
      if (r < 0)
         return VK_ERROR_DEVICE_LOST;
   }
}

/* --- la synchro ------------------------------------------------------------------------------------------ */

static struct nvkmd_korin_sync *
korin_sync(struct vk_sync *sync)
{
   assert(sync->type == &nvkmd_korin_sync_type);
   return container_of(sync, struct nvkmd_korin_sync, base);
}

static bool
sync_is_tl(const struct nvkmd_korin_sync *s)
{
   return s->base.flags & VK_SYNC_IS_TIMELINE;
}

/* les points atteints passent dans la valeur (verrou pris) */
static void
sync_refresh(struct nvkmd_korin_sync *s)
{
   uint32_t k = 0;
   for (uint32_t i = 0; i < s->n_points; i++) {
      struct korin_point *p = &s->points[i];
      if (tl_reached(p->tl, p->seq)) {
         if (sync_is_tl(s))
            s->value = MAX2(s->value, p->value);
         else
            s->value = 1;
         tl_unref(p->tl);
      } else {
         s->points[k++] = *p;
      }
   }
   s->n_points = k;
}

static void
sync_drop_points(struct nvkmd_korin_sync *s)
{
   for (uint32_t i = 0; i < s->n_points; i++)
      tl_unref(s->points[i].tl);
   s->n_points = 0;
}

/* (verrou pris) */
static bool
sync_add_point(struct nvkmd_korin_sync *s, uint64_t value, struct korin_tl *tl, uint64_t seq)
{
   sync_refresh(s);
   if (s->n_points == s->cap_points) {
      uint32_t cap = MAX2(4, s->cap_points * 2);
      struct korin_point *p = realloc(s->points, cap * sizeof(*p));
      if (p == NULL)
         return false;
      s->points = p;
      s->cap_points = cap;
   }
   s->points[s->n_points++] = (struct korin_point) { value, tl_ref(tl), seq };
   return true;
}

/* le point qui donnerait wait_value (verrou pris, sync_refresh fait) : pour une chronologique, le plus petit
 * qui suffit ; pour une binaire, le premier */
static struct korin_point *
sync_point_for(struct nvkmd_korin_sync *s, uint64_t wait_value)
{
   struct korin_point *best = NULL;
   for (uint32_t i = 0; i < s->n_points; i++) {
      struct korin_point *p = &s->points[i];
      if (!sync_is_tl(s))
         return p;
      if (p->value >= wait_value && (best == NULL || p->value < best->value))
         best = p;
   }
   return best;
}

static bool
sync_reached(struct nvkmd_korin_sync *s, uint64_t wait_value)
{
   return sync_is_tl(s) ? s->value >= wait_value : s->value != 0;
}

static VkResult
korin_sync_init(struct vk_device *device, struct vk_sync *_sync, uint64_t initial_value)
{
   call_once(&korin_once, korin_init_once);
   struct nvkmd_korin_sync *sync = korin_sync(_sync);
   sync->value = sync_is_tl(sync) ? initial_value : initial_value != 0;
   sync->points = NULL;
   sync->n_points = sync->cap_points = 0;
   return VK_SUCCESS;
}

static void
korin_sync_finish(struct vk_device *device, struct vk_sync *_sync)
{
   struct nvkmd_korin_sync *sync = korin_sync(_sync);
   mtx_lock(&korin_mtx);
   sync_drop_points(sync);
   mtx_unlock(&korin_mtx);
   free(sync->points);
}

/* (verrou pris) */
static void
korin_sync_set_locked(struct nvkmd_korin_sync *sync, uint64_t value)
{
   if (sync_is_tl(sync)) {
      /* une valeur chronologique ne recule jamais */
      if (value > sync->value)
         sync->value = value;
   } else {
      sync->value = 1;
   }
}

static VkResult
korin_sync_signal(struct vk_device *device, struct vk_sync *sync, uint64_t value)
{
   mtx_lock(&korin_mtx);
   korin_sync_set_locked(korin_sync(sync), value);
   u_cnd_monotonic_broadcast(&korin_cnd);
   mtx_unlock(&korin_mtx);
   return VK_SUCCESS;
}

static VkResult
korin_sync_get_value(struct vk_device *device, struct vk_sync *_sync, uint64_t *value)
{
   struct nvkmd_korin_sync *sync = korin_sync(_sync);
   mtx_lock(&korin_mtx);
   sync_refresh(sync);
   *value = sync->value;
   mtx_unlock(&korin_mtx);
   return VK_SUCCESS;
}

static VkResult
korin_sync_reset(struct vk_device *device, struct vk_sync *_sync)
{
   struct nvkmd_korin_sync *sync = korin_sync(_sync);
   mtx_lock(&korin_mtx);
   sync_drop_points(sync);
   sync->value = 0;
   u_cnd_monotonic_broadcast(&korin_cnd);
   mtx_unlock(&korin_mtx);
   return VK_SUCCESS;
}

static VkResult
korin_sync_move(struct vk_device *device, struct vk_sync *_dst, struct vk_sync *_src)
{
   struct nvkmd_korin_sync *src = korin_sync(_src), *dst = korin_sync(_dst);
   mtx_lock(&korin_mtx);
   sync_drop_points(dst);
   free(dst->points);
   dst->value = src->value;
   dst->points = src->points;
   dst->n_points = src->n_points;
   dst->cap_points = src->cap_points;
   src->points = NULL;
   src->n_points = src->cap_points = 0;
   src->value = 0;
   u_cnd_monotonic_broadcast(&korin_cnd);
   mtx_unlock(&korin_mtx);
   return VK_SUCCESS;
}

/* Les attentes du processeur : tout sous le verrou commun ; une synchro pas atteinte mais dont un point
 * suffirait : on dort dans le service (NVG_OP_WAIT sur ce contexte, par tranches : un signal du processeur
 * peut venir d'ailleurs) ; sans point (pas encore soumise, ou signal du processeur attendu) : sur la condition
 * commune, que chaque changement reveille. */
static VkResult
korin_sync_wait_many(struct vk_device *device, uint32_t wait_count, const struct vk_sync_wait *waits,
                     enum vk_sync_wait_flags wait_flags, uint64_t abs_timeout_ns)
{
   const bool any = wait_flags & VK_SYNC_WAIT_ANY;
   const bool pending = wait_flags & VK_SYNC_WAIT_PENDING;
   if (wait_count == 0)
      return VK_SUCCESS;

   mtx_lock(&korin_mtx);
   for (;;) {
      uint32_t n_done = 0;
      struct korin_tl *block_tl = NULL;
      uint64_t block_seq = 0;
      for (uint32_t i = 0; i < wait_count; i++) {
         struct nvkmd_korin_sync *s = korin_sync(waits[i].sync);
         sync_refresh(s);
         bool done = sync_reached(s, waits[i].wait_value);
         struct korin_point *p = done ? NULL : sync_point_for(s, waits[i].wait_value);
         if (!done && pending && p != NULL)
            done = true;   /* WAIT_PENDING : le signal est soumis */
         if (done) {
            n_done++;
            continue;
         }
         if (p != NULL && p->tl->lost) {
            const uint32_t lost = p->tl->lost;
            mtx_unlock(&korin_mtx);
            if (device)
               return vk_device_set_lost(device, "nvgpu : contexte perdu (raison %#x)", lost);
            return VK_ERROR_DEVICE_LOST;
         }
         if (p != NULL && block_tl == NULL) {
            block_tl = p->tl;
            block_seq = p->seq;
         }
      }
      if (any ? n_done > 0 : n_done == wait_count) {
         mtx_unlock(&korin_mtx);
         return VK_SUCCESS;
      }
      const uint64_t now = os_time_get_nano();
      if (abs_timeout_ns == 0 || now >= abs_timeout_ns) {
         mtx_unlock(&korin_mtx);
         return VK_TIMEOUT;
      }
      const uint64_t left_ms = (abs_timeout_ns - now) / 1000000 + 1;
      if (block_tl != NULL) {
         tl_ref(block_tl);
         mtx_unlock(&korin_mtx);
         /* (une attente parmi plusieurs : des tranches courtes, les autres peuvent finir avant) */
         const uint32_t slice = (any && wait_count > 1) ? 2 : 50;
         int r = tl_block(block_tl, block_seq, (uint32_t)MIN2(left_ms, slice));
         tl_unref(block_tl);
         mtx_lock(&korin_mtx);
         (void)r;   /* (la perte se voit au tour suivant, par tl->lost) */
      } else {
         uint64_t t = MIN2(abs_timeout_ns, now + 50000000ull);
         struct timespec ts = { (time_t)(t / 1000000000ull), (long)(t % 1000000000ull) };
         u_cnd_monotonic_timedwait(&korin_cnd, &korin_mtx, &ts);
      }
   }
}

const struct vk_sync_type nvkmd_korin_sync_type = {
   .size = sizeof(struct nvkmd_korin_sync),
   /* WAIT_PENDING : la valeur soumise est tenue a part (les points) ; pas de WAIT_BEFORE_SIGNAL : le runtime
    * fait lui-meme attendre une soumission dont l'attente n'est pas encore soumise (« assisted ») */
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

/* Turing : ce que nouveau_device.c met pour la memoire partagee */
static void
korin_turing_smem(struct nv_device_info *info)
{
   /* 32 ou 64 Ko de memoire partagee par SM, 64 Ko pour un groupe */
   info->sm_smem_sizes_kB[0] = 32;
   info->sm_smem_sizes_kB[1] = 64;
   info->sm_smem_size_count = 2;
   info->max_smem_per_wg_kB = 64;
   info->has_zcull_info = false;
}

/* Le TU117 du ZBook (sonde du 29/11 : 10de:1fbc rev. a1 a 01:00.0, PMC_BOOT_0 167000a1, 4096 Mo de VRAM).
 * GPC et TPC : ceux d'un TU117 complet (2 GPC, 8 TPC, 16 SM) ; le service donne les vrais (GSP-RM). Pas de
 * BAR, comme le service : memes types de memoire qu'avec le vrai GPU. */
static void
korin_tu117_info(struct nv_device_info *info)
{
   memset(info, 0, sizeof(*info));
   info->type = NV_DEVICE_TYPE_DIS;
   info->device_id = 0x1fbc;
   info->chipset = 0x167;
   snprintf(info->device_name, sizeof(info->device_name), "NVIDIA T1200 Laptop GPU (a blanc)");
   snprintf(info->chipset_name, sizeof(info->chipset_name), "TU117");
   info->pci.bus = 1;
   info->pci.revision_id = 0xa1;
   info->sm = 75;
   info->gpc_count = 2;
   info->tpc_count = 8;
   info->mp_per_tpc = 2;          /* Volta et apres */
   info->max_warps_per_mp = 32;   /* Turing (guide de reglage de Turing) */
   info->has_transfer_queue = true;   /* (comme le service : une file de copie, des canaux sur le moteur de copie) */
   info->cls_copy = TURING_DMA_COPY_A;
   info->cls_eng2d = FERMI_TWOD_A;
   info->cls_eng3d = TURING_A;
   info->cls_m2mf = KEPLER_INLINE_TO_MEMORY_B;
   info->cls_compute = TURING_COMPUTE_A;
   info->cls_gpfifo = TURING_CHANNEL_GPFIFO_A;
   info->vram_size_B = 4096ull << 20;
   info->bar_size_B = 0;
   korin_turing_smem(info);
}

/* le GPU decrit par le service (NVG_OP_INFO) */
static void
korin_svc_info(const struct nvg_info *in, struct nv_device_info *info)
{
   memset(info, 0, sizeof(*info));
   info->type = NV_DEVICE_TYPE_DIS;
   info->device_id = in->device;
   info->chipset = (uint16_t)in->chipset;
   memcpy(info->device_name, in->name, MIN2(sizeof(info->device_name), sizeof(in->name)));
   info->device_name[sizeof(info->device_name) - 1] = 0;
   const char *cn = in->chipset == 0x164 ? "TU104" : in->chipset == 0x166 ? "TU106" :
                    in->chipset == 0x167 ? "TU117" : in->chipset == 0x168 ? "TU116" : NULL;
   if (cn)
      snprintf(info->chipset_name, sizeof(info->chipset_name), "%s", cn);
   else
      snprintf(info->chipset_name, sizeof(info->chipset_name), "NV%03X", in->chipset);
   info->pci.domain = 0;
   info->pci.bus = (uint8_t)(in->pci_addr >> 8);
   info->pci.dev = (uint8_t)((in->pci_addr >> 3) & 0x1f);
   info->pci.func = (uint8_t)(in->pci_addr & 7);
   info->pci.revision_id = in->revision;
   info->sm = (uint8_t)in->sm;
   info->gpc_count = (uint8_t)in->gpc_count;
   info->tpc_count = (uint16_t)in->tpc_count;
   info->mp_per_tpc = (uint8_t)in->mp_per_tpc;
   info->max_warps_per_mp = (uint8_t)in->max_warps_per_mp;
   /* une famille de files de copie seule (NVK : deux files) : des canaux sur le moteur de copie (CE2), que le
    * service sait faire (COPY seul) ; llama.cpp y fait ses envois. Sans elle, NVK copie par des shaders */
   info->has_transfer_queue = true;
   info->cls_copy = (uint16_t)in->cls_copy;
   info->cls_eng2d = (uint16_t)in->cls_2d;
   info->cls_eng3d = (uint16_t)in->cls_3d;
   info->cls_m2mf = (uint16_t)in->cls_m2mf;
   info->cls_compute = (uint16_t)in->cls_compute;
   info->cls_gpfifo = (uint16_t)in->cls_gpfifo;
   info->vram_size_B = in->vram_size;  /* le tas que le service donne */
   info->bar_size_B = 0;               /* pas de projection de la VRAM (nvgpu_proto.h) */
   korin_turing_smem(info);
}

static VkResult nvkmd_korin_create_dev(struct nvkmd_pdev *pdev, struct vk_object_base *log_obj,
                                       struct nvkmd_dev **dev_out);

VkResult
nvkmd_korin_try_create_pdev(struct vk_object_base *log_obj, enum nvk_debug debug_flags,
                            struct nvkmd_pdev **pdev_out)
{
   call_once(&korin_once, korin_init_once);
   const bool dry = debug_get_bool_option("NVK_KORIN_DRY", false);
   if (!dry) {
      if (svc.chan < 0) {
         long ch = armpi_syscall(KSYS_SVC_OPEN, (long)NVG_SVC_NAME, 0, 0, 0, 0, 0);
         if (ch < 0) {
            mesa_logi("nvk : Korin : pas de GPU NVIDIA (le service nvgpu ne tourne pas : sudo nvgpu start)");
            return VK_ERROR_INCOMPATIBLE_DRIVER;
         }
         svc.chan = ch;
      }
      struct nvg_info in;
      memset(&in, 0, sizeof(in));
      long r = korin_call(NVG_OP_INFO, 0, 0, 0, 0, NULL, 0, NULL, &in, sizeof(in));
      if (r < 0 || in.version != NVG_VERSION || in.state != 1 || in.chipset < 0x160 || in.chipset >= 0x170 ||
          in.pid == 0) {
         mesa_logw("nvk : Korin : service nvgpu inutilisable (reponse %ld, version %u, etat %u, puce %03x)", r,
                   in.version, in.state, in.chipset);
         return VK_ERROR_INCOMPATIBLE_DRIVER;
      }
      if (in.va_start > NVKMD_KORIN_HEAP_START || in.va_end < NVKMD_KORIN_REPLAY_HEAP_END ||
          (in.bind_align && in.bind_align != KORIN_PAGE)) {
         mesa_logw("nvk : Korin : adresses du service %" PRIx64 "..%" PRIx64 ", liaisons de %u : pas celles de NVK",
                   in.va_start, in.va_end, in.bind_align);
         return VK_ERROR_INCOMPATIBLE_DRIVER;
      }
      svc.info = in;
      svc.gpu_wait = !debug_get_bool_option("NVK_KORIN_CPU_WAIT", false);
   }

   struct nvkmd_korin_pdev *pdev = CALLOC_STRUCT(nvkmd_korin_pdev);
   if (pdev == NULL)
      return vk_error(log_obj, VK_ERROR_OUT_OF_HOST_MEMORY);

   pdev->dry = dry;
   pdev->base.ops = &nvkmd_korin_pdev_ops;
   pdev->base.debug_flags = debug_flags;
   if (dry)
      korin_tu117_info(&pdev->base.dev_info);
   else
      korin_svc_info(&svc.info, &pdev->base.dev_info);
   pdev->base.dev_info.nc_atom_size_B = util_cache_granularity();
   pdev->base.kmd_info = (struct nvkmd_info) {
      .has_dma_buf = false,
      .has_get_vram_used = true,
      .has_alloc_tiled = false,     /* (pas de modificateurs DRM : rien a partager) */
      .has_map_fixed = false,
      .has_overmap = false,
      .has_compression = false,     /* (pas d'etiquettes de compression au service) */
   };
   pdev->base.bind_align_B = KORIN_PAGE;   /* les pages de 4 Ko du service (bind_align de NVG_OP_INFO) */
   pdev->sync_types[0] = &nvkmd_korin_sync_type;
   pdev->sync_types[1] = NULL;
   pdev->base.sync_types = pdev->sync_types;

   if (dry)
      mesa_logi("nvk : Korin, GPU a blanc (NVK_KORIN_DRY) : %s, rien n'est execute",
                pdev->base.dev_info.device_name);
   else
      mesa_logi("nvk : Korin, service nvgpu : %s (%03x, %u GPC, %u TPC, %" PRIu64 " Mo de VRAM), attentes "
                "entre contextes par le %s", pdev->base.dev_info.device_name, pdev->base.dev_info.chipset,
                pdev->base.dev_info.gpc_count, pdev->base.dev_info.tpc_count,
                pdev->base.dev_info.vram_size_B >> 20, svc.gpu_wait ? "GPU" : "processeur");
   *pdev_out = &pdev->base;
   return VK_SUCCESS;
}

static void
nvkmd_korin_pdev_destroy(struct nvkmd_pdev *_pdev)
{
   /* (le canal du service reste ouvert : un autre VkInstance peut venir ; le noyau le ferme a la fin) */
   FREE(nvkmd_korin_pdev(_pdev));
}

/* la VRAM tenue a blanc : un seul compteur, l'appareil physique n'en a qu'un */
static uint64_t korin_dry_vram_used;

static uint64_t
nvkmd_korin_pdev_get_vram_used(struct nvkmd_pdev *pdev)
{
   if (nvkmd_korin_pdev(pdev)->dry)
      return p_atomic_read(&korin_dry_vram_used);
   uint64_t out[4] = { 0 };
   if (korin_call(NVG_OP_VRAM_USED, 0, 0, 0, 0, NULL, 0, out, NULL, 0) < 0)
      return 0;
   return out[0];   /* (toute la VRAM prise : ce qui reste est le budget) */
}

const struct nvkmd_pdev_ops nvkmd_korin_pdev_ops = {
   .destroy = nvkmd_korin_pdev_destroy,
   .get_vram_used = nvkmd_korin_pdev_get_vram_used,
   .create_dev = nvkmd_korin_create_dev,
};

static bool
korin_dry(const struct nvkmd_dev *dev)
{
   return nvkmd_korin_pdev(dev->pdev)->dry;
}

/* --- les morceaux (la GART) ------------------------------------------------------------------------------- */

/* Un morceau : un tampon partage (ou plusieurs, de numeros consecutifs : projetes bout a bout), donne au
 * service. Les petites memoires sont des tranches de morceaux communs de 16 Mo ; une grande a le sien. Le
 * service en tient CHUNK_MAX (64) par client. */
#define KORIN_POOL_SIZE (16ull << 20)
#define KORIN_POOL_MAX (4ull << 20)     /* au-dela : un morceau a soi */
#define KORIN_POOL_BASE (1ull << 40)    /* (l'origine du tas d'un morceau commun : alignee sur tout) */

struct korin_chunk {
   struct list_head link;
   long buf;
   uint32_t nbuf;
   uint8_t *cpu;
   uint64_t bytes;
   bool pool;
   struct util_vma_heap heap;
   uint64_t used;
};

static simple_mtx_t gart_mutex = SIMPLE_MTX_INITIALIZER;
static struct list_head gart_pools = { &gart_pools, &gart_pools };
static struct list_head gart_dead = { &gart_dead, &gart_dead };   /* a rendre (le service a dit E_BUSY) */
static uint32_t gart_nchunks;

static long ksys2(long n, long a, long b) { return armpi_syscall(n, a, b, 0, 0, 0, 0); }

/* des tampons de numeros consecutifs (le noyau donne le plus petit libre ; une suite cassee recommence) ->
 * le premier, < 0 (comme bufs_run de korin_i915.c) */
static long
korin_bufs_run(uint64_t bytes, uint32_t k)
{
   long got[48], first = -1;
   uint32_t run = 0;
   int ng = 0;
   const uint64_t last = bytes - (uint64_t)(k - 1) * KBUF_SLOT;
   while (run < k && ng < 48) {
      const uint64_t sz = run == k - 1 ? last : KBUF_SLOT;
      long n = ksys2(KSYS_BUF_CREATE, (long)sz, 0);
      if (n < 0)
         break;
      got[ng++] = n;
      if (run && n != first + (long)run) {
         first = sz == KBUF_SLOT ? n : -1;
         run = sz == KBUF_SLOT;
         continue;
      }
      if (!run)
         first = n;
      run++;
   }
   for (int i = 0; i < ng; i++)
      if (run < k || got[i] < first || got[i] >= first + (long)k)
         ksys2(KSYS_BUF_FREE, got[i], 0);
   return run == k ? first : -1;
}

/* un morceau neuf, donne au service (verrou gart pris) */
static struct korin_chunk *
korin_chunk_new(uint64_t bytes, bool pool)
{
   const uint32_t k = (uint32_t)DIV_ROUND_UP(bytes, KBUF_SLOT);
   if (k > 32)
      return NULL;
   long n = k == 1 ? ksys2(KSYS_BUF_CREATE, (long)bytes, 0) : korin_bufs_run(bytes, k);
   if (n < 0)
      return NULL;
   uint32_t given = 0;
   for (; given < k; given++) {
      uint64_t out[4] = { 0 };
      const uint64_t sz = given == k - 1 ? bytes - (uint64_t)(k - 1) * KBUF_SLOT : KBUF_SLOT;
      if (ksys2(KSYS_BUF_GRANT, n + given, svc.info.pid) < 0 ||
          korin_call(NVG_OP_CHUNK, (uint64_t)(n + given), 0, 0, 0, NULL, 0, out, NULL, 0) < 0)
         break;
      if (out[1] < align64(sz, KORIN_PAGE)) {
         korin_call(NVG_OP_CHUNK_FREE, (uint64_t)(n + given), 0, 0, 0, NULL, 0, NULL, NULL, 0);
         break;
      }
   }
   if (given < k) {
      for (uint32_t i = 0; i < given; i++)
         korin_call(NVG_OP_CHUNK_FREE, (uint64_t)(n + i), 0, 0, 0, NULL, 0, NULL, NULL, 0);
      for (uint32_t i = 0; i < k; i++)
         ksys2(KSYS_BUF_FREE, n + i, 0);
      mesa_logw("nvk : Korin : morceau de %" PRIu64 " Ko refuse par le service (%u morceaux deja)",
                bytes >> 10, gart_nchunks);
      return NULL;
   }
   struct korin_chunk *c = CALLOC_STRUCT(korin_chunk);
   if (c == NULL)
      return NULL;
   c->buf = n;
   c->nbuf = k;
   c->cpu = (uint8_t *)(uintptr_t)(KBUF_VA_BASE + (uint64_t)n * KBUF_SLOT);
   c->bytes = bytes;
   c->pool = pool;
   if (pool) {
      util_vma_heap_init(&c->heap, KORIN_POOL_BASE, bytes);
      list_addtail(&c->link, &gart_pools);
   } else {
      list_inithead(&c->link);
   }
   gart_nchunks += k;
   if (korin_trace)
      mesa_logi("nvk : Korin : morceau %ld (%u tampon(s), %" PRIu64 " Ko)%s", n, k, bytes >> 10,
                pool ? ", commun" : "");
   return c;
}

/* rend un morceau au service -> false s'il est encore pris (E_BUSY : un lot tourne) (verrou gart pris) */
static bool
korin_chunk_release(struct korin_chunk *c)
{
   for (uint32_t i = 0; i < c->nbuf; i++) {
      long r = korin_call(NVG_OP_CHUNK_FREE, (uint64_t)(c->buf + i), 0, 0, 0, NULL, 0, NULL, NULL, 0);
      if (r == KE_BUSY) {
         /* (les tampons d'avant sont deja rendus au service : on ne garde que la suite) */
         c->buf += i;
         c->nbuf -= i;
         return false;
      }
      ksys2(KSYS_BUF_FREE, c->buf + i, 0);
      gart_nchunks--;
   }
   if (c->pool)
      util_vma_heap_finish(&c->heap);
   FREE(c);
   return true;
}

static void
korin_gart_retry_dead(void)
{
   list_for_each_entry_safe(struct korin_chunk, c, &gart_dead, link) {
      list_del(&c->link);
      if (!korin_chunk_release(c))
         list_addtail(&c->link, &gart_dead);
   }
}

static bool
korin_gart_alloc(uint64_t size, uint64_t align, struct korin_chunk **chunk_out, uint64_t *off_out)
{
   simple_mtx_lock(&gart_mutex);
   korin_gart_retry_dead();
   bool ok = false;
   if (size <= KORIN_POOL_MAX && align <= (2ull << 20)) {
      list_for_each_entry(struct korin_chunk, c, &gart_pools, link) {
         uint64_t a = util_vma_heap_alloc(&c->heap, size, MAX2(align, KORIN_PAGE));
         if (a) {
            c->used += size;
            *chunk_out = c;
            *off_out = a - KORIN_POOL_BASE;
            ok = true;
            break;
         }
      }
      if (!ok) {
         struct korin_chunk *c = korin_chunk_new(KORIN_POOL_SIZE, true);
         uint64_t a = c ? util_vma_heap_alloc(&c->heap, size, MAX2(align, KORIN_PAGE)) : 0;
         if (a) {
            c->used += size;
            *chunk_out = c;
            *off_out = a - KORIN_POOL_BASE;
            ok = true;
         }
      }
   } else {
      /* (un tampon du noyau est aligne sur sa page ; plus n'est pas garanti en adresse physique, mais le GPU
       * ne voit que l'adresse virtuelle, alignee comme demande) */
      struct korin_chunk *c = korin_chunk_new(align64(size, KORIN_PAGE), false);
      if (c) {
         c->used = size;
         *chunk_out = c;
         *off_out = 0;
         ok = true;
      }
   }
   simple_mtx_unlock(&gart_mutex);
   return ok;
}

static void
korin_gart_free(struct korin_chunk *c, uint64_t off, uint64_t size)
{
   simple_mtx_lock(&gart_mutex);
   if (c->pool) {
      util_vma_heap_free(&c->heap, KORIN_POOL_BASE + off, size);
      c->used -= size;
      /* un morceau commun vide est rendu, sauf s'il est le seul */
      if (c->used == 0 && !(c->link.prev == &gart_pools && c->link.next == &gart_pools)) {
         list_del(&c->link);
         if (!korin_chunk_release(c))
            list_addtail(&c->link, &gart_dead);
      }
   } else {
      if (!korin_chunk_release(c))
         list_addtail(&c->link, &gart_dead);
   }
   simple_mtx_unlock(&gart_mutex);
}

/* --- les liaisons (NVG_OP_BIND, par lots) ------------------------------------------------------------------ */

struct korin_binds {
   uint64_t dev;
   uint32_t n;
   struct nvg_bind e[NVG_BIND_MAX];
};

static VkResult
korin_binds_flush(struct korin_binds *b, struct vk_object_base *log_obj)
{
   if (b->n == 0)
      return VK_SUCCESS;
   long r = korin_call(NVG_OP_BIND, b->dev, b->n, 0, 0, b->e, b->n * sizeof(b->e[0]), NULL, NULL, 0);
   const uint32_t n = b->n;
   b->n = 0;
   if (r < 0) {
      for (uint32_t i = 0; i < n; i++)
         mesa_loge("nvk : Korin : liaison refusee : op %u [%" PRIx64 ", +%" PRIx64 ") -> %u+%" PRIx64 " sorte %u",
                   b->e[i].op, b->e[i].va, b->e[i].bytes, b->e[i].handle, b->e[i].offset, b->e[i].pte_kind);
      return korin_vk_error(log_obj, r, "NVG_OP_BIND");
   }
   return VK_SUCCESS;
}

static VkResult
korin_binds_add(struct korin_binds *b, struct vk_object_base *log_obj, const struct nvg_bind *e)
{
   if (b->n > 0) {
      /* (comme nouveau : deux liaisons qui se suivent n'en font qu'une) */
      struct nvg_bind *p = &b->e[b->n - 1];
      if (p->op == e->op && p->handle == e->handle && p->pte_kind == e->pte_kind && p->flags == e->flags &&
          p->va + p->bytes == e->va && (e->op == NVG_UNBIND || p->offset + p->bytes == e->offset)) {
         p->bytes += e->bytes;
         return VK_SUCCESS;
      }
   }
   if (b->n == NVG_BIND_MAX) {
      VkResult r = korin_binds_flush(b, log_obj);
      if (r != VK_SUCCESS)
         return r;
   }
   b->e[b->n++] = *e;
   return VK_SUCCESS;
}

static bool korin_kind_warned;

/* [va, va + range) -> mem a partir de mem_off */
static VkResult
korin_bind_mem(struct korin_binds *b, struct vk_object_base *log_obj, struct nvkmd_va *va, uint64_t va_off,
               struct nvkmd_korin_mem *mem, uint64_t mem_off, uint64_t range)
{
   nvkmd_korin_va(va)->bound = true;
   if (mem->place == KORIN_VRAM) {
      const struct nvg_bind e = { va->addr + va_off, range, NVG_BIND_VRAM, (uint32_t)mem->vram, mem_off,
                                  va->pte_kind, 0 };
      return korin_binds_add(b, log_obj, &e);
   }
   /* GART : le service refuse une sorte (pte_kind) en memoire du PC ; une image pavee y est liee en sorte 0
    * (pas de compression ici : NVK ne demande que des sortes sans compression, has_compression = false) */
   if (va->pte_kind && !korin_kind_warned) {
      korin_kind_warned = true;
      mesa_logw("nvk : Korin : image pavee (sorte %#x) en memoire du PC : liee en sorte 0", va->pte_kind);
   }
   uint64_t off = mem->chunk_off + mem_off, done = 0;
   while (done < range) {
      const uint32_t bi = (uint32_t)(off / KBUF_SLOT);
      const uint64_t in = off % KBUF_SLOT, n = MIN2(range - done, KBUF_SLOT - in);
      const struct nvg_bind e = { va->addr + va_off + done, n, NVG_BIND_GART, (uint32_t)(mem->chunk->buf + bi), in,
                                  0, 0 };
      VkResult r = korin_binds_add(b, log_obj, &e);
      if (r != VK_SUCCESS)
         return r;
      done += n;
      off += n;
   }
   return VK_SUCCESS;
}

static VkResult
korin_unbind(struct korin_binds *b, struct vk_object_base *log_obj, uint64_t addr, uint64_t range)
{
   const struct nvg_bind e = { addr, range, NVG_UNBIND, 0, 0, 0, 0 };
   return korin_binds_add(b, log_obj, &e);
}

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
static void nvkmd_korin_mem_free(struct nvkmd_mem *_mem);

static uint64_t korin_dev_serial;

static VkResult
nvkmd_korin_create_dev(struct nvkmd_pdev *pdev, struct vk_object_base *log_obj,
                       struct nvkmd_dev **dev_out)
{
   struct nvkmd_korin_dev *dev = CALLOC_STRUCT(nvkmd_korin_dev);
   if (dev == NULL)
      return vk_error(log_obj, VK_ERROR_OUT_OF_HOST_MEMORY);

   if (!nvkmd_korin_pdev(pdev)->dry) {
      uint64_t out[4] = { 0 };
      long r = korin_call(NVG_OP_DEV_CREATE, 0, 0, 0, 0, NULL, 0, out, NULL, 0);
      if (r < 0) {
         FREE(dev);
         return korin_vk_error(log_obj, r, "NVG_OP_DEV_CREATE");
      }
      dev->handle = out[0];
   }

   dev->base.ops = &nvkmd_korin_dev_ops;
   dev->base.pdev = pdev;
   dev->base.va_start = 0;
   dev->base.va_end = NVKMD_KORIN_REPLAY_HEAP_END;
   list_inithead(&dev->base.mems);
   simple_mtx_init(&dev->base.mems_mutex, mtx_plain);
   dev->serial = p_atomic_inc_return(&korin_dev_serial);

   simple_mtx_init(&dev->heap_mutex, mtx_plain);
   util_vma_heap_init(&dev->heap, NVKMD_KORIN_HEAP_START,
                      NVKMD_KORIN_HEAP_END - NVKMD_KORIN_HEAP_START);
   util_vma_heap_init(&dev->replay_heap, NVKMD_KORIN_REPLAY_HEAP_START,
                      NVKMD_KORIN_REPLAY_HEAP_END - NVKMD_KORIN_REPLAY_HEAP_START);
   simple_mtx_init(&dev->fence_mutex, mtx_plain);

   *dev_out = &dev->base;
   return VK_SUCCESS;
}

static void
nvkmd_korin_dev_destroy(struct nvkmd_dev *_dev)
{
   struct nvkmd_korin_dev *dev = nvkmd_korin_dev(_dev);
   if (dev->fences)
      nvkmd_korin_mem_free(&dev->fences->base);
   if (!korin_dry(_dev)) {
      long r = korin_call(NVG_OP_DEV_DESTROY, dev->handle, 0, 0, 0, NULL, 0, NULL, NULL, 0);
      if (r < 0)
         mesa_logw("nvk : Korin : NVG_OP_DEV_DESTROY refuse (%ld)", r);
   }
   simple_mtx_destroy(&dev->fence_mutex);
   util_vma_heap_finish(&dev->replay_heap);
   util_vma_heap_finish(&dev->heap);
   simple_mtx_destroy(&dev->heap_mutex);
   simple_mtx_destroy(&dev->base.mems_mutex);
   FREE(dev);
}

static uint64_t
nvkmd_korin_dev_get_gpu_timestamp(struct nvkmd_dev *dev)
{
   /* a blanc : l'horloge du processeur, en ns comme PTIMER */
   if (korin_dry(dev))
      return os_time_get_nano();
   uint64_t out[4] = { 0 };
   if (korin_call(NVG_OP_TIMESTAMP, 0, 0, 0, 0, NULL, 0, out, NULL, 0) < 0)
      return 0;
   return out[0];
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

   /* comme nouveau : au moins l'alignement des liaisons, la taille arrondie. (NVKMD_VA_SPARSE : le service
    * n'a pas de PTE « eparses » ; une adresse jamais liee y fait une faute, pas un zero) */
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
   struct nvkmd_korin_va *va = nvkmd_korin_va(_va);
   bool leak = false;
   if (!korin_dry(_va->dev) && va->bound) {
      /* comme nouveau : liberer l'adresse delie tout ce qui y est ; si le service refuse, l'adresse est
       * perdue (pas reprise avec des pages encore liees) */
      struct korin_binds b = { .dev = dev->handle };
      leak = korin_unbind(&b, NULL, _va->addr, _va->size_B) != VK_SUCCESS ||
             korin_binds_flush(&b, NULL) != VK_SUCCESS;
   }
   if (!leak) {
      simple_mtx_lock(&dev->heap_mutex);
      if (_va->flags & NVKMD_VA_REPLAY)
         util_vma_heap_free(&dev->replay_heap, _va->addr, _va->size_B);
      else
         util_vma_heap_free(&dev->heap, _va->addr, _va->size_B);
      simple_mtx_unlock(&dev->heap_mutex);
   }
   FREE(va);
}

static VkResult
nvkmd_korin_va_bind_mem(struct nvkmd_va *va, struct vk_object_base *log_obj, uint64_t va_offset_B,
                        struct nvkmd_mem *mem, uint64_t mem_offset_B, uint64_t range_B)
{
   if (va_offset_B > va->size_B || range_B > va->size_B - va_offset_B ||
       mem_offset_B > mem->size_B || range_B > mem->size_B - mem_offset_B)
      return vk_errorf(log_obj, VK_ERROR_UNKNOWN, "liaison hors des bornes");
   if (korin_dry(va->dev))
      return VK_SUCCESS;   /* a blanc : pas de tables de pages */
   struct korin_binds b = { .dev = nvkmd_korin_dev(va->dev)->handle };
   VkResult r = korin_bind_mem(&b, log_obj, va, va_offset_B, nvkmd_korin_mem(mem), mem_offset_B, range_B);
   if (r == VK_SUCCESS)
      r = korin_binds_flush(&b, log_obj);
   return r;
}

static VkResult
nvkmd_korin_va_unbind(struct nvkmd_va *va, struct vk_object_base *log_obj, uint64_t va_offset_B,
                      uint64_t range_B)
{
   if (va_offset_B > va->size_B || range_B > va->size_B - va_offset_B)
      return vk_errorf(log_obj, VK_ERROR_UNKNOWN, "deliaison hors des bornes");
   if (korin_dry(va->dev))
      return VK_SUCCESS;
   struct korin_binds b = { .dev = nvkmd_korin_dev(va->dev)->handle };
   VkResult r = korin_unbind(&b, log_obj, va->addr + va_offset_B, range_B);
   if (r == VK_SUCCESS)
      r = korin_binds_flush(&b, log_obj);
   return r;
}

const struct nvkmd_va_ops nvkmd_korin_va_ops = {
   .free = nvkmd_korin_va_free,
   .bind_mem = nvkmd_korin_va_bind_mem,
   .unbind = nvkmd_korin_va_unbind,
};

/* --- la memoire ------------------------------------------------------------------------------------------ */

static uint32_t korin_next_handle = 1;

/* la place : ce qui doit etre vu du processeur va en GART (pas de BAR) ; sinon la VRAM */
static enum korin_place
korin_place_for(enum nvkmd_mem_flags flags)
{
   if (flags & (NVKMD_MEM_CAN_MAP | NVKMD_MEM_GART))
      return KORIN_GART;
   return KORIN_VRAM;
}

static VkResult
nvkmd_korin_alloc_tiled_mem(struct nvkmd_dev *_dev, struct vk_object_base *log_obj, uint64_t size_B,
                            uint64_t align_B, uint8_t pte_kind, uint16_t tile_mode,
                            enum nvkmd_mem_flags flags, struct nvkmd_mem **mem_out)
{
   struct nvkmd_korin_dev *dev = nvkmd_korin_dev(_dev);
   const uint64_t page = _dev->pdev->bind_align_B;
   align_B = MAX2(align_B, page);
   size_B = align64(size_B, page);
   const bool dry = korin_dry(_dev);

   struct nvkmd_korin_mem *mem = CALLOC_STRUCT(nvkmd_korin_mem);
   if (mem == NULL)
      return vk_error(log_obj, VK_ERROR_OUT_OF_HOST_MEMORY);
   mem->handle = p_atomic_inc_return(&korin_next_handle);

   enum nvkmd_mem_flags mflags = flags;
   bool vram_used = false;
   if (dry) {
      /* a blanc, la VRAM du TU117 est une limite comme une autre */
      mem->place = KORIN_DRY;
      vram_used = !(flags & NVKMD_MEM_GART);
      if (vram_used && p_atomic_read(&korin_dry_vram_used) + size_B > _dev->pdev->dev_info.vram_size_B) {
         FREE(mem);
         return vk_errorf(log_obj, VK_ERROR_OUT_OF_DEVICE_MEMORY, "VRAM a blanc pleine");
      }
      void *cpu = NULL;
      if (posix_memalign(&cpu, MIN2(align_B, (uint64_t)1 << 21), size_B) != 0) {
         FREE(mem);
         return vk_errorf(log_obj, VK_ERROR_OUT_OF_DEVICE_MEMORY,
                          "pas de RAM pour %" PRIu64 " octets a blanc", size_B);
      }
      memset(cpu, 0, size_B);   /* le noyau rend une memoire du GPU remise a zero */
      mem->cpu = cpu;
      mflags |= NVKMD_MEM_COHERENT;
   } else {
      mem->place = korin_place_for(flags);
      if (mem->place == KORIN_VRAM) {
         uint64_t out[4] = { 0 };
         long r = korin_call(NVG_OP_VRAM_ALLOC, dev->handle, size_B, MIN2(align_B, 1ull << 30), 0, NULL, 0,
                             out, NULL, 0);
         if (r == KE_NOMEM && !(flags & NVKMD_MEM_VRAM) && pte_kind == 0) {
            /* NVKMD_MEM_LOCAL : « aussi pres que possible » ; la VRAM pleine, la GART */
            mem->place = KORIN_GART;
         } else if (r < 0) {
            FREE(mem);
            return korin_vk_error(log_obj, r, "NVG_OP_VRAM_ALLOC");
         } else {
            mem->vram = out[0];
         }
      }
      if (mem->place == KORIN_GART) {
         if (!korin_gart_alloc(size_B, align_B, &mem->chunk, &mem->chunk_off)) {
            FREE(mem);
            return vk_errorf(log_obj, VK_ERROR_OUT_OF_DEVICE_MEMORY,
                             "pas de morceau pour %" PRIu64 " Ko en GART", size_B >> 10);
         }
         mem->cpu = mem->chunk->cpu + mem->chunk_off;
         /* (le service et le noyau rendent un tampon neuf a zero ; une tranche reprise ne l'est plus) */
         memset(mem->cpu, 0, size_B);
         mflags |= NVKMD_MEM_COHERENT;   /* le PCIe du PC est coherent (morceaux en ecriture differee) */
      }
   }

   nvkmd_mem_init(_dev, &mem->base, &nvkmd_korin_mem_ops, mflags, size_B, (uint32_t)page);

   enum nvkmd_va_flags va_flags = (mem->place == KORIN_GART || (flags & NVKMD_MEM_GART)) ? NVKMD_VA_GART : 0;
   VkResult result = nvkmd_dev_alloc_va(_dev, log_obj, va_flags, pte_kind, size_B, align_B, 0,
                                        &mem->base.va);
   if (result == VK_SUCCESS) {
      result = nvkmd_va_bind_mem(mem->base.va, log_obj, 0, &mem->base, 0, size_B);
      if (result != VK_SUCCESS)
         nvkmd_va_free(mem->base.va);
   }
   if (result != VK_SUCCESS) {
      if (mem->place == KORIN_DRY)
         free(mem->cpu);
      else if (mem->place == KORIN_GART)
         korin_gart_free(mem->chunk, mem->chunk_off, size_B);
      else
         korin_call(NVG_OP_VRAM_FREE, dev->handle, mem->vram, 0, 0, NULL, 0, NULL, NULL, 0);
      FREE(mem);
      return result;
   }
   if (vram_used)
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
   struct nvkmd_korin_dev *dev = nvkmd_korin_dev(_mem->dev);
   nvkmd_va_free(_mem->va);   /* (delie l'adresse de la memoire) */
   switch (mem->place) {
   case KORIN_DRY:
      if (!(_mem->flags & NVKMD_MEM_GART))
         p_atomic_add(&korin_dry_vram_used, -(int64_t)_mem->size_B);
      free(mem->cpu);
      break;
   case KORIN_GART:
      korin_gart_free(mem->chunk, mem->chunk_off, _mem->size_B);
      break;
   case KORIN_VRAM: {
      /* deliee partout tout de suite, rendue au tas quand les lots deja donnes sont finis (le service) */
      long r = korin_call(NVG_OP_VRAM_FREE, dev->handle, mem->vram, 0, 0, NULL, 0, NULL, NULL, 0);
      if (r < 0)
         mesa_logw("nvk : Korin : NVG_OP_VRAM_FREE refuse (%ld)", r);
      break;
   }
   }
   FREE(mem);
}

static VkResult
nvkmd_korin_mem_map(struct nvkmd_mem *_mem, struct vk_object_base *log_obj,
                    enum nvkmd_mem_map_flags flags, void *fixed_addr, void **map_out)
{
   struct nvkmd_korin_mem *mem = nvkmd_korin_mem(_mem);
   if (flags & NVKMD_MEM_MAP_FIXED)
      return vk_errorf(log_obj, VK_ERROR_MEMORY_MAP_FAILED, "Korin : pas de projection a adresse fixe");
   if (mem->cpu == NULL)
      return vk_errorf(log_obj, VK_ERROR_MEMORY_MAP_FAILED, "Korin : la VRAM n'est pas vue du processeur");
   *map_out = mem->cpu;
   return VK_SUCCESS;
}

static void
nvkmd_korin_mem_unmap(struct nvkmd_mem *mem, enum nvkmd_mem_map_flags flags, void *map)
{
   /* la projection est celle du morceau (ou la RAM a blanc) : rien a defaire */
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

/* une memoire du backend, vue du processeur, hors de la liste de NVK (rendue par nvkmd_korin_mem_free) */
static VkResult
korin_internal_mem(struct nvkmd_dev *dev, struct vk_object_base *log_obj, uint64_t size,
                   struct nvkmd_korin_mem **out)
{
   struct nvkmd_mem *m;
   VkResult r = nvkmd_korin_alloc_mem(dev, log_obj, size, 0, NVKMD_MEM_GART | NVKMD_MEM_CAN_MAP, &m);
   if (r == VK_SUCCESS)
      *out = nvkmd_korin_mem(m);
   return r;
}

/* --- les contextes (canaux) -------------------------------------------------------------------------------- */

#define KORIN_SLOT_B 256u

/* les commandes du backend : un en-tete « INC » (nv_push.h, NVC0_FIFO_PKHDR_SQ) */
static inline uint32_t
korin_hdr(uint32_t subc, uint32_t mthd, uint32_t n)
{
   return (1u << 29) | (n << 16) | (subc << 13) | (mthd >> 2);
}

/* une case libre de l'anneau du contexte (attend la fin du lot qui la lisait) -> son numero, -1 */
static int
korin_ring_slot(struct nvkmd_korin_ctx *ctx)
{
   const uint32_t i = ctx->ring_next;
   ctx->ring_next = (ctx->ring_next + 1) % KORIN_RING_SLOTS;
   if (ctx->slot[i].seq && tl_wait(ctx->tl, ctx->slot[i].seq) != VK_SUCCESS)
      return -1;
   ctx->slot[i].seq = 0;
   for (uint32_t k = 0; k < ctx->slot[i].n_acq; k++)
      tl_unref(ctx->slot[i].acq[k].tl);
   ctx->slot[i].n_acq = 0;
   return (int)i;
}

/* les entrees donnees au service, NVG_EXEC_MAX par appel, NVG_EXEC_MORE entre deux (une soumission ne fait
 * qu'un lot, comme un DRM_NOUVEAU_EXEC) ; au-dela de 256 entrees sans barriere, une barriere entre deux
 * entrees completes (la GPFIFO du service a 1024 places, que des entrees pas encore lancees ne liberent pas).
 * incomplete[i] : l'entree i se continue dans la suivante. -> VK_SUCCESS, la derniere barriere dans *seq_out */
static VkResult
korin_send(struct nvkmd_korin_ctx *ctx, struct vk_object_base *log_obj, const struct nvg_exec *e,
           const bool *incomplete, uint32_t n, uint64_t *seq_out)
{
   uint32_t i = 0, since_kick = 0;
   while (i < n) {
      const uint32_t k = MIN2(NVG_EXEC_MAX, n - i);
      bool more = i + k < n;
      if (more && since_kick + k >= 256 && !incomplete[i + k - 1])
         more = false;
      for (;;) {
         uint64_t out[4] = { 0 };
         long r = korin_call(NVG_OP_EXEC, ctx->tl->handle, k, more ? NVG_EXEC_MORE : 0, 0, e + i,
                             k * sizeof(e[0]), out, NULL, 0);
         if (r == 0) {
            if (!more) {
               mtx_lock(&korin_mtx);
               ctx->tl->submitted = out[0];
               mtx_unlock(&korin_mtx);
               *seq_out = out[0];
            }
            break;
         }
         if (r == KE_AGAIN) {
            /* la GPFIFO pleine : attendre un lot de plus fini */
            mtx_lock(&korin_mtx);
            tl_refresh(ctx->tl);
            const uint64_t next = ctx->tl->done + 1, sub = ctx->tl->submitted;
            mtx_unlock(&korin_mtx);
            if (next > sub)
               return vk_errorf(log_obj, VK_ERROR_DEVICE_LOST, "nvgpu : GPFIFO pleine sans lot en cours");
            if (tl_wait(ctx->tl, next) != VK_SUCCESS)
               return vk_errorf(log_obj, VK_ERROR_DEVICE_LOST, "nvgpu : contexte perdu");
            continue;
         }
         if (r == KE_IO) {
            mtx_lock(&korin_mtx);
            tl_refresh(ctx->tl);
            if (!ctx->tl->lost)
               ctx->tl->lost = NVG_LOST_STOP << 16;
            const uint32_t lost = ctx->tl->lost;
            mtx_unlock(&korin_mtx);
            return vk_errorf(log_obj, VK_ERROR_DEVICE_LOST, "nvgpu : contexte perdu (raison %#x)", lost);
         }
         return korin_vk_error(log_obj, r, "NVG_OP_EXEC");
      }
      since_kick = more ? since_kick + k : 0;
      i += k;
   }
   return VK_SUCCESS;
}

/* les attentes en suspens -> des entrees (semaphores de l'hote ACQ_STRICT_GEQ en 64 bits, ACQUIRE_SWITCH_TSG :
 * le canal cede sa place en attendant), dans des cases de l'anneau ; slots_out : les cases a marquer */
static VkResult
korin_acq_entries(struct nvkmd_korin_ctx *ctx, struct nvg_exec *e, uint32_t *n, int *slots, uint32_t *n_slots)
{
   uint32_t a = 0;
   while (a < ctx->n_acq) {
      int s = korin_ring_slot(ctx);
      if (s < 0)
         return VK_ERROR_DEVICE_LOST;
      uint32_t *p = (uint32_t *)((uint8_t *)ctx->ring->cpu + s * KORIN_SLOT_B), w = 0;
      while (a < ctx->n_acq && ctx->slot[s].n_acq < ARRAY_SIZE(ctx->slot[s].acq)) {
         const struct korin_acq *q = &ctx->acq[a++];
         p[w++] = korin_hdr(0, NVC46F_SEM_ADDR_LO, 5);
         p[w++] = (uint32_t)q->tl->fence_va;
         p[w++] = (uint32_t)(q->tl->fence_va >> 32);
         p[w++] = (uint32_t)q->seq;
         p[w++] = (uint32_t)(q->seq >> 32);
         p[w++] = NVC46F_SEM_EXECUTE_OPERATION_ACQ_STRICT_GEQ |
                  (NVC46F_SEM_EXECUTE_ACQUIRE_SWITCH_TSG_EN << 12) |
                  (NVC46F_SEM_EXECUTE_PAYLOAD_SIZE_64BIT << 24);
         ctx->slot[s].acq[ctx->slot[s].n_acq++] = *q;   /* (la reference passe a la case) */
      }
      e[(*n)++] = (struct nvg_exec) { ctx->ring->base.va->addr + s * KORIN_SLOT_B, w * 4, 0 };
      slots[(*n_slots)++] = s;
   }
   ctx->gpu_waits += ctx->n_acq;
   ctx->n_acq = 0;
   return VK_SUCCESS;
}

/* les attentes en suspens, seules, en un lot (avant un signal ou une fin sans lot) */
static VkResult
korin_flush_acq(struct nvkmd_korin_ctx *ctx, struct vk_object_base *log_obj)
{
   if (ctx->n_acq == 0)
      return VK_SUCCESS;
   struct nvg_exec e[KORIN_RING_SLOTS];
   bool inc[KORIN_RING_SLOTS] = { false };
   int slots[KORIN_RING_SLOTS];
   uint32_t n = 0, ns = 0;
   if (ctx->n_acq > 10 * (KORIN_RING_SLOTS / 2))
      return vk_errorf(log_obj, VK_ERROR_OUT_OF_HOST_MEMORY, "Korin : trop d'attentes");
   VkResult r = korin_acq_entries(ctx, e, &n, slots, &ns);
   uint64_t seq = 0;
   if (r == VK_SUCCESS)
      r = korin_send(ctx, log_obj, e, inc, n, &seq);
   for (uint32_t i = 0; i < ns; i++)
      ctx->slot[slots[i]].seq = r == VK_SUCCESS ? seq : 0;
   return r;
}

static void
korin_acq_add(struct nvkmd_korin_ctx *ctx, struct korin_tl *tl, uint64_t seq)
{
   for (uint32_t i = 0; i < ctx->n_acq; i++)
      if (ctx->acq[i].tl == tl) {
         ctx->acq[i].seq = MAX2(ctx->acq[i].seq, seq);
         return;
      }
   if (ctx->n_acq == ctx->cap_acq) {
      uint32_t cap = MAX2(8, ctx->cap_acq * 2);
      struct korin_acq *a = realloc(ctx->acq, cap * sizeof(*a));
      if (a == NULL) {
         /* (plus de memoire : l'attente par le processeur, tout de suite) */
         tl_wait(tl, seq);
         return;
      }
      ctx->acq = a;
      ctx->cap_acq = cap;
   }
   ctx->acq[ctx->n_acq++] = (struct korin_acq) { tl_ref(tl), seq };
}

/* la premiere commande d'un canal : ses sous-canaux lies aux objets crees par le service, aux places de NVK
 * (nv_push.h : 3D 0, calcul 1, M2MF 2, 2D 3, copie 4), comme « nvgpu test » (test.h) l'a fait sur le GPU */
static VkResult
korin_ctx_bind_objects(struct nvkmd_korin_ctx *ctx, struct vk_object_base *log_obj)
{
   const struct nv_device_info *info = &ctx->base.dev->pdev->dev_info;
   int s = korin_ring_slot(ctx);
   if (s < 0)
      return VK_ERROR_DEVICE_LOST;
   uint32_t *p = (uint32_t *)((uint8_t *)ctx->ring->cpu + s * KORIN_SLOT_B), w = 0;
   const struct { enum nvkmd_engines e; uint32_t subc; uint32_t cls; } objs[] = {
      { NVKMD_ENGINE_3D, 0, info->cls_eng3d },
      { NVKMD_ENGINE_COMPUTE, 1, info->cls_compute },
      { NVKMD_ENGINE_M2MF, 2, info->cls_m2mf },
      { NVKMD_ENGINE_2D, 3, info->cls_eng2d },
      { NVKMD_ENGINE_COPY, 4, info->cls_copy },
   };
   for (uint32_t i = 0; i < ARRAY_SIZE(objs); i++)
      if (ctx->engines & objs[i].e) {
         p[w++] = korin_hdr(objs[i].subc, NVC46F_SET_OBJECT, 1);
         p[w++] = objs[i].cls;
      }
   if (w == 0)
      return VK_SUCCESS;
   const struct nvg_exec e = { ctx->ring->base.va->addr + s * KORIN_SLOT_B, w * 4, 0 };
   const bool inc = false;
   uint64_t seq = 0;
   VkResult r = korin_send(ctx, log_obj, &e, &inc, 1, &seq);
   ctx->slot[s].seq = r == VK_SUCCESS ? seq : 0;
   return r;
}

/* une place de barriere dans la page de l'appareil (256 ; reprises en tournant : un contexte fini depuis
 * longtemps n'est plus attendu par personne) */
static VkResult
korin_fence_slot(struct nvkmd_korin_dev *dev, struct vk_object_base *log_obj, uint32_t *idx)
{
   simple_mtx_lock(&dev->fence_mutex);
   VkResult r = VK_SUCCESS;
   if (dev->fences == NULL)
      r = korin_internal_mem(&dev->base, log_obj, KORIN_PAGE, &dev->fences);
   if (r == VK_SUCCESS) {
      *idx = dev->fence_next;
      dev->fence_next = (dev->fence_next + 1) % (KORIN_PAGE / sizeof(struct nvg_fence));
   }
   simple_mtx_unlock(&dev->fence_mutex);
   return r;
}

static VkResult
nvkmd_korin_create_ctx(struct nvkmd_dev *_dev, struct vk_object_base *log_obj, enum nvkmd_engines engines,
                       struct nvkmd_ctx **ctx_out)
{
   struct nvkmd_korin_dev *dev = nvkmd_korin_dev(_dev);
   struct nvkmd_korin_ctx *ctx = CALLOC_STRUCT(nvkmd_korin_ctx);
   if (ctx == NULL)
      return vk_error(log_obj, VK_ERROR_OUT_OF_HOST_MEMORY);
   ctx->base.ops = &nvkmd_korin_ctx_ops;
   ctx->base.dev = _dev;
   ctx->engines = engines;
   ctx->bind_only = engines == NVKMD_ENGINE_BIND;
   if (korin_dry(_dev) || ctx->bind_only) {
      *ctx_out = &ctx->base;
      return VK_SUCCESS;
   }
   assert(!(engines & NVKMD_ENGINE_BIND));
   STATIC_ASSERT(NVKMD_ENGINE_COPY == (int)NVG_ENGINE_COPY);
   STATIC_ASSERT(NVKMD_ENGINE_2D == (int)NVG_ENGINE_2D);
   STATIC_ASSERT(NVKMD_ENGINE_3D == (int)NVG_ENGINE_3D);
   STATIC_ASSERT(NVKMD_ENGINE_M2MF == (int)NVG_ENGINE_M2MF);
   STATIC_ASSERT(NVKMD_ENGINE_COMPUTE == (int)NVG_ENGINE_COMPUTE);

   uint32_t fi = 0;
   VkResult result = korin_fence_slot(dev, log_obj, &fi);
   if (result == VK_SUCCESS)
      result = korin_internal_mem(_dev, log_obj, KORIN_RING_SLOTS * KORIN_SLOT_B, &ctx->ring);
   if (result != VK_SUCCESS) {
      FREE(ctx);
      return result;
   }
   struct korin_chunk *fc = dev->fences->chunk;
   const uint64_t foff = dev->fences->chunk_off + fi * sizeof(struct nvg_fence);
   uint64_t out[4] = { 0 };
   long r = korin_call(NVG_OP_CTX_CREATE, dev->handle, engines & NVG_ENGINE_ALL,
                       (uint64_t)(fc->buf + foff / KBUF_SLOT), foff % KBUF_SLOT, NULL, 0, out, NULL, 0);
   if (r < 0) {
      nvkmd_korin_mem_free(&ctx->ring->base);
      FREE(ctx);
      return r == KE_NOMEM ? vk_error(log_obj, VK_ERROR_TOO_MANY_OBJECTS)
                           : korin_vk_error(log_obj, r, "NVG_OP_CTX_CREATE");
   }
   struct korin_tl *tl = CALLOC_STRUCT(korin_tl);
   if (tl == NULL) {
      korin_call(NVG_OP_CTX_DESTROY, out[0], 0, 0, 0, NULL, 0, NULL, NULL, 0);
      nvkmd_korin_mem_free(&ctx->ring->base);
      FREE(ctx);
      return vk_error(log_obj, VK_ERROR_OUT_OF_HOST_MEMORY);
   }
   tl->refs = 1;
   tl->handle = out[0];
   tl->fence = (volatile struct nvg_fence *)((uint8_t *)dev->fences->cpu + fi * sizeof(struct nvg_fence));
   tl->fence_va = dev->fences->base.va->addr + fi * sizeof(struct nvg_fence);
   tl->dev_serial = dev->serial;
   ctx->tl = tl;
   if (korin_trace)
      mesa_logi("nvk : Korin : contexte %#" PRIx64 " (moteurs %#x, servis %#" PRIx64 ", canal %" PRIu64 ")",
                out[0], engines, out[1], out[2]);
   result = korin_ctx_bind_objects(ctx, log_obj);
   if (result != VK_SUCCESS) {
      nvkmd_korin_ctx_ops.destroy(&ctx->base);
      return result;
   }
   *ctx_out = &ctx->base;
   return VK_SUCCESS;
}

static void
nvkmd_korin_ctx_destroy(struct nvkmd_ctx *_ctx)
{
   struct nvkmd_korin_ctx *ctx = nvkmd_korin_ctx(_ctx);
   if (korin_trace)
      mesa_logi("nvk : Korin, contexte %#x : %" PRIu64 " lots, %" PRIu64 " octets de commandes, %" PRIu64
                " attentes par le GPU, %" PRIu64 " par le processeur", ctx->engines, ctx->exec_count, ctx->push_B,
                ctx->gpu_waits, ctx->cpu_waits);
   for (uint32_t i = 0; i < ctx->n_acq; i++)
      tl_unref(ctx->acq[i].tl);
   free(ctx->acq);
   if (ctx->tl) {
      /* le service attend la fin des lots (5 s au plus), puis libere le canal */
      long r = korin_call(NVG_OP_CTX_DESTROY, ctx->tl->handle, 0, 0, 0, NULL, 0, NULL, NULL, 0);
      if (r < 0)
         mesa_logw("nvk : Korin : NVG_OP_CTX_DESTROY refuse (%ld)", r);
      mtx_lock(&korin_mtx);
      tl_refresh(ctx->tl);
      ctx->tl->fence = NULL;   /* (la place sera reprise : plus lue d'ici) */
      if (ctx->tl->done < ctx->tl->submitted && !ctx->tl->lost)
         ctx->tl->lost = NVG_LOST_TIMEOUT << 16;   /* des lots jamais finis : leurs points ne viendront pas */
      u_cnd_monotonic_broadcast(&korin_cnd);
      mtx_unlock(&korin_mtx);
      for (uint32_t i = 0; i < KORIN_RING_SLOTS; i++)
         for (uint32_t k = 0; k < ctx->slot[i].n_acq; k++)
            tl_unref(ctx->slot[i].acq[k].tl);
      tl_unref(ctx->tl);
      nvkmd_korin_mem_free(&ctx->ring->base);
   }
   FREE(ctx);
}

static VkResult
nvkmd_korin_ctx_wait(struct nvkmd_ctx *_ctx, struct vk_object_base *log_obj, uint32_t wait_count,
                     const struct vk_sync_wait *waits)
{
   struct nvkmd_korin_ctx *ctx = nvkmd_korin_ctx(_ctx);
   /* a blanc, tout ce qui a ete soumis est fini : une attente sur une synchro deja soumise est vide (le
    * runtime de Vulkan attend lui-meme une synchro pas encore soumise, WAIT_PENDING) */
   if (korin_dry(_ctx->dev))
      return VK_SUCCESS;
   const uint64_t serial = nvkmd_korin_dev(_ctx->dev)->serial;
   for (uint32_t i = 0; i < wait_count; i++) {
      struct nvkmd_korin_sync *s = korin_sync(waits[i].sync);
      mtx_lock(&korin_mtx);
      sync_refresh(s);
      if (sync_reached(s, waits[i].wait_value)) {
         mtx_unlock(&korin_mtx);
         continue;
      }
      struct korin_point *p = sync_point_for(s, waits[i].wait_value);
      if (p == NULL) {
         /* pas de point : le signal viendra du processeur (le runtime n'en donne pas d'autre) ; attendre */
         mtx_unlock(&korin_mtx);
         ctx->cpu_waits++;
         VkResult r = korin_sync_wait_many(NULL, 1, &waits[i], 0, UINT64_MAX);
         if (r != VK_SUCCESS)
            return vk_errorf(log_obj, r, "nvgpu : attente d'une synchro");
         continue;
      }
      struct korin_tl *tl = tl_ref(p->tl);
      const uint64_t seq = p->seq;
      const uint32_t lost = tl->lost;
      mtx_unlock(&korin_mtx);
      VkResult r = VK_SUCCESS;
      if (lost) {
         r = vk_errorf(log_obj, VK_ERROR_DEVICE_LOST, "nvgpu : la synchro attendue vient d'un contexte perdu");
      } else if (tl == ctx->tl) {
         /* le meme canal : ses lots finissent dans l'ordre (la barriere attend l'inactivite du moteur) */
      } else if (!ctx->bind_only && svc.gpu_wait && tl->dev_serial == serial && tl->fence_va) {
         korin_acq_add(ctx, tl, seq);
      } else {
         ctx->cpu_waits++;
         r = tl_wait(tl, seq);
         if (r != VK_SUCCESS)
            r = vk_errorf(log_obj, r, "nvgpu : contexte perdu");
      }
      tl_unref(tl);
      if (r != VK_SUCCESS)
         return r;
   }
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
   if (korin_dry(_ctx->dev) || exec_count == 0)
      return VK_SUCCESS;
   if (ctx->bind_only)
      return vk_errorf(log_obj, VK_ERROR_UNKNOWN, "Korin : un lot sur le contexte BIND");

   const uint32_t n_acq_e = DIV_ROUND_UP(ctx->n_acq, 10);
   if (n_acq_e > KORIN_RING_SLOTS / 2)
      return vk_errorf(log_obj, VK_ERROR_OUT_OF_HOST_MEMORY, "Korin : trop d'attentes");
   const uint32_t max = n_acq_e + exec_count;
   struct nvg_exec *e = malloc(max * sizeof(*e));
   bool *inc = calloc(max, sizeof(*inc));
   if (e == NULL || inc == NULL) {
      free(e);
      free(inc);
      return vk_error(log_obj, VK_ERROR_OUT_OF_HOST_MEMORY);
   }
   int slots[KORIN_RING_SLOTS];
   uint32_t n = 0, ns = 0;
   VkResult r = korin_acq_entries(ctx, e, &n, slots, &ns);
   for (uint32_t i = 0; r == VK_SUCCESS && i < exec_count; i++) {
      assert((execs[i].addr % 4) == 0 && (execs[i].size_B % 4) == 0);
      assert(execs[i].size_B < (1u << 23));
      inc[n] = execs[i].incomplete;
      e[n++] = (struct nvg_exec) { execs[i].addr, execs[i].size_B,
                                   execs[i].no_prefetch ? NVG_PUSH_NO_PREFETCH : 0 };
   }
   uint64_t seq = 0;
   if (r == VK_SUCCESS)
      r = korin_send(ctx, log_obj, e, inc, n, &seq);
   for (uint32_t i = 0; i < ns; i++)
      ctx->slot[slots[i]].seq = r == VK_SUCCESS ? seq : 0;
   free(e);
   free(inc);
   return r;
}

static VkResult
nvkmd_korin_ctx_bind(struct nvkmd_ctx *_ctx, struct vk_object_base *log_obj, uint32_t bind_count,
                     const struct nvkmd_ctx_bind *binds)
{
   if (korin_dry(_ctx->dev)) {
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
   /* le service lie tout de suite (le TLB vide a la fin de chaque appel) : les attentes ont ete faites par le
    * processeur (ctx_wait), le signal suivant est donc juste */
   struct korin_binds b = { .dev = nvkmd_korin_dev(_ctx->dev)->handle };
   for (uint32_t i = 0; i < bind_count; i++) {
      VkResult r;
      if (binds[i].op == NVKMD_BIND_OP_BIND)
         r = korin_bind_mem(&b, log_obj, binds[i].va, binds[i].va_offset_B, nvkmd_korin_mem(binds[i].mem),
                            binds[i].mem_offset_B, binds[i].range_B);
      else
         r = korin_unbind(&b, log_obj, binds[i].va->addr + binds[i].va_offset_B, binds[i].range_B);
      if (r != VK_SUCCESS)
         return r;
   }
   return korin_binds_flush(&b, log_obj);
}

static VkResult
nvkmd_korin_ctx_signal(struct nvkmd_ctx *_ctx, struct vk_object_base *log_obj, uint32_t signal_count,
                       const struct vk_sync_signal *signals)
{
   struct nvkmd_korin_ctx *ctx = nvkmd_korin_ctx(_ctx);
   struct korin_tl *tl = NULL;
   uint64_t seq = 0;
   if (ctx->tl) {
      /* des attentes sans lot apres elles : un lot a elles, que le signal suive */
      VkResult r = korin_flush_acq(ctx, log_obj);
      if (r != VK_SUCCESS)
         return r;
      tl = ctx->tl;
   }
   mtx_lock(&korin_mtx);
   if (tl) {
      seq = tl->submitted;
      if (tl->lost) {
         mtx_unlock(&korin_mtx);
         return vk_errorf(log_obj, VK_ERROR_DEVICE_LOST, "nvgpu : contexte perdu (raison %#x)", tl->lost);
      }
   }
   VkResult result = VK_SUCCESS;
   for (uint32_t i = 0; i < signal_count; i++) {
      struct nvkmd_korin_sync *s = korin_sync(signals[i].sync);
      /* a blanc, le contexte BIND, ou un contexte deja a jour : le signal tout de suite */
      if (tl == NULL || tl_reached(tl, seq))
         korin_sync_set_locked(s, signals[i].signal_value);
      else if (!sync_add_point(s, signals[i].signal_value, tl, seq))
         result = vk_error(log_obj, VK_ERROR_OUT_OF_HOST_MEMORY);
   }
   u_cnd_monotonic_broadcast(&korin_cnd);
   mtx_unlock(&korin_mtx);
   return result;
}

static VkResult
nvkmd_korin_ctx_flush(struct nvkmd_ctx *ctx, struct vk_object_base *log_obj)
{
   /* chaque lot part a son exec ; les attentes en suspens partent avec le lot suivant (ou le signal) */
   return VK_SUCCESS;
}

static VkResult
nvkmd_korin_ctx_sync(struct nvkmd_ctx *_ctx, struct vk_object_base *log_obj)
{
   struct nvkmd_korin_ctx *ctx = nvkmd_korin_ctx(_ctx);
   if (ctx->tl == NULL)
      return VK_SUCCESS;
   VkResult r = korin_flush_acq(ctx, log_obj);
   if (r != VK_SUCCESS)
      return r;
   mtx_lock(&korin_mtx);
   const uint64_t seq = ctx->tl->submitted;
   mtx_unlock(&korin_mtx);
   if (tl_wait(ctx->tl, seq) != VK_SUCCESS)
      return vk_errorf(log_obj, VK_ERROR_DEVICE_LOST, "nvgpu : contexte perdu (raison %#x)", ctx->tl->lost);
   simple_mtx_lock(&gart_mutex);
   korin_gart_retry_dead();
   simple_mtx_unlock(&gart_mutex);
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
