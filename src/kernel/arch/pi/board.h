/* Carte : Raspberry Pi 4 (BCM2711) ou, avec -DBOARD_PI5, Raspberry Pi 5
 * (BCM2712 + RP1) ; les mêmes valeurs que arch/pi4/board.inc et
 * arch/pi5/board.inc du noyau asm (retiré le 19/12/2026). Le Pi 5 n'est essayé ni sous QEMU ni sur
 * le matériel (docs/PI5.md). */
#ifndef KORIN_PI_BOARD_H
#define KORIN_PI_BOARD_H

#ifndef BOARD_PI5
#define BOARD_NAME "Raspberry Pi 4"
#define PERI_BASE 0xFE000000ULL
#define UART0_BASE (PERI_BASE + 0x201000)
#define GPIO_BASE (PERI_BASE + 0x200000)
#define MBOX_BASE (PERI_BASE + 0xB880)
#define PM_BASE (PERI_BASE + 0x100000) /* chien de garde : redémarrage */
#define RNG200_BASE (PERI_BASE + 0x104000)
#define GICD_BASE 0xFF841000ULL
#define GICC_BASE 0xFF842000ULL
#define IRQ_MAX 256
#define IRQ_SD 158 /* EMMC2 (QEMU : Arasan) */
#define PIXEL_ALPHA 0
/* périphériques mappés par le noyau (attributs Device) */
#define DEVICE_RANGES {0xFC000000ULL, 0x100000000ULL}, {0x600000000ULL, 0x640000000ULL}
/* zones que DEV_MAP permet aux services (jamais la RAM ni le GIC) */
#define DEV_ZONES {0xFC000000ULL, 0xFF800000ULL}, {0x600000000ULL, 0x640000000ULL}
#else
#define BOARD_NAME "Raspberry Pi 5"
#define PERI_BASE 0x107C000000ULL
#define UART0_BASE (PERI_BASE + 0x1001000)
#define MBOX_BASE (PERI_BASE + 0x13880)
#define PM_BASE (PERI_BASE + 0x1200000)
#define RNG200_BASE (PERI_BASE + 0x1208000)
#define GICD_BASE (PERI_BASE + 0x3FF9000)
#define GICC_BASE (PERI_BASE + 0x3FFA000)
#define IRQ_MAX 512
#define IRQ_SD (32 + 273) /* mmc@fff000 : SPI 273 */
#define PIXEL_ALPHA 0xFF000000u
#define DEVICE_RANGES {0x1000000000ULL, 0x1080000000ULL}, {0x1F00000000ULL, 0x1F00400000ULL}
#define DEV_ZONES {0x1000000000ULL, 0x107FF00000ULL}, {0x1F00000000ULL, 0x1F00400000ULL}
#endif

#define GPU_BUS_ALIAS 0xC0000000u /* adresses vues par le VideoCore */
#define MOD_BASE 0x02000000ULL    /* modules de démarrage (initramfs de config.txt) */
#define MEM_LOW_LIMIT 0x40000000ULL /* sous 1 Go : DMA 30 bits, VideoCore */

#endif
