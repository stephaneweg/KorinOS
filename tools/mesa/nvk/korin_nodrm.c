/* korin_nodrm.c : un libdrm vide, pour NVK relie seul (build-nvk.sh). Le runtime de Vulkan de Mesa cite le DRM
 * (synchros drm_syncobj, enumeration par drmGetDevices2), mais NVK sur Korin n'en prend rien : son GPU vient de
 * nvkmd_korin (korin-nvk.patch), ses synchros sont celles de nvkmd_korin. Tout repond « pas de DRM » (ENODEV).
 * Avec anv dans le meme binaire (VkKit a deux GPU), c'est le faux libdrm d'Intel (libdrm-pc/korin_i915.c) qui
 * fournit ces fonctions : ce fichier n'y va pas. */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include "xf86drm.h"

static int nodrm (void) { errno = ENODEV; return -ENODEV; }

int drmIoctl (int fd, unsigned long request, void *arg) { return nodrm (); }
drmVersionPtr drmGetVersion (int fd) { errno = ENODEV; return NULL; }
void drmFreeVersion (drmVersionPtr v) { }
int drmGetDevice2 (int fd, uint32_t flags, drmDevicePtr *device) { return nodrm (); }
int drmGetDevice (int fd, drmDevicePtr *device) { return nodrm (); }
void drmFreeDevice (drmDevicePtr *device) { }
int drmGetDevices2 (uint32_t flags, drmDevicePtr devices[], int max_devices) { return 0; }
void drmFreeDevices (drmDevicePtr devices[], int count) { }
int drmDevicesEqual (drmDevicePtr a, drmDevicePtr b) { return 0; }
int drmGetCap (int fd, uint64_t capability, uint64_t *value) { return nodrm (); }
int drmPrimeFDToHandle (int fd, int prime_fd, uint32_t *handle) { return nodrm (); }
int drmPrimeHandleToFD (int fd, uint32_t handle, uint32_t flags, int *prime_fd) { return nodrm (); }
int drmSyncobjCreate (int fd, uint32_t flags, uint32_t *handle) { return nodrm (); }
int drmSyncobjDestroy (int fd, uint32_t handle) { return nodrm (); }
int drmSyncobjWait (int fd, uint32_t *handles, unsigned count, int64_t timeout_nsec, unsigned flags,
		    uint32_t *first_signaled) { return nodrm (); }
int drmSyncobjImportSyncFile (int fd, uint32_t handle, int sync_file_fd) { return nodrm (); }
int drmSyncobjExportSyncFile (int fd, uint32_t handle, int *sync_file_fd) { return nodrm (); }
int drmSyncobjFDToHandle (int fd, int obj_fd, uint32_t *handle) { return nodrm (); }
int drmSyncobjHandleToFD (int fd, uint32_t handle, int *obj_fd) { return nodrm (); }
int drmSyncobjReset (int fd, const uint32_t *handles, uint32_t count) { return nodrm (); }
int drmSyncobjSignal (int fd, const uint32_t *handles, uint32_t count) { return nodrm (); }
int drmSyncobjTimelineSignal (int fd, const uint32_t *handles, uint64_t *points, uint32_t count) { return nodrm (); }
int drmSyncobjTimelineWait (int fd, uint32_t *handles, uint64_t *points, unsigned count, int64_t timeout,
			    unsigned flags, uint32_t *first) { return nodrm (); }
int drmSyncobjQuery2 (int fd, uint32_t *handles, uint64_t *points, uint32_t count, uint32_t flags) { return nodrm (); }
int drmSyncobjTransfer (int fd, uint32_t dst, uint64_t dst_point, uint32_t src, uint64_t src_point, uint32_t flags)
{
	return nodrm ();
}
