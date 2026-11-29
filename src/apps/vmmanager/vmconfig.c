/*
 * vmconfig.c -- Machines virtuelles : vm.ini et la ligne de commande de QEMU (vmconfig.h). Sans kit, sans rien de
 * propre à Korin : l'essai se construit sur l'hôte (cc -DVMCONFIG_TEST vmconfig.c -o vmconfig_test).
 */
#include "vmconfig.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

const char *const vm_os_keys[VM_OS_N] = { "linux", "windows", "other", "korin", "dos", "win9x" };
const char *const vm_bus_keys[3] = { "virtio", "sata", "nvme" };
const char *const vm_nic_keys[VM_NIC_N] = { "virtio", "e1000", "rtl8139", "usb-net", "ne2k_pci", "ne2k_isa", "pcnet" };
const char *const vm_nic_devices[VM_NIC_N] = { "virtio-net-pci", "e1000", "rtl8139", "usb-net,bus=xhci.0", "ne2k_pci", "ne2k_isa",
					       "pcnet" };
const char *const vm_sound_keys[VM_SND_N] = { "none", "hda", "ac97", "sb16" };
const char *const vm_display_keys[VM_DISP_N] = { "std", "virtio", "cirrus" };

const char *vm_cd_device (const struct vm_config *c)
{
	return c->machine == VM_MACH_PC ? "ide1-cd0" : "ide2-cd0";
}

static void scpy (char *d, const char *s, size_t cap)
{
	size_t i = 0;
	if (!cap)
		return;
	for (; s && s[i] && i < cap - 1; i++)
		d[i] = s[i];
	d[i] = 0;
}

static int key_index (const char *const *keys, int n, const char *v, int def)
{
	for (int i = 0; i < n; i++)
		if (!strcmp (keys[i], v))
			return i;
	return def;
}

/* ---- préréglages ---------------------------------------------------------------------------------------------- */

void vm_config_preset (struct vm_config *c, int os)
{
	c->os = os;
	c->tablet = 1;
	c->accel_hw = 1;
	c->net = 1;
	c->machine = VM_MACH_Q35;
	c->floppy = 0;
	switch (os)
	{
	case VM_OS_DOS:			/* DOS, Windows 3.x : le PC d'alors (i440fx, BIOS, IDE), Sound Blaster 16, NE2000 ISA,
					   Cirrus Logic, un lecteur de disquette ; pas d'USB */
		c->machine = VM_MACH_PC; c->uefi = 0; c->memory_mb = 32; c->cpus = 1; c->cores = 1;
		c->disk_size_gb = 1; c->disk_bus = VM_BUS_SATA; c->nic = VM_NIC_NE2K_ISA; c->sound = VM_SND_SB16;
		c->display = VM_DISP_CIRRUS; c->tablet = 0; c->floppy = 1;
		break;
	case VM_OS_WIN9X:		/* Windows 95 / 98 : i440fx, IDE, Sound Blaster 16, PCnet (le pilote est dans Windows), Cirrus */
		c->machine = VM_MACH_PC; c->uefi = 0; c->memory_mb = 128; c->cpus = 1; c->cores = 1;
		c->disk_size_gb = 2; c->disk_bus = VM_BUS_SATA; c->nic = VM_NIC_PCNET; c->sound = VM_SND_SB16;
		c->display = VM_DISP_CIRRUS; c->tablet = 0; c->floppy = 1;
		break;
	case VM_OS_WINDOWS:		/* Windows 10 / 11 : UEFI, 4 Go, SATA et e1000 (sans pilotes virtio) */
		c->uefi = 1; c->memory_mb = 4096; c->cpus = 1; c->cores = 2;
		c->disk_size_gb = 64; c->disk_bus = VM_BUS_SATA; c->nic = VM_NIC_E1000; c->sound = 1; c->display = 0;
		break;
	case VM_OS_LINUX:		/* une distribution récente : tout en virtio */
		c->uefi = 0; c->memory_mb = 2048; c->cpus = 1; c->cores = 2;
		c->disk_size_gb = 20; c->disk_bus = VM_BUS_VIRTIO; c->nic = VM_NIC_VIRTIO; c->sound = 1; c->display = 1;
		break;
	case VM_OS_KORIN:		/* Korin OS : ce que Korin PC pilote (NVMe, usb-net sur le xHCI, HDA, GOP d'UEFI) */
		c->uefi = 1; c->memory_mb = 2048; c->cpus = 1; c->cores = 2;
		c->disk_size_gb = 0; c->disk_bus = VM_BUS_NVME; c->nic = VM_NIC_USB; c->sound = 1; c->display = 0;
		break;
	default:			/* un autre système (DOS, BSD, un essai) : du matériel que tout le monde connaît */
		c->os = VM_OS_OTHER;
		c->uefi = 0; c->memory_mb = 1024; c->cpus = 1; c->cores = 1;
		c->disk_size_gb = 16; c->disk_bus = VM_BUS_SATA; c->nic = VM_NIC_E1000; c->sound = 2; c->display = 0;
		break;
	}
}

void vm_config_init (struct vm_config *c, const char *name, int os)
{
	memset (c, 0, sizeof *c);
	scpy (c->name, name, sizeof c->name);
	vm_config_preset (c, os);
	time_t t = time (0);
	struct tm *tm = gmtime (&t);		/* (le fuseau de Korin est UTC) */
	if (tm)
		strftime (c->created, sizeof c->created, "%Y-%m-%d %H:%M", tm);
}

void vm_config_clamp (struct vm_config *c, int host_mb, int host_cores)
{
	if (c->memory_mb < 16) c->memory_mb = 16;
	if (host_mb > 0 && c->memory_mb > host_mb) c->memory_mb = host_mb;
	if (c->memory_mb > 1024 * 1024) c->memory_mb = 1024 * 1024;
	if (c->cpus < 1) c->cpus = 1;
	if (c->cores < 1) c->cores = 1;
	if (c->cpus > 16) c->cpus = 16;
	if (c->cores > 64) c->cores = 64;
	if (host_cores > 0)
	{
		if (c->cpus > host_cores) c->cpus = host_cores;
		while (c->cpus * c->cores > host_cores && c->cores > 1) c->cores--;
	}
	if (c->disk_size_gb < 0) c->disk_size_gb = 0;
	if (c->disk_size_gb > 16384) c->disk_size_gb = 16384;
	if (c->nic < 0 || c->nic >= VM_NIC_N) c->nic = 0;
	if (c->disk_bus < 0 || c->disk_bus > 2) c->disk_bus = 0;
	if (c->os < 0 || c->os >= VM_OS_N) c->os = VM_OS_OTHER;
	if (c->sound < 0 || c->sound >= VM_SND_N) c->sound = 0;
	if (c->display < 0 || c->display >= VM_DISP_N) c->display = 0;
	c->machine = c->machine == VM_MACH_PC ? VM_MACH_PC : VM_MACH_Q35;
	c->floppy = c->floppy != 0;
	c->floppy_ro = c->floppy_ro != 0;
	c->net = c->net != 0;
	c->tablet = c->tablet != 0;
	c->uefi = c->uefi != 0;
	c->accel_hw = c->accel_hw != 0;
}

int vm_name_ok (const char *n)
{
	size_t l = n ? strlen (n) : 0;
	if (!l || l >= VM_NAME_MAX)
		return 0;
	if (!strcmp (n, ".") || !strcmp (n, ".."))
		return 0;
	for (size_t i = 0; i < l; i++)
	{
		unsigned char ch = (unsigned char) n[i];
		if (ch < 32 || ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<'
		    || ch == '>' || ch == '|')
			return 0;
	}
	return n[0] != ' ' && n[l - 1] != ' ' && n[l - 1] != '.';
}

/* ---- vm.ini --------------------------------------------------------------------------------------------------- */

static char *trim (char *s)
{
	while (*s == ' ' || *s == '\t')
		s++;
	size_t l = strlen (s);
	while (l && (s[l - 1] == ' ' || s[l - 1] == '\t' || s[l - 1] == '\r' || s[l - 1] == '\n'))
		s[--l] = 0;
	return s;
}

static void set_key (struct vm_config *c, const char *k, const char *v)
{
	int n = atoi (v);
	if (!strcmp (k, "name")) scpy (c->name, v, sizeof c->name);
	else if (!strcmp (k, "os")) c->os = key_index (vm_os_keys, VM_OS_N, v, VM_OS_OTHER);
	else if (!strcmp (k, "machine")) c->machine = !strcmp (v, "pc") ? VM_MACH_PC : VM_MACH_Q35;
	else if (!strcmp (k, "floppy")) c->floppy = n != 0;
	else if (!strcmp (k, "floppy_image")) scpy (c->floppy_image, v, sizeof c->floppy_image);
	else if (!strcmp (k, "floppy_ro")) c->floppy_ro = n != 0;
	else if (!strcmp (k, "firmware")) c->uefi = !strcmp (v, "uefi");
	else if (!strcmp (k, "memory_mb")) c->memory_mb = n;
	else if (!strcmp (k, "cpus")) c->cpus = n;
	else if (!strcmp (k, "cores")) c->cores = n;
	else if (!strcmp (k, "disk")) scpy (c->disk, v, sizeof c->disk);
	else if (!strcmp (k, "disk_size_gb")) c->disk_size_gb = n;
	else if (!strcmp (k, "disk_bus")) c->disk_bus = key_index (vm_bus_keys, 3, v, VM_BUS_VIRTIO);
	else if (!strcmp (k, "iso")) scpy (c->iso, v, sizeof c->iso);
	else if (!strcmp (k, "net")) c->net = !strcmp (v, "nat");
	else if (!strcmp (k, "nic")) c->nic = key_index (vm_nic_keys, VM_NIC_N, v, 0);
	else if (!strcmp (k, "sound")) c->sound = key_index (vm_sound_keys, VM_SND_N, v, 0);
	else if (!strcmp (k, "display")) c->display = key_index (vm_display_keys, VM_DISP_N, v, 0);
	else if (!strcmp (k, "tablet")) c->tablet = n != 0;
	else if (!strcmp (k, "accel")) c->accel_hw = strcmp (v, "tcg") != 0;
	else if (!strcmp (k, "created")) scpy (c->created, v, sizeof c->created);
	else if (c->nextra < VM_EXTRA_MAX)
	{
		scpy (c->extra[c->nextra][0], k, sizeof c->extra[0][0]);
		scpy (c->extra[c->nextra][1], v, sizeof c->extra[0][1]);
		c->nextra++;
	}
}

int vm_config_load (struct vm_config *c, const char *path)
{
	vm_config_init (c, "", VM_OS_OTHER);
	c->created[0] = 0;
	FILE *f = fopen (path, "r");
	if (!f)
		return -1;
	char line[512];
	while (fgets (line, sizeof line, f))
	{
		char *s = trim (line);
		if (!*s || *s == '#' || *s == ';')
			continue;
		char *eq = strchr (s, '=');
		if (!eq)
			continue;
		*eq = 0;
		set_key (c, trim (s), trim (eq + 1));
	}
	fclose (f);
	vm_config_clamp (c, 0, 0);
	return 0;
}

int vm_config_format (const struct vm_config *c, char *out, size_t cap)
{
	int n = snprintf (out, cap,
		"# Machine virtuelle de Korin OS (Machines virtuelles, vmmanager) : une ligne « clé = valeur »\n"
		"name = %s\n" "os = %s\n" "machine = %s\n" "firmware = %s\n" "memory_mb = %d\n" "cpus = %d\n" "cores = %d\n"
		"disk = %s\n" "disk_size_gb = %d\n" "disk_bus = %s\n" "iso = %s\n"
		"floppy = %d\n" "floppy_image = %s\n" "floppy_ro = %d\n" "net = %s\n" "nic = %s\n"
		"sound = %s\n" "display = %s\n" "tablet = %d\n" "accel = %s\n" "created = %s\n",
		c->name, vm_os_keys[c->os >= 0 && c->os < VM_OS_N ? c->os : 2], c->machine == VM_MACH_PC ? "pc" : "q35",
		c->uefi ? "uefi" : "bios", c->memory_mb, c->cpus,
		c->cores, c->disk, c->disk_size_gb, vm_bus_keys[c->disk_bus >= 0 && c->disk_bus < 3 ? c->disk_bus : 0], c->iso,
		c->floppy, c->floppy_image, c->floppy_ro, c->net ? "nat" : "none",
		vm_nic_keys[c->nic >= 0 && c->nic < VM_NIC_N ? c->nic : 0], vm_sound_keys[c->sound >= 0 && c->sound < VM_SND_N ? c->sound : 0],
		vm_display_keys[c->display >= 0 && c->display < VM_DISP_N ? c->display : 0], c->tablet ? 1 : 0, c->accel_hw ? "hw" : "tcg", c->created);
	if (n < 0 || (size_t) n >= cap)
		return -1;
	for (int i = 0; i < c->nextra; i++)
	{
		int k = snprintf (out + n, cap - (size_t) n, "%s = %s\n", c->extra[i][0], c->extra[i][1]);
		if (k < 0 || (size_t) (n + k) >= cap)
			return -1;
		n += k;
	}
	return n;
}

int vm_config_save (const struct vm_config *c, const char *path)
{
	char text[4096];
	int n = vm_config_format (c, text, sizeof text);
	if (n < 0)
		return -1;
	char tmp[VM_PATH_MAX + 8];
	snprintf (tmp, sizeof tmp, "%s.new", path);
	FILE *f = fopen (tmp, "w");
	if (!f)
		return -1;
	int ok = fwrite (text, 1, (size_t) n, f) == (size_t) n;
	if (fclose (f) != 0)
		ok = 0;
	if (!ok || rename (tmp, path) != 0)
	{
		unlink (tmp);
		return -1;
	}
	return 0;
}

/* ---- chemins -------------------------------------------------------------------------------------------------- */

void vm_resolve (const char *dir, const char *p, char *out, size_t cap)
{
	if (!p || !*p)
	{
		scpy (out, "", cap);
		return;
	}
	if (!strncmp (p, "HOME:/", 6))
	{
		const char *h = getenv ("HOME");
		snprintf (out, cap, "%s/%s", h && *h ? h : "/home", p + 6);
		return;
	}
	if (p[0] == '/' || !dir || !*dir)
		snprintf (out, cap, "%s", p);
	else
		snprintf (out, cap, "%s/%s", dir, p);
}

static int ends_with (const char *s, const char *suf)
{
	size_t a = strlen (s), b = strlen (suf);
	if (a < b)
		return 0;
	for (size_t i = 0; i < b; i++)
	{
		char x = s[a - b + i];
		if (x >= 'A' && x <= 'Z')
			x = (char) (x + 32);
		if (x != suf[i])
			return 0;
	}
	return 1;
}

const char *vm_disk_format (const char *p)
{
	if (ends_with (p, ".qcow2") || ends_with (p, ".qcow")) return "qcow2";
	if (ends_with (p, ".vmdk")) return "vmdk";
	if (ends_with (p, ".vdi")) return "vdi";
	if (ends_with (p, ".vhdx")) return "vhdx";
	if (ends_with (p, ".vhd")) return "vpc";
	return "raw";
}

/* ---- la ligne de commande ------------------------------------------------------------------------------------- */

struct argb
{
	char *buf;
	size_t cap, len;
	char **argv;
	int max, n, err;
};

/* un mot de plus, au format de printf */
static void arg (struct argb *a, const char *fmt, ...)
{
	if (a->err)
		return;
	if (a->n >= a->max - 1)
	{
		a->err = 1;
		return;
	}
	va_list ap;
	va_start (ap, fmt);
	int k = vsnprintf (a->buf + a->len, a->cap - a->len, fmt, ap);
	va_end (ap);
	if (k < 0 || a->len + (size_t) k + 1 > a->cap)
	{
		a->err = 1;
		return;
	}
	a->argv[a->n++] = a->buf + a->len;
	a->len += (size_t) k + 1;
}

/* une valeur d'option de QEMU : chaque virgule doublée (« file=a,,b » est le fichier « a,b ») */
static const char *esc (const char *s, char *out, size_t cap)
{
	size_t j = 0;
	for (size_t i = 0; s[i] && j + 2 < cap; i++)
	{
		if (s[i] == ',')
			out[j++] = ',';
		out[j++] = s[i];
	}
	out[j] = 0;
	return out;
}

int vm_build_argv (const struct vm_config *c, const char *dir, const struct vm_launch *l,
		   char *buf, size_t cap, char **argv, int maxargs)
{
	struct argb a = { buf, cap, 0, argv, maxargs, 0, 0 };
	char e[2 * VM_PATH_MAX + 8], p[VM_PATH_MAX];
	const char *share = l && l->share ? l->share : VM_QEMU_SHARE;

	arg (&a, "%s", l && l->qemu ? l->qemu : VM_QEMU_SYSTEM);
	arg (&a, "-name");
	arg (&a, "%s", esc (c->name[0] ? c->name : "vm", e, sizeof e));
	arg (&a, "-machine");
	if (c->machine == VM_MACH_PC)			/* (i440fx : le haut-parleur du PC aussi, pour les jeux de DOS) */
		arg (&a, c->sound != VM_SND_NONE ? "pc,pcspk-audiodev=snd0" : "pc");
	else
		arg (&a, "q35");
	/* l'accélération : QEMU essaie les -accel dans l'ordre (nvmm : l'hyperviseur de Korin, vu par QEMU) ;
	 * sans hyperviseur prêt, TCG tout de suite */
	if (c->accel_hw && l && l->hv)
	{
		arg (&a, "-accel");
		arg (&a, "nvmm");
	}
	arg (&a, "-accel");
	arg (&a, "tcg");
	/* Korin OS en émulation : le processeur le plus complet de TCG (XSAVE, AVX, SMEP... que Korin sait prendre) */
	if (c->os == VM_OS_KORIN && !(c->accel_hw && l && l->hv))
	{
		arg (&a, "-cpu");
		arg (&a, "max");
	}
	arg (&a, "-smp");
	arg (&a, "%d,sockets=%d,cores=%d,threads=1", c->cpus * c->cores, c->cpus, c->cores);
	arg (&a, "-m");
	arg (&a, "%d", c->memory_mb);
	if (c->uefi)
	{
		arg (&a, "-drive");
		snprintf (p, sizeof p, "%s/%s", share, VM_UEFI_CODE);
		arg (&a, "if=pflash,format=raw,readonly=on,file=%s", esc (p, e, sizeof e));
		arg (&a, "-drive");
		snprintf (p, sizeof p, "%s/%s", dir, VM_EFIVARS);
		arg (&a, "if=pflash,format=raw,file=%s", esc (p, e, sizeof e));
	}
	if (c->disk[0])
	{
		vm_resolve (dir, c->disk, p, sizeof p);
		arg (&a, "-drive");
		if (c->disk_bus == VM_BUS_NVME)		/* (un contrôleur NVMe, comme le disque du ZBook) */
		{
			arg (&a, "if=none,id=d0,file=%s,format=%s", esc (p, e, sizeof e), vm_disk_format (p));
			arg (&a, "-device");
			arg (&a, "nvme,serial=KORINVM,drive=d0");
		}
		else
			arg (&a, "file=%s,if=%s,format=%s", esc (p, e, sizeof e), c->disk_bus == VM_BUS_SATA ? "ide" : "virtio",
			     vm_disk_format (p));
	}
	/* la disquette : le lecteur A (floppy0), même vide, pour en changer pendant la marche ; elle démarre d'abord */
	if (c->floppy)
	{
		arg (&a, "-drive");
		if (c->floppy_image[0])
		{
			vm_resolve (dir, c->floppy_image, p, sizeof p);
			arg (&a, "if=floppy,index=0,format=raw,file=%s%s", esc (p, e, sizeof e), c->floppy_ro ? ",readonly=on" : "");
		}
		else
			arg (&a, "if=floppy,index=0");
	}
	int fboot = c->floppy && c->floppy_image[0];
	if (fboot && !c->iso[0])
	{
		arg (&a, "-boot");
		arg (&a, "order=ac");
	}
	/* le DVD : toujours un lecteur (ide2-cd0 ; ide1-cd0 sur pc), pour y mettre une image pendant la marche */
	if (c->iso[0])
	{
		vm_resolve (dir, c->iso, p, sizeof p);
		arg (&a, "-cdrom");
		arg (&a, "%s", p);
		arg (&a, "-boot");
		arg (&a, fboot ? "order=adc" : "order=dc");
	}
	else if (c->os != VM_OS_KORIN)		/* (Korin ne lit pas de DVD : pas de lecteur) */
	{
		arg (&a, "-drive");
		arg (&a, "if=ide,index=2,media=cdrom");
	}
	/* le xHCI : la tablette USB, la carte usb-net */
	if (c->tablet || (c->net && c->nic == VM_NIC_USB))
	{
		arg (&a, "-device");
		arg (&a, "qemu-xhci,id=xhci");
	}
	if (c->net)
	{
		arg (&a, "-netdev");
		arg (&a, "user,id=n0");
		arg (&a, "-device");
		arg (&a, "%s,netdev=n0", vm_nic_devices[c->nic >= 0 && c->nic < VM_NIC_N ? c->nic : 0]);
	}
	else
	{
		arg (&a, "-nic");
		arg (&a, "none");
	}
	if (c->sound != VM_SND_NONE)
	{
		arg (&a, "-audiodev");
		arg (&a, "%s,id=snd0", l && l->audiodev ? l->audiodev : "korin");
		if (c->sound == VM_SND_HDA)
		{
			arg (&a, "-device");
			arg (&a, "intel-hda");
			arg (&a, "-device");
			arg (&a, "hda-duplex,audiodev=snd0");
		}
		else if (c->sound == VM_SND_SB16)		/* (Sound Blaster 16 et son OPL2, l'AdLib : DOS, Windows 3.x / 9x) */
		{
			arg (&a, "-device");
			arg (&a, "sb16,audiodev=snd0");
			arg (&a, "-device");
			arg (&a, "adlib,audiodev=snd0");
		}
		else
		{
			arg (&a, "-device");
			arg (&a, "AC97,audiodev=snd0");
		}
	}
	if (c->display == VM_DISP_VIRTIO)
	{
		arg (&a, "-vga");
		arg (&a, "none");
		arg (&a, "-device");
		arg (&a, "virtio-vga");
	}
	else
	{
		arg (&a, "-vga");
		arg (&a, c->display == VM_DISP_CIRRUS ? "cirrus" : "std");
	}
	arg (&a, "-display");
	arg (&a, "%s", l && l->display ? l->display : "korin,show=off");	/* (sans fenêtre : Se connecter la montre, SIGUSR2) */
	if (c->tablet)
	{
		arg (&a, "-device");
		arg (&a, "usb-tablet,bus=xhci.0");
	}
	/* Korin OS : le journal de son noyau (le port 0xE9) dans le dossier de la machine */
	if (c->os == VM_OS_KORIN)
	{
		snprintf (p, sizeof p, "%s/%s", dir, VM_KORIN_LOG);
		arg (&a, "-debugcon");
		arg (&a, "file:%s", esc (p, e, sizeof e));
		arg (&a, "-global");
		arg (&a, "isa-debugcon.iobase=0xe9");
	}
	if (l && l->qmp_port > 0)
	{
		arg (&a, "-qmp");
		arg (&a, "tcp:127.0.0.1:%d,server=on,wait=off", l->qmp_port);
	}
	if (a.err)
		return -1;
	argv[a.n] = 0;
	return a.n;
}

int vm_argv_text (char *const *argv, char *out, size_t cap)
{
	size_t n = 0;
	if (!cap)
		return 0;
	out[0] = 0;
	for (int i = 0; argv[i]; i++)
	{
		int q = strchr (argv[i], ' ') != 0;
		int k = snprintf (out + n, cap - n, "%s%s%s%s", i ? " " : "", q ? "\"" : "", argv[i], q ? "\"" : "");
		if (k < 0 || n + (size_t) k >= cap)
			break;
		n += (size_t) k;
	}
	return (int) n;
}

/* ---- l'essai : cc -DVMCONFIG_TEST vmconfig.c -o vmconfig_test && ./vmconfig_test -------------------------------- */
#ifdef VMCONFIG_TEST
static int fails;
#define CHECK(c) do { if (!(c)) { printf ("ÉCHEC %s:%d : %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static int has_seq (char **argv, int argc, const char *a, const char *b)
{
	for (int i = 0; i + 1 < argc; i++)
		if (!strcmp (argv[i], a) && (!b || !strcmp (argv[i + 1], b)))
			return 1;
	return 0;
}

int main (void)
{
	struct vm_config c, d;
	char buf[8192], *argv[96], text[8192];

	/* préréglages, écriture puis lecture : la même configuration */
	vm_config_init (&c, "Debian 13", VM_OS_LINUX);
	CHECK (c.memory_mb == 2048 && c.cores == 2 && !c.uefi && c.disk_bus == VM_BUS_VIRTIO);
	strcpy (c.disk, "disk.qcow2");
	strcpy (c.iso, "/home/Téléchargements/debian, netinst.iso");
	c.nextra = 1;
	strcpy (c.extra[0][0], "notes");
	strcpy (c.extra[0][1], "une clé d'une autre version");
	char ini[512];
	snprintf (ini, sizeof ini, "%s/vmconfig_test.ini", getenv ("TMPDIR") ? getenv ("TMPDIR") : "/tmp");
	CHECK (vm_config_save (&c, ini) == 0);
	CHECK (vm_config_load (&d, ini) == 0);
	CHECK (!strcmp (d.name, "Debian 13") && d.os == VM_OS_LINUX && d.memory_mb == 2048 && d.cpus == 1 && d.cores == 2);
	CHECK (!strcmp (d.disk, "disk.qcow2") && !strcmp (d.iso, c.iso) && d.net == 1 && d.nic == 0 && d.sound == 1);
	CHECK (d.display == 1 && d.tablet == 1 && d.accel_hw == 1 && !strcmp (d.created, c.created));
	CHECK (d.nextra == 1 && !strcmp (d.extra[0][0], "notes") && !strcmp (d.extra[0][1], "une clé d'une autre version"));
	unlink (ini);

	/* la ligne de commande (Linux, BIOS, ISO avec une virgule) */
	struct vm_launch l = { 0, 0, 0, 0, 47003, 1 };
	int n = vm_build_argv (&d, "/home/VMs/Debian 13", &l, buf, sizeof buf, argv, 96);
	CHECK (n > 0);
	vm_argv_text (argv, text, sizeof text);
	printf ("linux : %s\n", text);
	CHECK (!strcmp (argv[0], VM_QEMU_SYSTEM));
	CHECK (has_seq (argv, n, "-machine", "q35"));
	CHECK (has_seq (argv, n, "-accel", "nvmm") && has_seq (argv, n, "-accel", "tcg"));
	CHECK (has_seq (argv, n, "-smp", "2,sockets=1,cores=2,threads=1"));
	CHECK (has_seq (argv, n, "-m", "2048"));
	CHECK (has_seq (argv, n, "-drive", "file=/home/VMs/Debian 13/disk.qcow2,if=virtio,format=qcow2"));
	CHECK (has_seq (argv, n, "-cdrom", "/home/Téléchargements/debian, netinst.iso") && has_seq (argv, n, "-boot", "order=dc"));
	CHECK (has_seq (argv, n, "-netdev", "user,id=n0") && has_seq (argv, n, "-device", "virtio-net-pci,netdev=n0"));
	CHECK (has_seq (argv, n, "-audiodev", "korin,id=snd0") && has_seq (argv, n, "-device", "hda-duplex,audiodev=snd0"));
	CHECK (has_seq (argv, n, "-device", "virtio-vga") && has_seq (argv, n, "-display", "korin,show=off"));
	CHECK (has_seq (argv, n, "-device", "qemu-xhci,id=xhci") && has_seq (argv, n, "-device", "usb-tablet,bus=xhci.0"));
	CHECK (has_seq (argv, n, "-qmp", "tcp:127.0.0.1:47003,server=on,wait=off"));
	CHECK (!has_seq (argv, n, "if=pflash,format=raw,readonly=on,file=" VM_QEMU_SHARE "/" VM_UEFI_CODE, 0));

	/* « matérielle » sans hyperviseur prêt : TCG seul */
	l.hv = 0;
	n = vm_build_argv (&d, "/d", &l, buf, sizeof buf, argv, 96);
	CHECK (!has_seq (argv, n, "-accel", "nvmm") && has_seq (argv, n, "-accel", "tcg"));
	l.hv = 1;

	/* Windows : UEFI, SATA, e1000, sans ISO (lecteur vide), logicielle */
	vm_config_init (&c, "Windows, 11", VM_OS_WINDOWS);
	strcpy (c.disk, "/media/usb0/win.vhdx");
	c.accel_hw = 0;
	c.sound = 2;
	c.net = 0;
	n = vm_build_argv (&c, "/home/VMs/Win", &l, buf, sizeof buf, argv, 96);
	vm_argv_text (argv, text, sizeof text);
	printf ("windows : %s\n", text);
	CHECK (has_seq (argv, n, "-name", "Windows,, 11"));
	CHECK (!has_seq (argv, n, "-accel", "nvmm") && has_seq (argv, n, "-accel", "tcg"));
	CHECK (has_seq (argv, n, "-drive", "if=pflash,format=raw,readonly=on,file=" VM_QEMU_SHARE "/" VM_UEFI_CODE));
	CHECK (has_seq (argv, n, "-drive", "if=pflash,format=raw,file=/home/VMs/Win/" VM_EFIVARS));
	CHECK (has_seq (argv, n, "-drive", "file=/media/usb0/win.vhdx,if=ide,format=vhdx"));
	CHECK (has_seq (argv, n, "-drive", "if=ide,index=2,media=cdrom") && !has_seq (argv, n, "-boot", 0));
	CHECK (has_seq (argv, n, "-nic", "none") && has_seq (argv, n, "-device", "AC97,audiodev=snd0"));
	CHECK (has_seq (argv, n, "-vga", "std"));

	/* Korin OS : UEFI, NVMe, usb-net sur le xHCI, HDA, -cpu max en TCG, le journal du noyau ; pas de DVD */
	vm_config_init (&c, "Korin", VM_OS_KORIN);
	strcpy (c.disk, "disk.qcow2");
	c.accel_hw = 1;
	l.hv = 0;
	CHECK (vm_config_save (&c, ini) == 0 && vm_config_load (&d, ini) == 0);
	CHECK (d.os == VM_OS_KORIN && d.disk_bus == VM_BUS_NVME && d.nic == VM_NIC_USB && d.uefi);
	unlink (ini);
	n = vm_build_argv (&d, "/home/VMs/Korin", &l, buf, sizeof buf, argv, 96);
	vm_argv_text (argv, text, sizeof text);
	printf ("korin : %s\n", text);
	CHECK (has_seq (argv, n, "-cpu", "max"));
	CHECK (has_seq (argv, n, "-drive", "if=none,id=d0,file=/home/VMs/Korin/disk.qcow2,format=qcow2"));
	CHECK (has_seq (argv, n, "-device", "nvme,serial=KORINVM,drive=d0"));
	CHECK (has_seq (argv, n, "-device", "usb-net,bus=xhci.0,netdev=n0") && has_seq (argv, n, "-device", "qemu-xhci,id=xhci"));
	CHECK (has_seq (argv, n, "-debugcon", "file:/home/VMs/Korin/" VM_KORIN_LOG));
	CHECK (!has_seq (argv, n, "-drive", "if=ide,index=2,media=cdrom") && has_seq (argv, n, "-device", "hda-duplex,audiodev=snd0"));
	l.hv = 1;
	n = vm_build_argv (&d, "/home/VMs/Korin", &l, buf, sizeof buf, argv, 96);
	CHECK (!has_seq (argv, n, "-cpu", 0) && has_seq (argv, n, "-accel", "nvmm"));

	/* DOS / Windows 3.x : pc, BIOS, IDE, disquette de démarrage (protégée), SB16 + AdLib, NE2000 ISA, Cirrus */
	vm_config_init (&c, "WfW 3.11", VM_OS_DOS);
	strcpy (c.disk, "disk.qcow2");
	strcpy (c.floppy_image, "/home/disquettes/disk1.img");
	c.floppy_ro = 1;
	CHECK (vm_config_save (&c, ini) == 0 && vm_config_load (&d, ini) == 0);
	CHECK (d.os == VM_OS_DOS && d.machine == VM_MACH_PC && d.floppy && d.floppy_ro && !strcmp (d.floppy_image, c.floppy_image));
	CHECK (d.sound == VM_SND_SB16 && d.nic == VM_NIC_NE2K_ISA && d.display == VM_DISP_CIRRUS && !d.tablet && !d.uefi);
	unlink (ini);
	n = vm_build_argv (&d, "/home/VMs/WfW", &l, buf, sizeof buf, argv, 96);
	vm_argv_text (argv, text, sizeof text);
	printf ("dos : %s\n", text);
	CHECK (has_seq (argv, n, "-machine", "pc,pcspk-audiodev=snd0") && has_seq (argv, n, "-m", "32"));
	CHECK (has_seq (argv, n, "-drive", "if=floppy,index=0,format=raw,file=/home/disquettes/disk1.img,readonly=on"));
	CHECK (has_seq (argv, n, "-boot", "order=ac") && has_seq (argv, n, "-drive", "file=/home/VMs/WfW/disk.qcow2,if=ide,format=qcow2"));
	CHECK (has_seq (argv, n, "-device", "sb16,audiodev=snd0") && has_seq (argv, n, "-device", "adlib,audiodev=snd0"));
	CHECK (has_seq (argv, n, "-device", "ne2k_isa,netdev=n0") && has_seq (argv, n, "-vga", "cirrus"));
	CHECK (!has_seq (argv, n, "-device", "qemu-xhci,id=xhci") && !strcmp (vm_cd_device (&d), "ide1-cd0"));
	d.floppy_image[0] = 0;				/* (lecteur vide) */
	n = vm_build_argv (&d, "/home/VMs/WfW", &l, buf, sizeof buf, argv, 96);
	CHECK (has_seq (argv, n, "-drive", "if=floppy,index=0") && !has_seq (argv, n, "-boot", 0));
	vm_config_init (&c, "Win98", VM_OS_WIN9X);
	CHECK (c.machine == VM_MACH_PC && c.nic == VM_NIC_PCNET && c.memory_mb == 128 && c.floppy);

	/* bornes, noms, chemins */
	c.memory_mb = 999999; c.cpus = 8; c.cores = 8;
	vm_config_clamp (&c, 8192, 4);
	CHECK (c.memory_mb == 8192 && c.cpus == 4 && c.cores == 1);
	CHECK (vm_name_ok ("Ma machine") && !vm_name_ok ("") && !vm_name_ok ("a/b") && !vm_name_ok ("..") && !vm_name_ok ("x:"));
	setenv ("HOME", "/home", 1);
	char p[VM_PATH_MAX];
	vm_resolve ("/home/VMs/a", "HOME:/iso/x.iso", p, sizeof p);
	CHECK (!strcmp (p, "/home/iso/x.iso"));
	vm_resolve ("/home/VMs/a", "disk.qcow2", p, sizeof p);
	CHECK (!strcmp (p, "/home/VMs/a/disk.qcow2"));
	CHECK (!strcmp (vm_disk_format ("A.QCOW2"), "qcow2") && !strcmp (vm_disk_format ("x.img"), "raw"));

	/* trop petit : refusé, pas coupé */
	CHECK (vm_build_argv (&d, "/d", &l, buf, 64, argv, 96) < 0);
	CHECK (vm_build_argv (&d, "/d", &l, buf, sizeof buf, argv, 8) < 0);

	printf ("vmconfig : %d échec(s)\n", fails);
	return fails != 0;
}
#endif
