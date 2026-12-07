/* korin_nodrm.c : un libdrm vide, pour NVK relie seul (build-nvk.sh). Le runtime de Vulkan de Mesa cite le DRM
 * (synchros drm_syncobj, enumeration par drmGetDevices2), mais NVK sur Korin n'en prend rien : son GPU vient de
 * nvkmd_korin (korin-nvk.patch), ses synchros sont celles de nvkmd_korin. Tout repond « pas de DRM » (ENODEV).
 * Avec anv dans le meme binaire (VkKit a deux GPU), c'est le faux libdrm d'Intel (libdrm-pc/korin_i915.c) qui
 * fournit ces fonctions : ce fichier n'y va pas. */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <armpi/syscall.h>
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

/* -------- la WSI de Vulkan sur la NVIDIA (tools/mesa/wsi/wsi_common_korin.c, 07/12/2026) ------------------------
 * Comme pour anv (korin_i915.c, partie KORIN_I915_VK) : la WSI fait copier par le GPU chaque image de la chaine
 * d'echange dans un tampon lineaire visible du processeur. Sur NVK, c'est une memoire de la GART de nvkmd_korin :
 * une tranche d'un tampon partage du noyau, projete a KBUF_VA_BASE + n x KBUF_SLOT. Elegant (qui compose avec
 * l'Intel) le projette et compose directement depuis lui : attache du tampon n a son decalage (la premiere fois, le
 * droit de le projeter : BUF_GRANT a Elegant, dont la reponse E_PERM donne le pid). */
#define KBUF_VA_BASE		0x6800000000ul	/* (comme nvkmd_korin.c et korin_i915.c) */
#define KBUF_SLOT		(64ul << 20)
#define KSYS_BUF_GRANT		0x02
#define KSYS_WS_CALL		0x51
#define WS_OP_SURFACE_ATTACH	25
#define WS_OP_SURFACE_DAMAGE	26
#define WS_SF_NOREDRAW		256
#define KE_PERM			(-1)

static long ksys2 (long n, long a, long b) { return armpi_syscall (n, a, b, 0, 0, 0, 0); }

static long ws_call_attach (long window, long buf, int x, int y, int w, int h, unsigned pitch, long off)
{
	long msg[64];
	for (int i = 0; i < 2; i++) {
		memset (msg, 0, sizeof msg);
		msg[0] = WS_OP_SURFACE_ATTACH;
		msg[1] = window;
		msg[2] = buf;
		msg[3] = (long) x | (long) y << 32;
		msg[4] = (long) w | (long) h << 32;
		((uint32_t *) msg)[10] = 16;		/* longueur des donnees */
		((uint32_t *) msg)[12] = WS_SF_NOREDRAW;	/* WS_SF_XRGB8888 : B, G, R, X en memoire */
		((uint32_t *) msg)[13] = pitch;
		msg[7] = off;
		long r = ksys2 (KSYS_WS_CALL, (long) msg, 0);
		if (r != KE_PERM || buf < 0)
			return r;
		ksys2 (KSYS_BUF_GRANT, buf, msg[1]);	/* la reponse donne le pid d'Elegant */
	}
	return KE_PERM;
}

__attribute__ ((visibility ("default"))) int korin_wsi_present (long window, int x, int y, int w, int h,
								 const void *va, unsigned pitch)
{
	const uintptr_t a = (uintptr_t) va;
	if (a < KBUF_VA_BASE || a >= KBUF_VA_BASE + 4096ul * KBUF_SLOT) {
		if (getenv ("NVK_KORIN_TRACE"))
			fprintf (stderr, "nvk : Korin : image de la chaine d'echange hors des tampons partages (%p)\n", va);
		return -1;
	}
	const long buf = (long) ((a - KBUF_VA_BASE) / KBUF_SLOT), off = (long) ((a - KBUF_VA_BASE) % KBUF_SLOT);
	long r = ws_call_attach (window, buf, x, y, w, h, pitch, off);
	if (r >= 0) {
		long msg[64];
		memset (msg, 0, sizeof msg);
		msg[0] = WS_OP_SURFACE_DAMAGE;
		msg[1] = window;
		r = ksys2 (KSYS_WS_CALL, (long) msg, 0);
	}
	if (r < 0 && getenv ("NVK_KORIN_TRACE"))
		fprintf (stderr, "nvk : Korin : fenetre %ld : attache refusee (%ld)\n", window, r);
	return r < 0 ? -1 : 0;
}

__attribute__ ((visibility ("default"))) void korin_wsi_detach (long window)
{
	ws_call_attach (window, -1, 0, 0, 0, 0, 0, 0);
}
