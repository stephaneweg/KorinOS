/*
 * vmconfig.h -- Machines virtuelles (vmmanager) : la configuration d'une machine (vm.ini) et la ligne de commande
 * de QEMU qui la lance. Du C ordinaire, sans kit : il se construit et s'essaie seul, sur Korin comme sur l'hôte
 * (cc -DVMCONFIG_TEST vmconfig.c -o vmconfig_test && ./vmconfig_test).
 *
 * vm.ini : une ligne « clé = valeur » par réglage, « # » en tête de ligne commente. Les clés :
 *   name, os (linux | windows | other | korin | dos | win9x), machine (q35 | pc), firmware (bios | uefi), memory_mb, cpus, cores, disk (chemin, relatif au
 *   dossier de la machine ou absolu ; vide : aucun), disk_size_gb, disk_bus (virtio | sata | nvme), iso (vide : aucune), floppy (0 | 1 : un lecteur A:), floppy_image (la disquette, vide : aucune), floppy_ro (0 | 1),
 *   net (none | nat), nic (virtio | e1000 | rtl8139 | usb-net | ne2k_pci | ne2k_isa | pcnet), sound (none | hda | ac97 | sb16), display (std | virtio | cirrus),
 *   tablet (0 | 1), accel (hw | tcg), created (AAAA-MM-JJ HH:MM).
 * Une clé inconnue est gardée telle quelle et réécrite (un réglage d'une version plus récente n'est pas perdu).
 */
#ifndef VMCONFIG_H
#define VMCONFIG_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* là où le paquet qemu installe QEMU */
#define VM_QEMU_DIR	"/apps/qemu"
#define VM_QEMU_SYSTEM	VM_QEMU_DIR "/bin/qemu-system-x86_64"
#define VM_QEMU_IMG	VM_QEMU_DIR "/bin/qemu-img"
#define VM_QEMU_SHARE	VM_QEMU_DIR "/share/qemu"
#define VM_UEFI_CODE	"edk2-x86_64-code.fd"
#define VM_UEFI_VARS	"edk2-i386-vars.fd"
#define VM_EFIVARS	"efivars.fd"		/* dans le dossier de la machine : la copie de VM_UEFI_VARS */
#define VM_INI		"vm.ini"
#define VM_LOG		"qemu.log"
#define VM_QMP_BASE	47000			/* le port QMP de la machine n : VM_QMP_BASE + n */

#define VM_NAME_MAX	64
#define VM_PATH_MAX	256
#define VM_EXTRA_MAX	16

enum vm_os { VM_OS_LINUX, VM_OS_WINDOWS, VM_OS_OTHER, VM_OS_KORIN, VM_OS_DOS, VM_OS_WIN9X, VM_OS_N };
enum vm_bus { VM_BUS_VIRTIO, VM_BUS_SATA, VM_BUS_NVME };
enum vm_nic { VM_NIC_VIRTIO, VM_NIC_E1000, VM_NIC_RTL8139, VM_NIC_USB, VM_NIC_NE2K_PCI, VM_NIC_NE2K_ISA, VM_NIC_PCNET,
	      VM_NIC_N };
enum vm_sound { VM_SND_NONE, VM_SND_HDA, VM_SND_AC97, VM_SND_SB16, VM_SND_N };
enum vm_display { VM_DISP_STD, VM_DISP_VIRTIO, VM_DISP_CIRRUS, VM_DISP_N };
enum vm_machine { VM_MACH_Q35, VM_MACH_PC };
#define VM_FLOPPY_DEV	"floppy0"	/* le lecteur A : son nom pour QMP (-drive if=floppy,index=0) */
#define VM_KORIN_LOG	"korin-debug.log"	/* le journal du noyau d'une machine Korin OS (port 0xE9 : -debugcon) */

struct vm_config
{
	char name[VM_NAME_MAX];
	int os;				/* VM_OS_* */
	int machine;			/* VM_MACH_* : q35 (PCIe, AHCI), pc (i440fx : les systèmes anciens) */
	int uefi;			/* 0 : BIOS (SeaBIOS), 1 : UEFI (OVMF / edk2) */
	int memory_mb;
	int cpus;			/* processeurs virtuels (sockets) */
	int cores;			/* cœurs par processeur */
	char disk[VM_PATH_MAX];		/* le disque dur virtuel (vide : aucun) */
	int disk_size_gb;		/* sa taille (celle de la création ; qemu-img info la donne au juste) */
	int disk_bus;			/* VM_BUS_* : virtio-blk, SATA (AHCI du q35 : Windows sans pilote virtio), NVMe (Korin) */
	char iso[VM_PATH_MAX];		/* l'image du DVD (vide : lecteur vide) */
	int floppy;			/* 1 : un lecteur de disquette (A:), même vide */
	char floppy_image[VM_PATH_MAX];	/* la disquette qui y est (la dernière mise ; vide : aucune) */
	int floppy_ro;			/* 1 : disquette protégée en écriture */
	int net;			/* 0 : aucun, 1 : NAT (QEMU user, slirp) */
	int nic;			/* VM_NIC_* : virtio-net, e1000, rtl8139, usb-net (Korin : sur le xHCI), ne2k_pci,
					   ne2k_isa, pcnet */
	int sound;			/* VM_SND_* : aucun, Intel HDA, AC97, Sound Blaster 16 (et AdLib) */
	int display;			/* VM_DISP_* : std (VGA), virtio-vga, cirrus */
	int tablet;			/* tablette USB (pointeur absolu) */
	int accel_hw;			/* 1 : matérielle (hyperviseur Korin, repli logiciel), 0 : logicielle (TCG) */
	char created[24];
	/* les clés que ce module ne connaît pas, gardées */
	int nextra;
	char extra[VM_EXTRA_MAX][2][128];
};

/* les noms des valeurs dans vm.ini, dans l'ordre des énumérations */
extern const char *const vm_os_keys[VM_OS_N];		/* linux windows other korin dos win9x */
extern const char *const vm_bus_keys[3];		/* virtio sata nvme */
extern const char *const vm_nic_keys[VM_NIC_N];		/* virtio e1000 rtl8139 usb-net ne2k_pci ne2k_isa pcnet */
extern const char *const vm_nic_devices[VM_NIC_N];	/* virtio-net-pci e1000 rtl8139 usb-net ne2k_pci ne2k_isa pcnet */
extern const char *const vm_sound_keys[VM_SND_N];	/* none hda ac97 sb16 */
extern const char *const vm_display_keys[VM_DISP_N];	/* std virtio cirrus */

/* le nom QMP du lecteur de DVD : « ide2-cd0 » sur q35 (AHCI), « ide1-cd0 » sur pc (le maître du second IDE) */
const char *vm_cd_device (const struct vm_config *c);

/* les préréglages d'un type de système (garde le nom) */
void vm_config_preset (struct vm_config *c, int os);
/* une configuration neuve : le préréglage de os, le nom donné */
void vm_config_init (struct vm_config *c, const char *name, int os);
/* -> 0 ; -1 : fichier illisible (c garde les préréglages de « Autre ») */
int vm_config_load (struct vm_config *c, const char *path);
/* -> 0 ; -1 : écriture refusée (écrit à côté puis renommé : un vm.ini n'est jamais à moitié écrit) */
int vm_config_save (const struct vm_config *c, const char *path);
/* le texte de vm.ini (pour l'enregistrer ou l'essayer) -> octets (sans le NUL), -1 : trop petit */
int vm_config_format (const struct vm_config *c, char *out, size_t cap);
/* bornes sûres (mémoire, processeurs...) ; host_mb, host_cores : ceux de l'hôte (0 : sans borne) */
void vm_config_clamp (struct vm_config *c, int host_mb, int host_cores);

/* un chemin de vm.ini rendu absolu : relatif au dossier dir ; « HOME:/x » -> $HOME/x */
void vm_resolve (const char *dir, const char *p, char *out, size_t cap);
/* « qcow2 », « raw », « vmdk », « vdi », « vhdx », « vpc » d'après l'extension */
const char *vm_disk_format (const char *path);

/* ce que demande le lancement, en plus de la configuration */
struct vm_launch
{
	const char *qemu;		/* l'exécutable (0 : VM_QEMU_SYSTEM) */
	const char *share;		/* les micrologiciels (0 : VM_QEMU_SHARE) */
	const char *display;		/* -display (0 : « korin,show=off » : sans fenêtre au départ ; SIGUSR2 la montre) */
	const char *audiodev;		/* le pilote de -audiodev (0 : « korin ») */
	int qmp_port;			/* 0 : pas de -qmp */
	int hv;				/* 1 : l'hyperviseur de Korin est prêt (sinon « matérielle » devient -accel tcg) */
};

/* la ligne de commande de QEMU, mot par mot : argv[0..argc-1], argv[argc] = 0 ; les mots vivent dans buf
 * -> argc ; -1 : buf ou argv trop petits */
int vm_build_argv (const struct vm_config *c, const char *dir, const struct vm_launch *l,
		   char *buf, size_t cap, char **argv, int maxargs);
/* la même, en une ligne lisible (les mots qui ont des espaces entre guillemets) -> octets */
int vm_argv_text (char *const *argv, char *out, size_t cap);

/* un nom de machine permis (un nom de dossier : ni « / », ni « : », ni rien de vide ; 1 à 63 octets) -> 1 */
int vm_name_ok (const char *name);

#ifdef __cplusplus
}
#endif

#endif
