/* usbd.h : le service USB en C (usbd.c, cœur commun), son contrôleur xHCI
 * (xhci.c, commun au Pi et au PC) et la couche propre à chaque machine
 * (plat_x86_64.c : pcid, MSI-X ; plat_aarch64.c : pont PCIe du Pi 4, RP1 du
 * Pi 5). Le protocole avec les pilotes de classe est celui de l'asm
 * (src/inc/usb.inc, docs/USB.md) ; voir docs/etude/PC-PILOTES.md. */
#ifndef KORIN_USBD_H
#define KORIN_USBD_H

#include "korinrt.h"

/* ---- protocole du service « usb » (src/inc/usb.inc) */
#define USB_OP_DESCRIPTORS 1
#define USB_OP_CONTROL 2
#define USB_OP_INTR_OPEN 3
#define USB_OP_INTR_READ 4
#define USB_OP_BULK_BUFFER 5
#define USB_OP_BULK 6
#define USB_OP_BULK_NB 7
#define USB_OP_ISO_OPEN 8
#define USB_OP_ISO_CLOSE 9
/* un contrôleur de plus (PC) : un second usbd, lancé par hwmanager pour un autre
 * xHCI, trouve le service « usb » pris et passe sa fonction PCIe (texte
 * « SSSS:BB:DD.F » dans les données) au premier -> 0, E_EXIST (déjà servi) */
#define USB_OP_ADD_CONTROLLER 10

#define HW_OP_USB 1
#define HW_OP_USB_REMOVED 2

#define USB_FS 0
#define USB_LS 1
#define USB_HS 2
#define USB_SS 3

#define USB_DT_INTERFACE 4
#define CFG_MAX 464 /* descripteur de configuration gardé (comme l'asm) */
#define BULK_MAX 65536

#define E_IO -5
#define E_BUSY -16
#define E_NODEV -19
#define E_TIMEDOUT -110

#define SVC_OP_SIGNAL 0xFFFD
#define SVC_OP_END 0xFFFF
#define SVF_ENDS 1

/* ---- usbd.c, pour le contrôleur */
void say(const char *fmt, ...);
/* un périphérique configuré (handle : contrôleur << 8 | slot, de xhci.c) : chaque interface est annoncée
 * à hwmanager -> numéro usbd (1..), < 0 si la table est pleine */
long usbd_attach(long handle, const uint8_t *dev_desc, const uint8_t *cfg, unsigned cfg_len, int speed);
/* retiré (le contrôleur a déjà rendu ses ressources) */
void usbd_detach(long dev);

/* ---- xhci.c */
#define XH_HC_MAX 4                    /* contrôleurs dans un usbd */
int xh_add(const char *arg);           /* -> numéro du contrôleur, < 0 erreur (E_EXIST : déjà servi) */
void xh_poll(int irq);                 /* événements de tous ; ports toutes les XH_SCAN_MS */
long xh_irq_line(int hc);              /* ligne liée (canal du service, bit 1), -1 : sondage */
int xh_polling(void);                  /* un contrôleur au moins est sondé */
void xh_no_irq(int hc);                /* IRQ_BIND refusé : ce contrôleur est sondé */
/* dev : poignée d'un périphérique (usbd_attach) ; pipe : de xh_intr_open */
long xh_control(long dev, uint64_t setup, void *data, unsigned len);
long xh_intr_open(long dev, unsigned ep, unsigned mps, unsigned interval_ms);
long xh_intr_read(long pipe, const uint8_t **data); /* > 0 octets, 0 rien encore, < 0 erreur */
void xh_intr_close(long pipe);
long xh_bulk(long dev, unsigned ep, unsigned mps, void *data, unsigned len);
long xh_bulk_nb(long dev, unsigned ep, unsigned mps, void *data, unsigned len);
void xh_bulk_nb_stop(long dev);
long xh_bulk_reset(long dev, unsigned ep);
/* isochrone (iso.c) : idx = numéro du tuyau d'iso.c */
#define XH_ISO_MAX 4
long xh_iso_open(long dev, unsigned ep, unsigned mps, int idx); /* extrémité configurée -> 0, < 0 */
uint8_t *xh_iso_buf(long dev, int idx, unsigned k);             /* case k (0..15) : 1 Ko */
uint64_t xh_iso_push(long dev, int idx, unsigned k, unsigned len); /* -> adresse du TRB, 0 */
void xh_iso_bell(long dev, int idx);
void xh_iso_close(long dev, int idx);

/* ---- dwc2_aarch64.c (port USB-C du Pi 4, le seul contrôleur de QEMU raspi4b) : ses poignées de
 * périphérique et de tuyau portent DW_HANDLE (jamais celles du xHCI) ; mêmes conventions que xh_* */
#define DW_HANDLE (1L << 40)
int dw_init(void);  /* -> 0 prêt, < 0 absent */
int dw_present(void);
void dw_poll(void); /* branchements et retraits (toutes les 200 ms au plus) */
long dw_control(long dev, uint64_t setup, void *data, unsigned len);
long dw_intr_open(long dev, unsigned ep, unsigned mps, unsigned interval_ms);
long dw_intr_read(long pipe, const uint8_t **data);
void dw_intr_close(long pipe);
long dw_bulk(long dev, unsigned ep, unsigned mps, void *data, unsigned len);
long dw_bulk_nb(long dev, unsigned ep, unsigned mps, void *data, unsigned len);
void dw_bulk_nb_stop(long dev);
long dw_bulk_reset(long dev, unsigned ep);
/* pour l'isochrone d'iso.c (canaux 3 OUT et 4 IN, tenus par son thread) */
#define DW_ISO_OUT 3
#define DW_ISO_IN 4
volatile uint32_t *dw_chan(unsigned n); /* HCCHAR du canal n ; [1] HCSPLT, [2] HCINT, [3] HCINTMSK, [4] HCTSIZ, [5] HCDMA */
int dw_xfer_ok(uint32_t hcint);
uint32_t dw_iso_hcchar(long dev, unsigned ep, unsigned mps, int in); /* sans CHENA, trame suivante */
#define DW_BUS 0xC0000000u /* adresse vue du DWC2 = physique | DW_BUS */

/* ---- iso.c (usbd) */
/* fin d'un TRB du tuyau idx (trb : son adresse vue du contrôleur ; code 0 : anneau
 * vide, pas une fin), octets non transférés */
void usbd_iso_event(int idx, uint64_t trb, unsigned code, unsigned left);
long iso_open(int pid, long dev, long handle, unsigned ep, unsigned mps, uint64_t rate, long *buf);
long iso_close(int pid, long pipe);
void iso_close_pid(int pid);
void iso_close_dev(long dev);
void iso_service(void); /* chaque tour de la boucle : ISO_XQ TRB en file par tuyau */

/* ---- couche de la machine (plat_<arch>.c) */
struct xh_plat {
	volatile uint8_t *regs; /* BAR du xHCI, mappée */
	uint64_t regs_size;
	uint64_t dma_offset;    /* adresse vue du contrôleur = physique + dma_offset */
	uint64_t dma_limit;     /* fin de la fenêtre DMA vue du contrôleur (0 : aucune) */
	const char *name;
	void *priv;             /* à la couche de la machine (PC : la fonction PCIe) */
	/* interruptions : pci_irq_setup ; -1 : sondage (Pi) */
	long (*irq_setup)(struct xh_plat *p);
};
int plat_xhci_init(const char *arg, struct xh_plat *p);
void plat_udelay(unsigned us);

/* barrières : DMA cohérent et stores ordonnés sur x86 ; mémoire non cachée
 * et barrières explicites sur le Pi (comme l'asm : dmb oshst, dsb sy) */
#if defined(__aarch64__)
#define dma_wmb() __asm__ volatile("dmb oshst" ::: "memory")
#define dma_rmb() __asm__ volatile("dmb oshld" ::: "memory")
#define dma_mb() __asm__ volatile("dsb sy" ::: "memory")
#else
#define dma_wmb() __asm__ volatile("" ::: "memory")
#define dma_rmb() __asm__ volatile("" ::: "memory")
#define dma_mb() __asm__ volatile("mfence" ::: "memory")
#endif

#endif
