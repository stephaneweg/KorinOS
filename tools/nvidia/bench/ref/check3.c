#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#define BIT(n) (1u << (n))
#define BIT_ULL(n) (1ull << (n))
#include "/tmp/claude-0/-home-user-KorinOS/125fdb0a-0575-5fb8-ace6-cbb84d0128bf/scratchpad/linux/drivers/gpu/drm/nouveau/include/nvhw/drf.h"
#include "/tmp/claude-0/-home-user-KorinOS/125fdb0a-0575-5fb8-ace6-cbb84d0128bf/scratchpad/linux/drivers/gpu/drm/nouveau/nvkm/subdev/gsp/rm/r535/nvrm/fifo.h"
#include "/tmp/claude-0/-home-user-KorinOS/125fdb0a-0575-5fb8-ace6-cbb84d0128bf/scratchpad/linux/drivers/gpu/drm/nouveau/nvkm/subdev/gsp/rm/r535/nvrm/vmm.h"
/* r535_chan_alloc, recopié tel quel (priv = true, runq = 0) */
static u32 flags_for(int chid, int runq, bool priv) {
	const int userd_p = chid / 8, userd_i = chid % 8; u32 f;
	f  = NVDEF(NVOS04, FLAGS, CHANNEL_TYPE, PHYSICAL);
	f |= NVDEF(NVOS04, FLAGS, VPR, FALSE);
	f |= NVDEF(NVOS04, FLAGS, CHANNEL_SKIP_MAP_REFCOUNTING, FALSE);
	f |= NVVAL(NVOS04, FLAGS, GROUP_CHANNEL_RUNQUEUE, runq);
	if (!priv) f |= NVDEF(NVOS04, FLAGS, PRIVILEGED_CHANNEL, FALSE); else f |= NVDEF(NVOS04, FLAGS, PRIVILEGED_CHANNEL, TRUE);
	f |= NVDEF(NVOS04, FLAGS, DELAY_CHANNEL_SCHEDULING, FALSE);
	f |= NVDEF(NVOS04, FLAGS, CHANNEL_DENY_PHYSICAL_MODE_CE, FALSE);
	f |= NVVAL(NVOS04, FLAGS, CHANNEL_USERD_INDEX_VALUE, userd_i);
	f |= NVDEF(NVOS04, FLAGS, CHANNEL_USERD_INDEX_FIXED, FALSE);
	f |= NVVAL(NVOS04, FLAGS, CHANNEL_USERD_INDEX_PAGE_VALUE, userd_p);
	f |= NVDEF(NVOS04, FLAGS, CHANNEL_USERD_INDEX_PAGE_FIXED, TRUE);
	f |= NVDEF(NVOS04, FLAGS, CHANNEL_DENY_AUTH_LEVEL_PRIV, FALSE);
	f |= NVDEF(NVOS04, FLAGS, CHANNEL_SKIP_SCRUBBER, FALSE);
	f |= NVDEF(NVOS04, FLAGS, CHANNEL_CLIENT_MAP_FIFO, FALSE);
	f |= NVDEF(NVOS04, FLAGS, SET_EVICT_LAST_CE_PREFETCH_CHANNEL, FALSE);
	f |= NVDEF(NVOS04, FLAGS, CHANNEL_VGPU_PLUGIN_CONTEXT, FALSE);
	f |= NVDEF(NVOS04, FLAGS, CHANNEL_PBDMA_ACQUIRE_TIMEOUT, FALSE);
	f |= NVDEF(NVOS04, FLAGS, GROUP_CHANNEL_THREAD, DEFAULT);
	f |= NVDEF(NVOS04, FLAGS, MAP_CHANNEL, FALSE);
	f |= NVDEF(NVOS04, FLAGS, SKIP_CTXBUFFER_ALLOC, FALSE);
	return f;
}
int main(void) {
	u32 i = NVDEF(NV_KERNELCHANNEL, ALLOC_INTERNALFLAGS, PRIVILEGE, ADMIN);
	i |= NVDEF(NV_KERNELCHANNEL, ALLOC_INTERNALFLAGS, ERROR_NOTIFIER_TYPE, NONE);
	i |= NVDEF(NV_KERNELCHANNEL, ALLOC_INTERNALFLAGS, ECC_ERROR_NOTIFIER_TYPE, NONE);
	printf("internalFlags %#x\n", i);
	for (int c = 0; c < 20; c += 3) printf("flags chid %d : %#010x\n", c, flags_for(c, 0, true));
	printf("vaspace external flag %#x, set_pd vidmem %#x syscoh %#x\n", NV_VASPACE_ALLOCATION_FLAGS_IS_EXTERNALLY_OWNED,
	       NVDEF(NV0080_CTRL_DMA_SET_PAGE_DIRECTORY, FLAGS, APERTURE, VIDMEM), NVDEF(NV0080_CTRL_DMA_SET_PAGE_DIRECTORY, FLAGS, APERTURE, SYSMEM_COH));
	return 0;
}
