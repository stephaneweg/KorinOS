//
// vmmanager -- Machines virtuelles : un front end de QEMU pour Korin PC, à la manière du Gestionnaire Hyper-V.
//   - la fenêtre : la barre d'outils, la liste des machines (nom, état, processeurs, mémoire, durée de
//     fonctionnement), le volet de détails de la machine choisie, le volet « Actions » à droite ;
//   - l'assistant « Nouvelle machine virtuelle » (pages, Précédent / Suivant / Terminer) ;
//   - le dialogue « Paramètres » (Matériel : Micrologiciel, Mémoire, Processeur, Disque dur, DVD, Réseau, Son,
//     Affichage ; Gestion : Nom, Accélération) ;
//   - les actions : Se connecter (la fenêtre de QEMU devant), Démarrer, Arrêter (ACPI : system_powerdown),
//     Éteindre (quit), Suspendre / Reprendre (stop / cont), Redémarrer (system_reset), Insérer / éjecter un DVD,
//     Renommer, Supprimer (les disques effacés seulement si on le dit).
// Une machine est un dossier (HOME:/VMs/<nom> par défaut) avec son vm.ini (vmconfig.c), son disque qcow2, ses
// variables UEFI (efivars.fd) et le journal de QEMU (qemu.log). Les machines qui tournent sont notées dans
// /tmp/vmmanager/<clé>.run (pid, port QMP) : l'app rouverte les retrouve et reprend leur conduite par QMP (qmp.c,
// TCP 127.0.0.1 : Korin n'a pas de socket AF_UNIX nommé). QEMU vient du paquet qemu (/apps/qemu) : sans lui, les
// machines se créent et se règlent, et Démarrer dit ce qui manque.
//
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <uikit.h>
#include "vmconfig.h"
#include "vmrun.h"
#include "qmp.h"
#include "korinimage.h"
#include "thumb.h"
#include <pthread.h>

#define TR(s)	((const char *) ui_tr ((long) (s)))

static struct ui_vars ui;
static const unsigned *s_jet;
static unsigned jet (int tj) { return s_jet[tj / 4] & 0xFFFFFF; }

enum
{
	WIN_W = 1080, WIN_H = 660,
	MAXVM = 64,
	ACT_W = 236,			// le volet Actions
	ROW_H = 26,			// une ligne du volet Actions
	CTL = 30,			// la hauteur d'un contrôle
};

// les actions (menus, barre d'outils, volet Actions, menu contextuel)
enum
{
	A_NONE, A_NEW, A_ADD, A_REFRESH,
	A_CONNECT = 10, A_START, A_STOP, A_OFF, A_PAUSE, A_RESET, A_INSERT, A_EJECT, A_SETTINGS, A_RENAME, A_DELETE,
	A_FOLDER, A_LOG, A_KLOG,
	A_OPEN,				// double-clic : se connecter ; arrêtée : démarrer, puis se connecter
	A_FLOPPY = 26, A_FLOPPY_EJECT,	// insérer ou changer de disquette ; l'éjecter
};

enum { ST_OFF, ST_STARTING, ST_RUNNING, ST_PAUSED, ST_STOPPING };

// ce que le volet de détails montre d'une machine qui tourne : QMP (demandes sans attendre) et le noyau
struct VmStats
{
	char accel[16];			// l'accélérateur en marche (query-accelerators)
	long long mem;			// la mémoire attribuée (query-memory-size-summary)
	long long rd, wr, rdops, wrops;	// le disque (query-blockstats ; rd < 0 : inconnu)
	long long vsize;		// sa taille (query-block)
	char fmt[16];
	char usernet[2048], network[1024];	// HMP « info usernet », « info network »
	int cpu10;			// l'usage du processeur, en dixièmes de % de l'ordinateur (-1 : inconnu)
	int threads;
	long long heap_kb;
	long long rt_prev;		// (le temps de ses threads à la mesure d'avant, ms)
	long rt_ms;
	int pending;			// demandes en vol
	bool once;			// les demandes d'une fois faites
	long last;			// la dernière série (ms)
	long shot_ms;			// la dernière capture demandée
};

struct Vm
{
	char dir[VM_PATH_MAX];		// le dossier de la machine (absolu)
	vm_config c;
	int state;
	bool has_run;			// elle tourne (son .run est là et son process vit)
	vm_run run;
	qmp q;
	long next_try;			// prochaine connexion QMP (ms)
	bool mine;			// lancée par cette app (un fils : relevé par waitpid)
	long spawn_ms;
	bool user_stop;			// arrêt demandé ici (pas d'alerte « QEMU s'est arrêté »)
	bool seen;			// (relecture des dossiers)
	VmStats st;
	bool connect_pending;		// démarrée par un double-clic : montrer son écran dès qu'elle est prête
};
static Vm *g_vm[MAXVM];
static long g_details;			// le volet de détails (une vue)
static void vm_on_reply (const char *id, const char *json, void *data);
static int g_nvm;
static char g_sel[VM_PATH_MAX];		// le dossier de la machine choisie
static char g_base[VM_PATH_MAX];	// HOME:/VMs
static char g_extra_file[VM_PATH_MAX];	// HOME:/etc/vmmanager.txt : les machines rangées ailleurs
static int g_host_mb, g_host_cores;
static bool g_qemu_ok, g_img_ok;
static int g_pending = A_NONE;		// une action demandée par le volet (faite dans la boucle)
static Vm *g_crashed;			// QEMU s'est arrêté seul juste après son lancement

static long now_ms ()
{
	struct timespec t;
	clock_gettime (CLOCK_MONOTONIC, &t);
	return (long) t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void scpy (char *d, const char *s, size_t cap) { snprintf (d, cap, "%s", s ? s : ""); }

static void size_text (long long b, char *o, size_t cap)	// « 14,9 Go »
{
	const char *u = TR ("Ko");
	long long d = 1024;
	if (b >= (1ll << 40)) { u = TR ("To"); d = 1ll << 40; }
	else if (b >= (1ll << 30)) { u = TR ("Go"); d = 1ll << 30; }
	else if (b >= (1ll << 20)) { u = TR ("Mo"); d = 1ll << 20; }
	long long w = b / d, t = (b % d) * 10 / d;
	if (d > 1024 && w < 100) snprintf (o, cap, "%lld,%lld %s", w, t, u);
	else snprintf (o, cap, "%lld %s", w, u);
}

static void mem_text (int mb, char *o, size_t cap)
{
	if (mb >= 1024 && mb % 1024 == 0) snprintf (o, cap, "%d %s", mb / 1024, TR ("Go"));
	else snprintf (o, cap, "%d %s", mb, TR ("Mo"));
}

static void uptime_text (long s, char *o, size_t cap)
{
	if (s < 0) s = 0;
	long d = s / 86400, h = s / 3600 % 24, m = s / 60 % 60, x = s % 60;
	if (d) snprintf (o, cap, TR ("%ld j %02ld:%02ld:%02ld"), d, h, m, x);
	else snprintf (o, cap, "%02ld:%02ld:%02ld", h, m, x);
}

static const char *state_text (int st)
{
	switch (st)
	{
	case ST_STARTING: return TR ("Démarrage");
	case ST_RUNNING: return TR ("En cours");
	case ST_PAUSED: return TR ("En pause");
	case ST_STOPPING: return TR ("Arrêt en cours");
	default: return TR ("Arrêtée");
	}
}

static const char *os_text (int os)
{
	return os == VM_OS_LINUX ? "Linux" : os == VM_OS_WINDOWS ? "Windows" : os == VM_OS_KORIN ? "Korin OS"
		: os == VM_OS_DOS ? "DOS / Windows 3.x" : os == VM_OS_WIN9X ? "Windows 9x" : TR ("Autre système");
}
static const char *nic_text (int n)
{
	static const char *t[VM_NIC_N] = { "virtio-net", "Intel e1000", "Realtek RTL8139", "USB (usb-net)", "NE2000 PCI",
					   "NE2000 ISA", "AMD PCnet" };
	return t[n >= 0 && n < VM_NIC_N ? n : 0];
}
static const char *machine_text (int m)
{
	return m == VM_MACH_PC ? TR ("pc (i440fx, IDE)") : TR ("q35 (PCIe, AHCI)");
}
static const char *display_text (int d)
{
	return d == VM_DISP_VIRTIO ? "virtio-vga" : d == VM_DISP_CIRRUS ? "Cirrus Logic GD5446" : TR ("Standard (VGA)");
}
static const char *bus_text (int b)
{
	return b == VM_BUS_NVME ? "NVMe" : b == VM_BUS_SATA ? "SATA / IDE" : "virtio";
}
static const char *sound_text (int s)
{
	return s == VM_SND_HDA ? "Intel HD Audio" : s == VM_SND_AC97 ? "AC97" : s == VM_SND_SB16 ? "Sound Blaster 16, AdLib" : TR ("Aucun");
}

// l'état de l'accélération matérielle (l'hyperviseur du noyau, SYS_HV) ; court : le volet de détails
static const char *hv_text (bool brief)
{
	switch (hv_state ())
	{
	case HV_VTX: return brief ? TR ("Matérielle : VT-x (hyperviseur Korin)") : TR ("Accélération matérielle : VT-x (hyperviseur Korin). La machine tourne presque à la vitesse de l'ordinateur.");
	case HV_AMDV: return brief ? TR ("Matérielle : AMD-V (hyperviseur Korin)") : TR ("Accélération matérielle : AMD-V (hyperviseur Korin). La machine tourne presque à la vitesse de l'ordinateur.");
	case HV_OFF: return brief ? TR ("Désactivée : ajouter hv à boot.cfg") : TR ("Accélération matérielle désactivée : ajoutez le mot « hv » à la ligne « cmdline = » de /boot/korin/boot.cfg, puis redémarrez. En attendant, émulation logicielle, plus lente.");
	case HV_NOCPU: return brief ? TR ("Non disponible : émulation logicielle") : TR ("Accélération matérielle non disponible : le processeur n'a pas SVM ni VT-x (ou ils sont désactivés dans le BIOS). Émulation logicielle, plus lente.");
	default: return brief ? TR ("Non disponible : émulation logicielle") : TR ("Accélération matérielle non disponible : ce noyau n'a pas d'hyperviseur. Émulation logicielle, plus lente.");
	}
}

static void home_path (const char *rel, char *out, size_t cap)
{
	const char *h = getenv ("HOME");
	snprintf (out, cap, "%s/%s", h && *h ? h : "/home", rel);
}

// un chemin rendu par un dialogue de fichiers : « HOME:/x » devient absolu
static void norm_path (const char *in, char *out, size_t cap) { vm_resolve ("", in, out, cap); }

static bool status_set;
static long g_status;
static void status (const char *t)
{
	ui_w_set_text (g_status, (long) t);
	status_set = true;
}

// ---- les machines connues ----------------------------------------------------------------------------------------

static Vm *find_vm (const char *dir)
{
	for (int i = 0; i < g_nvm; i++)
		if (!strcmp (g_vm[i]->dir, dir))
			return g_vm[i];
	return 0;
}

static Vm *selected () { return g_sel[0] ? find_vm (g_sel) : 0; }

static bool running (const Vm *v) { return v && v->has_run; }

// les machines rangées hors de HOME:/VMs : une ligne par dossier
static int extra_dirs (char dirs[][VM_PATH_MAX], int max)
{
	FILE *f = fopen (g_extra_file, "r");
	if (!f)
		return 0;
	int n = 0;
	char line[VM_PATH_MAX + 4];
	while (n < max && fgets (line, sizeof line, f))
	{
		size_t l = strlen (line);
		while (l && (line[l - 1] == '\n' || line[l - 1] == '\r' || line[l - 1] == ' '))
			line[--l] = 0;
		if (line[0] && line[0] != '#')
			scpy (dirs[n++], line, VM_PATH_MAX);
	}
	fclose (f);
	return n;
}

static void extra_save (char dirs[][VM_PATH_MAX], int n)
{
	char d[VM_PATH_MAX];
	home_path ("etc", d, sizeof d);
	vm_mkdirs (d);
	FILE *f = fopen (g_extra_file, "w");
	if (!f)
		return;
	fprintf (f, "# Machines virtuelles : les machines rangées hors de HOME:/VMs (un dossier par ligne)\n");
	for (int i = 0; i < n; i++)
		fprintf (f, "%s\n", dirs[i]);
	fclose (f);
}

static void extra_add (const char *dir)
{
	static char dirs[MAXVM][VM_PATH_MAX];
	int n = extra_dirs (dirs, MAXVM);
	for (int i = 0; i < n; i++)
		if (!strcmp (dirs[i], dir))
			return;
	if (n < MAXVM)
		scpy (dirs[n++], dir, VM_PATH_MAX);
	extra_save (dirs, n);
}

static void extra_remove (const char *dir)
{
	static char dirs[MAXVM][VM_PATH_MAX];
	int n = extra_dirs (dirs, MAXVM), k = 0;
	if (!n)
		return;
	for (int i = 0; i < n; i++)
		if (strcmp (dirs[i], dir))
			scpy (dirs[k++], dirs[i], VM_PATH_MAX);
	extra_save (dirs, k);
}

static void consider (const char *dir)
{
	char ini[VM_PATH_MAX + 8];
	snprintf (ini, sizeof ini, "%s/%s", dir, VM_INI);
	if (!vm_exists (ini))
		return;
	Vm *v = find_vm (dir);
	if (!v)
	{
		if (g_nvm >= MAXVM)
			return;
		v = (Vm *) calloc (1, sizeof (Vm));
		if (!v)
			return;
		scpy (v->dir, dir, sizeof v->dir);
		qmp_init (&v->q);
		v->st.rd = -1;
		v->st.cpu10 = -1;
		v->st.heap_kb = -1;
		v->q.on_reply = vm_on_reply;
		v->q.reply_data = v;
		g_vm[g_nvm++] = v;
	}
	if (v->seen)
		return;
	v->seen = true;
	vm_config_load (&v->c, ini);
	if (!v->c.name[0])			// (un vm.ini sans nom : celui du dossier)
	{
		const char *b = strrchr (dir, '/');
		scpy (v->c.name, b ? b + 1 : dir, sizeof v->c.name);
	}
}

static int vm_cmp (const void *a, const void *b)
{
	return strcasecmp ((*(Vm *const *) a)->c.name, (*(Vm *const *) b)->c.name);
}

// relit les dossiers (les vm.ini) ; garde les machines déjà suivies (leur connexion QMP)
static void scan_vms ()
{
	for (int i = 0; i < g_nvm; i++)
		g_vm[i]->seen = false;
	DIR *d = opendir (g_base);
	if (d)
	{
		for (struct dirent *e; (e = readdir (d));)
		{
			if (e->d_name[0] == '.')
				continue;
			char p[VM_PATH_MAX];
			snprintf (p, sizeof p, "%s/%s", g_base, e->d_name);
			if (vm_is_dir (p))
				consider (p);
		}
		closedir (d);
	}
	static char dirs[MAXVM][VM_PATH_MAX];
	int n = extra_dirs (dirs, MAXVM);
	for (int i = 0; i < n; i++)
		consider (dirs[i]);
	// celles qui ont disparu (et ne tournent pas) s'en vont
	int k = 0;
	for (int i = 0; i < g_nvm; i++)
	{
		Vm *v = g_vm[i];
		if (!v->seen && !v->has_run)
		{
			qmp_close (&v->q);
			if (g_crashed == v)
				g_crashed = 0;
			free (v);
			continue;
		}
		g_vm[k++] = v;
	}
	g_nvm = k;
	qsort (g_vm, (size_t) g_nvm, sizeof g_vm[0], vm_cmp);
}

static bool save_vm (Vm *v)
{
	char ini[VM_PATH_MAX + 8];
	snprintf (ini, sizeof ini, "%s/%s", v->dir, VM_INI);
	if (vm_config_save (&v->c, ini) != 0)
	{
		char t[400];
		snprintf (t, sizeof t, TR ("Le réglage n'a pas pu être écrit dans %s."), ini);
		ui_message ((long) TR ("Machines virtuelles"), (long) t, UM_OK);
		return false;
	}
	return true;
}

// ---- la conduite par QMP -----------------------------------------------------------------------------------------

// ---- les mesures du volet de détails : demandes QMP sans attendre (qmp_send), réponses ici ----

static void request_thumb (const Vm *v);

static void vm_on_reply (const char *id, const char *json, void *data)
{
	Vm *v = (Vm *) data;
	if (v->st.pending > 0)
		v->st.pending--;
	bool err = strstr (json, "\"error\"") && !strstr (json, "\"return\"");
	static char seg[16384];
	long long n;
	if (!strcmp (id, "ac"))
	{
		if (!err) qmp_json_str (json, "enabled", v->st.accel, sizeof v->st.accel);
	}
	else if (!strcmp (id, "mm"))
	{
		if (qmp_json_num (json, "base-memory", &n)) v->st.mem = n;
	}
	else if (!strcmp (id, "nw"))
		qmp_json_str (json, "return", v->st.network, sizeof v->st.network);
	else if (!strcmp (id, "un"))
		qmp_json_str (json, "return", v->st.usernet, sizeof v->st.usernet);
	else if (!strcmp (id, "bs"))
	{
		if (qmp_disk_entry (json, seg, sizeof seg))
		{
			qmp_json_drop (seg, "parent");	// (les compteurs du fichier, avant ceux du disque : pas tenus)
			if (qmp_json_num (seg, "rd_bytes", &n)) v->st.rd = n;
			if (qmp_json_num (seg, "wr_bytes", &n)) v->st.wr = n;
			if (qmp_json_num (seg, "rd_operations", &n)) v->st.rdops = n;
			if (qmp_json_num (seg, "wr_operations", &n)) v->st.wrops = n;
		}
	}
	else if (!strcmp (id, "bk"))
	{
		if (qmp_disk_entry (json, seg, sizeof seg))
		{
			if (qmp_json_num (seg, "virtual-size", &n)) v->st.vsize = n;
			qmp_json_str (seg, "drv", v->st.fmt, sizeof v->st.fmt);
		}
	}
	else if (!strcmp (id, "sd"))
	{
		if (!err)
			request_thumb (v);
	}
	ui_view_dirty (g_details);
}

static void on_qmp_event (const char *name, const char *json, void *data)
{
	(void) json;
	Vm *v = (Vm *) data;
	if (!strcmp (name, "STOP")) v->state = ST_PAUSED;
	else if (!strcmp (name, "RESUME") || !strcmp (name, "RESET")) { if (v->state != ST_STOPPING) v->state = ST_RUNNING; }
	else if (!strcmp (name, "SHUTDOWN")) v->state = ST_STOPPING;
}

static void query_status (Vm *v)
{
	char rep[1024], st[32] = "";
	if (qmp_exec (&v->q, "query-status", 0, rep, sizeof rep, 1500, on_qmp_event, v) != 0)
		return;
	qmp_json_str (rep, "status", st, sizeof st);
	if (!strcmp (st, "paused") || !strcmp (st, "suspended")) v->state = ST_PAUSED;
	else if (!strcmp (st, "shutdown")) v->state = ST_STOPPING;
	else if (v->state != ST_STOPPING) v->state = ST_RUNNING;
}

// une commande -> 0 ; sinon le message est montré
static int vm_cmd (Vm *v, const char *cmd, const char *args)
{
	if (!qmp_ready (&v->q) && v->has_run)
	{
		if (qmp_open (&v->q, v->run.port, 1500) == 0)
			query_status (v);
	}
	if (!qmp_ready (&v->q))
	{
		ui_message ((long) TR ("Machines virtuelles"),
			(long) TR ("La machine ne répond pas sur son port de commande (QMP). Réessayez dans un instant, ou Éteindre pour l'arrêter."), UM_OK);
		return -1;
	}
	char rep[512];
	int r = qmp_exec (&v->q, cmd, args, rep, sizeof rep, 3000, on_qmp_event, v);
	if (r == 0)
		return 0;
	char t[700];
	if (r > 0) snprintf (t, sizeof t, TR ("QEMU a refusé « %s » : %s"), cmd, rep);
	else snprintf (t, sizeof t, TR ("QEMU n'a pas répondu à « %s »."), cmd);
	ui_message ((long) TR ("Machines virtuelles"), (long) t, UM_OK);
	return -1;
}

static void finished (Vm *v)
{
	int st = 0;
	bool reaped = v->mine && vm_reap (v->run.pid, &st);
	(void) reaped;
	vm_run_remove (v->dir);
	qmp_close (&v->q);
	bool early = v->mine && !v->user_stop && now_ms () - v->spawn_ms < 20000;
	v->has_run = false;
	v->mine = false;
	v->user_stop = false;
	v->connect_pending = false;
	v->state = ST_OFF;
	memset (&v->st, 0, sizeof v->st);
	v->st.rd = -1;
	v->st.cpu10 = -1;
	v->st.heap_kb = -1;
	if (early)
		g_crashed = v;
}

// l'état de chaque machine : son .run, son process, sa connexion QMP et ses événements
static void poll_vms ()
{
	long t = now_ms ();
	for (int i = 0; i < g_nvm; i++)
	{
		Vm *v = g_vm[i];
		if (!v->has_run)
		{
			if (vm_run_read (v->dir, &v->run) == 0)	// (lancée par une autre fois de l'app)
			{
				v->has_run = true;
				v->state = ST_STARTING;
				v->next_try = 0;
				v->spawn_ms = t - 60000;
			}
			continue;
		}
		if (!vm_pid_alive (v->run.pid))
		{
			finished (v);
			continue;
		}
		if (!qmp_ready (&v->q) && t >= v->next_try)
		{
			if (qmp_open (&v->q, v->run.port, 1000) == 0)
				query_status (v);
			else
			{
				v->next_try = t + 2000;
				if (v->state == ST_STARTING && t - v->spawn_ms > 15000)
					v->state = ST_RUNNING;		// (sans QMP : on la croit en marche)
			}
		}
		if (qmp_ready (&v->q))
			qmp_pump (&v->q, on_qmp_event, v);
		// démarrée par un double-clic : son écran, dès que QEMU répond (ou au bout de 15 s)
		if (v->connect_pending && (qmp_ready (&v->q) || t - v->spawn_ms > 15000))
		{
			v->connect_pending = false;
			kill (v->run.pid, SIGUSR2);
		}
	}
}

// ---- les actions -------------------------------------------------------------------------------------------------

static bool can (int a, const Vm *v)
{
	bool qemu = g_qemu_ok;
	switch (a)
	{
	case A_NEW: case A_ADD: case A_REFRESH: return true;
	case A_CONNECT: return running (v) && v->state != ST_STOPPING;
	case A_OPEN: return v && (running (v) ? v->state != ST_STOPPING : qemu);
	case A_START: return v && (!running (v) ? qemu : v->state == ST_PAUSED);
	case A_STOP: return running (v) && (v->state == ST_RUNNING || v->state == ST_STARTING);
	case A_OFF: return running (v);
	case A_PAUSE: return running (v) && v->state == ST_RUNNING;
	case A_RESET: return running (v) && v->state == ST_RUNNING;
	case A_INSERT: return v != 0;
	case A_EJECT: return v && v->c.iso[0];
	case A_FLOPPY: return v && v->c.floppy;
	case A_FLOPPY_EJECT: return v && v->c.floppy && v->c.floppy_image[0];
	case A_SETTINGS: return v != 0;
	case A_RENAME: return v && !running (v);
	case A_DELETE: return v && !running (v);
	case A_FOLDER: return v != 0;
	case A_LOG: { if (!v) return false; char p[VM_PATH_MAX + 16]; snprintf (p, sizeof p, "%s/%s", v->dir, VM_LOG); return vm_exists (p); }
	case A_KLOG: { if (!v || v->c.os != VM_OS_KORIN) return false; char p[VM_PATH_MAX + 20]; snprintf (p, sizeof p, "%s/%s", v->dir, VM_KORIN_LOG); return vm_exists (p); }
	}
	return false;
}

static bool check_qemu ()
{
	g_qemu_ok = vm_exists (VM_QEMU_SYSTEM);
	g_img_ok = vm_exists (VM_QEMU_IMG);
	return g_qemu_ok;
}

static void no_qemu ()
{
	ui_message ((long) TR ("Machines virtuelles"),
		(long) TR ("QEMU n'est pas installé : paquet qemu.\nInstallez-le avec Logiciels (ou « pkg install qemu » au Terminal), puis démarrez la machine."), UM_OK);
}

// qemu-img create -f qcow2 <fichier> <taille>G -> true
static bool create_disk (const char *path, int gb, bool quiet)
{
	if (!g_img_ok)
	{
		if (!quiet) no_qemu ();
		return false;
	}
	char size[24], out[1024];
	snprintf (size, sizeof size, "%dG", gb);
	char *argv[] = { (char *) VM_QEMU_IMG, (char *) "create", (char *) "-f", (char *) "qcow2", (char *) path, size, 0 };
	int r = vm_tool (argv, out, sizeof out);
	if (r == 0 && vm_exists (path))
		return true;
	char t[1400];
	snprintf (t, sizeof t, TR ("Le disque %s n'a pas pu être créé (qemu-img : %d).\n%s"), path, r, out);
	ui_message ((long) TR ("Machines virtuelles"), (long) t, UM_OK);
	return false;
}

// les variables UEFI de la machine : une copie de celles d'edk2 (faite à la création, sinon au démarrage)
static bool ensure_efivars (const char *dir)
{
	char dst[VM_PATH_MAX + 16], src[VM_PATH_MAX];
	snprintf (dst, sizeof dst, "%s/%s", dir, VM_EFIVARS);
	if (vm_exists (dst))
		return true;
	snprintf (src, sizeof src, "%s/%s", VM_QEMU_SHARE, VM_UEFI_VARS);
	return vm_copy_file (src, dst) == 0;
}

static void act_start (Vm *v)
{
	if (running (v))
	{
		if (v->state == ST_PAUSED && vm_cmd (v, "cont", 0) == 0)
			status (TR ("La machine reprend."));
		return;
	}
	if (!check_qemu ())
	{
		no_qemu ();
		return;
	}
	vm_config_clamp (&v->c, 0, 0);
	char p[VM_PATH_MAX], t[800];
	// le disque : créé s'il devait l'être (il est dans le dossier de la machine et n'existe pas encore)
	if (v->c.disk[0])
	{
		vm_resolve (v->dir, v->c.disk, p, sizeof p);
		if (!vm_exists (p))
		{
			if (v->c.disk[0] != '/' && v->c.disk_size_gb > 0)
			{
				if (!create_disk (p, v->c.disk_size_gb, false))
					return;
			}
			else
			{
				snprintf (t, sizeof t, TR ("Le disque dur virtuel %s est introuvable. Choisissez-en un autre dans Paramètres."), p);
				ui_message ((long) TR ("Machines virtuelles"), (long) t, UM_OK);
				return;
			}
		}
	}
	if (v->c.iso[0])
	{
		vm_resolve (v->dir, v->c.iso, p, sizeof p);
		if (!vm_exists (p))
		{
			snprintf (t, sizeof t, TR ("L'image du DVD %s est introuvable. Démarrer sans DVD ?"), p);
			if (ui_message ((long) TR ("Machines virtuelles"), (long) t, UM_YESNO) != 1)
				return;
			v->c.iso[0] = 0;
			save_vm (v);
		}
	}
	if (v->c.uefi)
	{
		snprintf (p, sizeof p, "%s/%s", VM_QEMU_SHARE, VM_UEFI_CODE);
		if (!vm_exists (p) || !ensure_efivars (v->dir))
		{
			snprintf (t, sizeof t, TR ("Le micrologiciel UEFI de QEMU manque (%s/%s). Réinstallez le paquet qemu, ou choisissez BIOS dans Paramètres."), VM_QEMU_SHARE, VM_UEFI_CODE);
			ui_message ((long) TR ("Machines virtuelles"), (long) t, UM_OK);
			return;
		}
	}
	// la mémoire libre de l'hôte
	long avail = sysconf (_SC_AVPHYS_PAGES), page = sysconf (_SC_PAGESIZE);
	if (avail > 0 && page > 0)
	{
		long long free_mb = (long long) avail * page / (1024 * 1024);
		if (free_mb < v->c.memory_mb)
		{
			snprintf (t, sizeof t, TR ("L'ordinateur n'a plus que %lld Mo de mémoire libre ; la machine en demande %d. Démarrer quand même ?"), free_mb, v->c.memory_mb);
			if (ui_message ((long) TR ("Machines virtuelles"), (long) t, UM_YESNO) != 1)
				return;
		}
	}
	int port = vm_run_free_port ();
	if (port < 0)
	{
		ui_message ((long) TR ("Machines virtuelles"), (long) TR ("Aucun port de commande (QMP) n'est libre."), UM_OK);
		return;
	}
	struct vm_launch l = { 0, 0, 0, 0, port, hv_available () };
	static char buf[8192];
	char *argv[128];
	if (vm_build_argv (&v->c, v->dir, &l, buf, sizeof buf, argv, 128) < 0)
	{
		ui_message ((long) TR ("Machines virtuelles"), (long) TR ("La ligne de commande de QEMU est trop longue."), UM_OK);
		return;
	}
	char log[VM_PATH_MAX + 16];
	snprintf (log, sizeof log, "%s/%s", v->dir, VM_LOG);
	int pid = 0;
	int r = vm_spawn (argv, log, &pid);
	if (r != 0)
	{
		snprintf (t, sizeof t, TR ("QEMU ne se lance pas (%s) : %s"), VM_QEMU_SYSTEM, strerror (r));
		ui_message ((long) TR ("Machines virtuelles"), (long) t, UM_OK);
		return;
	}
	// la ligne de commande, en tête du journal (QEMU écrit à la suite)
	FILE *f = fopen (log, "a");
	if (f)
	{
		static char line[8192];
		vm_argv_text (argv, line, sizeof line);
		fprintf (f, "# %s\n", line);
		fclose (f);
	}
	v->run.pid = pid;
	v->run.port = port;
	v->run.started = (long) time (0);
	scpy (v->run.dir, v->dir, sizeof v->run.dir);
	vm_run_write (v->dir, &v->run);
	v->has_run = true;
	v->mine = true;
	v->user_stop = false;
	v->spawn_ms = now_ms ();
	v->next_try = v->spawn_ms + 400;
	v->state = ST_STARTING;
	snprintf (t, sizeof t, TR ("« %s » démarre (QEMU, pid %d, port QMP %d)."), v->c.name, pid, port);
	status (t);
}

static void act_stop (Vm *v)
{
	if (vm_cmd (v, "system_powerdown", 0) == 0)
	{
		v->state = ST_STOPPING;
		v->user_stop = true;
		status (TR ("Arrêt demandé au système de la machine (ACPI)."));
	}
}

static void act_off (Vm *v)
{
	char t[400];
	snprintf (t, sizeof t, TR ("Éteindre « %s » sans arrêter son système ?\nCe qui n'est pas enregistré dans la machine sera perdu."), v->c.name);
	if (ui_message ((long) TR ("Éteindre"), (long) t, UM_YESNO) != 1)
		return;
	v->user_stop = true;
	char rep[256];
	if (!qmp_ready (&v->q))
		qmp_open (&v->q, v->run.port, 1000);
	if (!qmp_ready (&v->q) || qmp_exec (&v->q, "quit", 0, rep, sizeof rep, 2000, on_qmp_event, v) < 0)
		kill (v->run.pid, SIGTERM);		// (QMP muet : le process)
	v->state = ST_STOPPING;
	status (TR ("La machine est éteinte."));
}

static void act_reset (Vm *v)
{
	char t[300];
	snprintf (t, sizeof t, TR ("Redémarrer « %s » ? C'est comme le bouton de remise à zéro : ce qui n'est pas enregistré est perdu."), v->c.name);
	if (ui_message ((long) TR ("Redémarrer"), (long) t, UM_YESNO) == 1 && vm_cmd (v, "system_reset", 0) == 0)
		status (TR ("La machine redémarre."));
}

// la fenêtre de QEMU (celle du process de la machine) devant
static void act_connect (Vm *v)
{
	// QEMU démarre sans fenêtre (-display korin,show=off) : SIGUSR2 la montre, ou la remet devant ; la fermer la
	// cache, la machine continue
	char t[300];
	if (kill (v->run.pid, SIGUSR2) != 0)
	{
		snprintf (t, sizeof t, TR ("L'écran de la machine ne s'ouvre pas (QEMU, pid %d) : %s"), v->run.pid, strerror (errno));
		ui_message ((long) TR ("Se connecter"), (long) t, UM_OK);
		return;
	}
	snprintf (t, sizeof t, TR ("L'écran de « %s » est ouvert ; le fermer le cache, la machine continue."), v->c.name);
	status (t);
}

// le DVD de la machine qui tourne : l'image mise (path) ou éjectée (0)
static bool live_medium (Vm *v, const char *path)
{
	char args[VM_PATH_MAX * 2 + 160], q[VM_PATH_MAX * 2 + 4];
	if (path)
	{
		qmp_json_quote (path, q, sizeof q);
		snprintf (args, sizeof args, "{\"device\": \"%s\", \"filename\": %s, \"format\": \"raw\", \"read-only-mode\": \"read-only\"}",
			  vm_cd_device (&v->c), q);
		return vm_cmd (v, "blockdev-change-medium", args) == 0;
	}
	snprintf (args, sizeof args, "{\"device\": \"%s\", \"force\": true}", vm_cd_device (&v->c));
	return vm_cmd (v, "eject", args) == 0;
}

// la disquette de la machine qui tourne (le lecteur A : floppy0) : l'image mise (path), protégée ou non, ou éjectée (0)
static bool live_floppy (Vm *v, const char *path, bool ro)
{
	char args[VM_PATH_MAX * 2 + 160], q[VM_PATH_MAX * 2 + 4];
	if (path)
	{
		qmp_json_quote (path, q, sizeof q);
		snprintf (args, sizeof args, "{\"device\": \"%s\", \"filename\": %s, \"format\": \"raw\", \"read-only-mode\": \"%s\"}",
			  VM_FLOPPY_DEV, q, ro ? "read-only" : "read-write");
		return vm_cmd (v, "blockdev-change-medium", args) == 0;
	}
	snprintf (args, sizeof args, "{\"device\": \"%s\", \"force\": true}", VM_FLOPPY_DEV);
	return vm_cmd (v, "eject", args) == 0;
}

// cur : la disquette d'avant (le dialogue s'ouvre dans son dossier : la suivante est à côté)
static bool choose_floppy (char *out, size_t cap, const char *cur)
{
	char start[VM_PATH_MAX], got[VM_PATH_MAX];
	home_path ("", start, sizeof start);
	if (cur && cur[0] == '/')
	{
		scpy (start, cur, sizeof start);
		char *b = strrchr (start, '/');
		if (b && b > start)
			*b = 0;
		if (!vm_is_dir (start))
			home_path ("", start, sizeof start);
	}
	ui_file_filter ((long) TR ("Images de disquette|*.img;*.ima;*.vfd;*.dsk;*.flp|Tous les fichiers|*"));
	long r = ui_file_open ((long) start, (long) got, sizeof got);
	ui_file_filter (0);
	if (r != 1)
		return false;
	norm_path (got, out, cap);
	// (une disquette : 160 Ko à 2,88 Mo ; une autre taille est sans doute une erreur)
	long long sz = vm_file_size (out);
	if (sz > 0 && (sz < 160 * 1024 || sz > 2880 * 1024))
	{
		char t[400];
		snprintf (t, sizeof t, TR ("Ce fichier fait %lld Ko : ce n'est sans doute pas une image de disquette (de 160 Ko à 2,88 Mo). La mettre quand même ?"), sz / 1024);
		if (ui_message ((long) TR ("Disquette"), (long) t, UM_YESNO) != 1)
			return false;
	}
	return true;
}

static void act_floppy (Vm *v)
{
	char p[VM_PATH_MAX];
	if (!choose_floppy (p, sizeof p, v->c.floppy_image))
		return;
	if (running (v) && !live_floppy (v, p, v->c.floppy_ro))
		return;
	scpy (v->c.floppy_image, p, sizeof v->c.floppy_image);
	if (save_vm (v))
	{
		const char *b = strrchr (p, '/');
		char t[400];
		snprintf (t, sizeof t, TR ("La disquette %s est dans le lecteur A."), b ? b + 1 : p);
		status (t);
	}
}

static void act_floppy_eject (Vm *v)
{
	if (running (v) && !live_floppy (v, 0, false))
		return;
	v->c.floppy_image[0] = 0;
	if (save_vm (v))
		status (TR ("Le lecteur de disquette est vide."));
}

static bool choose_iso (char *out, size_t cap)
{
	char start[VM_PATH_MAX], got[VM_PATH_MAX];
	home_path ("", start, sizeof start);
	ui_file_filter ((long) TR ("Images de disque|*.iso;*.img|Tous les fichiers|*"));
	long r = ui_file_open ((long) start, (long) got, sizeof got);
	ui_file_filter (0);
	if (r != 1)
		return false;
	norm_path (got, out, cap);
	return true;
}

static void act_insert (Vm *v)
{
	char p[VM_PATH_MAX];
	if (!choose_iso (p, sizeof p))
		return;
	if (running (v) && !live_medium (v, p))
		return;
	scpy (v->c.iso, p, sizeof v->c.iso);
	if (save_vm (v))
		status (TR ("L'image est dans le lecteur de DVD."));
}

static void act_eject (Vm *v)
{
	if (running (v) && !live_medium (v, 0))
		return;
	v->c.iso[0] = 0;
	if (save_vm (v))
		status (TR ("Le lecteur de DVD est vide."));
}

// le nom change ; machine arrêtée, rangée dans HOME:/VMs/<ancien nom> : le dossier suit
static bool rename_vm (Vm *v, const char *name)
{
	if (!vm_name_ok (name))
	{
		ui_message ((long) TR ("Renommer"), (long) TR ("Ce nom n'est pas permis : ni « / », ni « : », ni « \\ », ni « * ? \" < > | », 63 octets au plus."), UM_OK);
		return false;
	}
	if (!strcmp (name, v->c.name))
		return true;
	char olddef[VM_PATH_MAX + 70], newdir[VM_PATH_MAX + 70];
	snprintf (olddef, sizeof olddef, "%s/%s", g_base, v->c.name);
	snprintf (newdir, sizeof newdir, "%s/%s", g_base, name);
	bool move = !running (v) && !strcmp (olddef, v->dir) && !vm_exists (newdir);
	char before[VM_NAME_MAX];
	scpy (before, v->c.name, sizeof before);
	scpy (v->c.name, name, sizeof v->c.name);
	if (!save_vm (v))
	{
		scpy (v->c.name, before, sizeof v->c.name);
		return false;
	}
	if (move && rename (v->dir, newdir) == 0)
	{
		bool sel = !strcmp (g_sel, v->dir);
		scpy (v->dir, newdir, sizeof v->dir);
		if (sel)
			scpy (g_sel, v->dir, sizeof g_sel);
	}
	return true;
}

static void act_rename (Vm *v)
{
	char name[VM_NAME_MAX];
	scpy (name, v->c.name, sizeof name);
	if (ui_ask ((long) TR ("Renommer"), (long) TR ("Le nouveau nom de la machine :"), (long) name, sizeof name) != 1)
		return;
	if (rename_vm (v, name))
		status (TR ("La machine est renommée."));
}

static void act_delete (Vm *v)
{
	char t[900], disk[VM_PATH_MAX], sz[32];
	snprintf (t, sizeof t, TR ("Supprimer la machine « %s » ?\nSon réglage (vm.ini), ses variables UEFI et son journal sont effacés."), v->c.name);
	if (ui_message ((long) TR ("Supprimer"), (long) t, UM_YESNO) != 1)
		return;
	vm_resolve (v->dir, v->c.disk, disk, sizeof disk);
	size_t dl = strlen (v->dir);
	bool inside = v->c.disk[0] && !strncmp (disk, v->dir, dl) && disk[dl] == '/' && vm_exists (disk);
	bool wipe = false;
	if (inside)
	{
		size_text (vm_file_size (disk), sz, sizeof sz);
		snprintf (t, sizeof t, TR ("Effacer aussi son disque dur virtuel (%s, %s) ?\nOui : il est effacé, avec ce qu'il contient. Non : il reste dans %s."), disk, sz, v->dir);
		long r = ui_message ((long) TR ("Supprimer"), (long) t, UM_YESNOCANCEL);
		if (r == 0)
			return;
		wipe = r == 1;
	}
	char p[VM_PATH_MAX + 16];
	const char *files[] = { VM_INI, VM_EFIVARS, VM_LOG };
	for (const char *f : files)
	{
		snprintf (p, sizeof p, "%s/%s", v->dir, f);
		unlink (p);
	}
	if (wipe)
		unlink (disk);
	vm_run_remove (v->dir);
	bool gone = rmdir (v->dir) == 0;
	extra_remove (v->dir);
	if (gone) snprintf (t, sizeof t, TR ("« %s » est supprimée."), v->c.name);
	else snprintf (t, sizeof t, TR ("« %s » est supprimée ; son dossier garde d'autres fichiers (%s)."), v->c.name, v->dir);
	status (t);
	g_sel[0] = 0;
	scan_vms ();
}

static void act_add ()
{
	char start[VM_PATH_MAX], got[VM_PATH_MAX], dir[VM_PATH_MAX];
	home_path ("", start, sizeof start);
	if (ui_folder_choose ((long) start, (long) got, sizeof got) != 1)
		return;
	norm_path (got, dir, sizeof dir);
	size_t l = strlen (dir);
	while (l > 1 && dir[l - 1] == '/')
		dir[--l] = 0;
	char ini[VM_PATH_MAX + 8];
	snprintf (ini, sizeof ini, "%s/%s", dir, VM_INI);
	if (!vm_exists (ini))
	{
		ui_message ((long) TR ("Ajouter une machine"), (long) TR ("Ce dossier n'a pas de vm.ini : ce n'est pas une machine virtuelle de Korin."), UM_OK);
		return;
	}
	size_t bl = strlen (g_base);
	if (strncmp (dir, g_base, bl) || dir[bl] != '/' || strchr (dir + bl + 1, '/'))
		extra_add (dir);
	scan_vms ();
	scpy (g_sel, dir, sizeof g_sel);
}

static void wizard ();
static void settings (Vm *v);

static void do_action (int a)
{
	Vm *v = selected ();
	if (!can (a, v))
	{
		if ((a == A_START || a == A_OPEN) && v && !g_qemu_ok)
			no_qemu ();
		return;
	}
	switch (a)
	{
	case A_NEW: wizard (); break;
	case A_ADD: act_add (); break;
	case A_REFRESH: check_qemu (); scan_vms (); poll_vms (); status (""); break;
	case A_CONNECT: act_connect (v); break;
	case A_OPEN:
		if (running (v))
			act_connect (v);
		else
		{
			act_start (v);
			if (running (v))
				v->connect_pending = true;	// (son écran dès que QEMU répond : poll_vms)
		}
		break;
	case A_START: act_start (v); break;
	case A_STOP: act_stop (v); break;
	case A_OFF: act_off (v); break;
	case A_PAUSE: if (vm_cmd (v, "stop", 0) == 0) { v->state = ST_PAUSED; status (TR ("La machine est en pause.")); } break;
	case A_RESET: act_reset (v); break;
	case A_INSERT: act_insert (v); break;
	case A_FLOPPY: act_floppy (v); break;
	case A_FLOPPY_EJECT: act_floppy_eject (v); break;
	case A_EJECT: act_eject (v); break;
	case A_SETTINGS: settings (v); break;
	case A_RENAME: act_rename (v); break;
	case A_DELETE: act_delete (v); break;
	case A_FOLDER: ui_assoc_open ((long) v->dir); break;
	case A_LOG: { char p[VM_PATH_MAX + 16]; snprintf (p, sizeof p, "%s/%s", v->dir, VM_LOG); ui_assoc_open ((long) p); } break;
	case A_KLOG: { char p[VM_PATH_MAX + 20]; snprintf (p, sizeof p, "%s/%s", v->dir, VM_KORIN_LOG); ui_assoc_open ((long) p); } break;
	}
}

// ---- la fenêtre principale ---------------------------------------------------------------------------------------

static long g_tb, g_tNew, g_tStart, g_tStop, g_tOff, g_tPause, g_tConnect, g_tSettings;
static long g_head, g_list, g_actions;
static int g_hot = -1;				// la ligne du volet Actions sous la souris

struct ActRow { int id; const char *text; bool section; };
static ActRow g_rows[32];
static int g_nrows;

static void build_rows ()
{
	Vm *v = selected ();
	g_nrows = 0;
	auto add = [] (int id, const char *t, bool sec) { if (g_nrows < 32) g_rows[g_nrows++] = { id, t, sec }; };
	static char host[64];
	if (gethostname (host, sizeof host) != 0 || !host[0])
		scpy (host, "Korin", sizeof host);
	add (0, host, true);
	add (A_NEW, TR ("Nouvelle machine virtuelle…"), false);
	add (A_ADD, TR ("Ajouter une machine existante…"), false);
	add (A_REFRESH, TR ("Actualiser"), false);
	if (!v)
		return;
	add (0, v->c.name, true);
	add (A_CONNECT, TR ("Se connecter"), false);
	add (A_SETTINGS, TR ("Paramètres…"), false);
	add (A_START, v->state == ST_PAUSED ? TR ("Reprendre") : TR ("Démarrer"), false);
	add (A_STOP, TR ("Arrêter"), false);
	add (A_OFF, TR ("Éteindre"), false);
	add (A_PAUSE, TR ("Suspendre"), false);
	add (A_RESET, TR ("Redémarrer"), false);
	add (A_INSERT, TR ("Insérer un disque (ISO)…"), false);
	add (A_EJECT, TR ("Éjecter le DVD"), false);
	if (v->c.floppy)
	{
		add (A_FLOPPY, v->c.floppy_image[0] ? TR ("Changer de disquette…") : TR ("Insérer une disquette…"), false);
		add (A_FLOPPY_EJECT, TR ("Éjecter la disquette"), false);
	}
	add (A_RENAME, TR ("Renommer…"), false);
	add (A_DELETE, TR ("Supprimer…"), false);
	add (A_FOLDER, TR ("Ouvrir le dossier"), false);
	add (A_LOG, TR ("Journal de QEMU"), false);
	if (v->c.os == VM_OS_KORIN)
		add (A_KLOG, TR ("Journal du noyau"), false);
}

static void actions_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (TJ_SURFACE));
	ui_frame (0, 0, w, h, jet (TJ_LINE));
	Vm *v = selected ();
	long y = 1;
	ui_fill (1, y, w - 2, 30, jet (TJ_SUNKEN));
	ui_text ((long) TR ("Actions"), 12, y + 20, jet (TJ_TEXT1), 14, (long) ui.font_b, 0);
	y += 30;
	for (int i = 0; i < g_nrows; i++)
	{
		const ActRow &r = g_rows[i];
		if (r.section)
		{
			y += 4;
			ui_fill (1, y, w - 2, ROW_H, jet (TJ_FACE));
			ui_text_fit ((long) r.text, 12, y + 18, jet (TJ_TEXT1), 13, (long) ui.font_b, w - 24);
			y += ROW_H + 2;
			continue;
		}
		bool ok = can (r.id, v) || (r.id == A_START && v && !running (v));
		if (i == g_hot && ok)
			ui_rbox (6, y, w - 12, ROW_H - 2, 5, jet (TJ_HOVER), jet (TJ_HOVER));
		unsigned ink = ok ? jet (TJ_TEXT1) : jet (TJ_TEXT3);
		ui_vp_disc (18 * 16, (y + ROW_H / 2 - 1) * 16, 2 * 16 + 8, ok ? jet (TJ_ACCENT) : jet (TJ_TEXT3));
		ui_text_fit ((long) r.text, 28, y + 17, ink, 13, (long) ui.font, w - 36);
		y += ROW_H;
	}
}

static int row_at (long y)
{
	long top = 31;
	for (int i = 0; i < g_nrows; i++)
	{
		long hgt = g_rows[i].section ? ROW_H + 6 : ROW_H;
		if (y >= top && y < top + hgt)
			return g_rows[i].section ? -1 : i;
		top += hgt;
	}
	return -1;
}

static long actions_mouse (long view, long kind, long, long y, long info)
{
	int r = kind == 3 ? -1 : row_at (y);
	if (r != g_hot)
	{
		g_hot = r;
		ui_view_dirty (view);
	}
	ui_w_cursor (view, r >= 0 ? UC_HAND : UC_ARROW);
	if (kind == 1 && r >= 0 && ((info >> 8) & 1))
		g_pending = g_rows[r].id;
	return 0;
}

// ---- le volet de détails : des onglets à la Hyper-V, la miniature de l'écran ----------------------------------------

enum { TAB_SUMMARY, TAB_MEMORY, TAB_CPU, TAB_NET, TAB_DISK, TAB_N };
static const char *const TAB_NAMES[TAB_N] = { "Résumé", "Mémoire", "Processeur", "Réseau", "Disque" };
static int g_tab;				// l'onglet montré
static long g_tabx[TAB_N + 1];			// (leurs bords, pour la souris)
static long g_tab_y0, g_tab_y1;
static long g_thumb_x, g_thumb_y, g_thumb_w, g_thumb_h;	// la place de la miniature (dans la vue)
static long g_thumb_img;			// la miniature (ui_image), 0 : aucune
static char g_thumb_dir[VM_PATH_MAX];		// de quelle machine
static int g_thumb_sw, g_thumb_sh;		// la taille de son écran

static void kv (long x, long y, long w, const char *k, const char *v)
{
	ui_text_fit ((long) k, x, y, jet (TJ_TEXT2), 13, (long) ui.font, 172);
	ui_text_fit ((long) v, x + 178, y, jet (TJ_TEXT1), 13, (long) ui.font, w - 182);
}

static void bytes_or_dash (long long b, char *o, size_t cap)
{
	if (b < 0) scpy (o, "—", cap);
	else size_text (b, o, cap);
}

// l'accélérateur en marche (QMP), sinon celui qui est demandé
static const char *accel_text (const Vm *v)
{
	static char t[96];
	if (running (v) && v->st.accel[0])
	{
		if (!strcmp (v->st.accel, "nvmm")) snprintf (t, sizeof t, TR ("Matérielle : hyperviseur Korin (%s)"), v->st.accel);
		else if (!strcmp (v->st.accel, "tcg")) snprintf (t, sizeof t, TR ("Logicielle : émulation de QEMU (%s)"), v->st.accel);
		else snprintf (t, sizeof t, "%s", v->st.accel);
		return t;
	}
	return v->c.accel_hw ? hv_text (true) : TR ("Logicielle (TCG), choisie");
}

static void cpu_text (const Vm *v, char *o, size_t cap)
{
	const vm_config &c = v->c;
	if (running (v) && v->st.cpu10 >= 0)
		snprintf (o, cap, TR ("%d (%d × %d) ; %d,%d %% de l'ordinateur"), c.cpus * c.cores, c.cpus, c.cores, v->st.cpu10 / 10, v->st.cpu10 % 10);
	else
		snprintf (o, cap, TR ("%d (%d × %d cœur(s))"), c.cpus * c.cores, c.cpus, c.cores);
}

// l'image de la machine (Résumé), ou ce qu'elle est
static void paint_thumb (const Vm *v, long x, long y, long w, long h)
{
	g_thumb_x = x;
	g_thumb_y = y;
	g_thumb_w = w;
	g_thumb_h = h;
	ui_rbox (x, y, w, h, 6, jet (TJ_SUNKEN), jet (TJ_SUNKEN));
	long ih = 0, px = 0, iw = g_thumb_img && !strcmp (g_thumb_dir, v->dir) && running (v) ? uikit_image_size (g_thumb_img, &ih, &px) : 0;
	if (iw > 0 && ih > 0)
	{
		long dw = w - 8, dh = ih * dw / iw;
		if (dh > h - 8) { dh = h - 8; dw = iw * dh / ih; }
		ui_image_draw (g_thumb_img, x + (w - dw) / 2, y + (h - dh) / 2, dw, dh);
		if (v->state == ST_PAUSED)
			ui_text ((long) TR ("En pause"), x + 10, y + h - 10, jet (TJ_WARNING), 13, (long) ui.font_b, 0);
		return;
	}
	const char *t = !running (v) ? TR ("Arrêtée") : v->state == ST_STARTING ? TR ("Démarrage…") : TR ("En attente de l'écran…");
	long tw = ui_text_width ((long) t, 14, (long) ui.font_b);
	ui_text ((long) t, x + (w - tw) / 2, y + h / 2, jet (TJ_TEXT2), 14, (long) ui.font_b, 0);
	const char *hint = !running (v) ? TR ("Double-clic : démarrer et se connecter") : TR ("Double-clic : se connecter");
	tw = ui_text_width ((long) hint, 12, (long) ui.font);
	ui_text ((long) hint, x + (w - tw) / 2, y + h / 2 + 20, jet (TJ_TEXT3), 12, (long) ui.font, 0);
}

// des lignes de texte (HMP) en police fixe, à partir de y -> y de la suite
static long mono_lines (const char *text, long x, long y, long w, long ymax)
{
	const char *p = text;
	while (*p && y < ymax)
	{
		const char *e = strchr (p, '\n');
		size_t n = e ? (size_t) (e - p) : strlen (p);
		char line[200];
		if (n >= sizeof line) n = sizeof line - 1;
		memcpy (line, p, n);
		line[n] = 0;
		for (char *s = line; *s; s++)
			if (*s == '\t') *s = ' ';
		if (line[0])
		{
			ui_text_fit ((long) line, x, y, jet (TJ_TEXT1), 12, (long) ui.font_m, w);
			y += 17;
		}
		if (!e)
			break;
		p = e + 1;
	}
	return y;
}

static void details_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (TJ_SURFACE));
	ui_frame (0, 0, w, h, jet (TJ_LINE));
	g_thumb_w = 0;
	g_tab_y1 = 0;
	long y = 0;
	if (!g_qemu_ok)
	{
		unsigned c = jet (TJ_WARNING);
		ui_rbox (8, 8, w - 16, 30, 6, c, c);
		ui_text_fit ((long) TR ("QEMU n'est pas installé (paquet qemu) : les machines se créent et se règlent, mais ne démarrent pas."),
			18, 28, ui_ink (c), 13, (long) ui.font_b, w - 36);
		y = 38;
	}
	Vm *v = selected ();
	if (!v)
	{
		const char *t = g_nvm ? TR ("Choisissez une machine dans la liste.")
			: TR ("Aucune machine virtuelle. « Nouvelle machine virtuelle… » dans le volet Actions en crée une.");
		ui_text_wrap ((long) t, 16, y + 20, w - 32, jet (TJ_TEXT2), (long) ui.font, 14, 0);
		return;
	}
	const vm_config &c = v->c;
	// l'en-tête : le nom, l'état
	ui_text_fit ((long) c.name, 16, y + 32, jet (TJ_TEXT1), 18, (long) ui.font_b, w - 220);
	unsigned dot = v->state == ST_RUNNING ? jet (TJ_SUCCESS) : v->state == ST_PAUSED || v->state == ST_STARTING
		|| v->state == ST_STOPPING ? jet (TJ_WARNING) : jet (TJ_TEXT3);
	const char *st = state_text (v->state);
	long sw = ui_text_width ((long) st, 13, (long) ui.font);
	ui_vp_disc ((w - sw - 34) * 16, (y + 27) * 16, 5 * 16, dot);
	ui_text ((long) st, w - sw - 22, y + 32, jet (TJ_TEXT2), 13, (long) ui.font, 0);
	// les onglets
	long ty = y + 44, tx = 16;
	g_tab_y0 = ty;
	g_tab_y1 = ty + 30;
	for (int i = 0; i < TAB_N; i++)
	{
		const char *t = TR (TAB_NAMES[i]);
		long tw = ui_text_width ((long) t, 13, (long) (i == g_tab ? ui.font_b : ui.font));
		g_tabx[i] = tx;
		ui_text ((long) t, tx + 8, ty + 20, i == g_tab ? jet (TJ_TEXT1) : jet (TJ_TEXT2), 13, (long) (i == g_tab ? ui.font_b : ui.font), 0);
		if (i == g_tab)
			ui_fill (tx + 4, ty + 27, tw + 8, 3, jet (TJ_ACCENT));
		tx += tw + 24;
	}
	g_tabx[TAB_N] = tx;
	ui_fill (16, ty + 30, w - 32, 1, jet (TJ_LINE));
	y = ty + 30;
	long top = y + 26, L = 22, bottom = h - 8;
	char a[VM_PATH_MAX + 80], b[64], d[64];
	bool on = running (v);
	switch (g_tab)
	{
	case TAB_SUMMARY:
	{
		long th = bottom - top + 12, tw = th * 16 / 10;
		if (tw > (w - 32) / 2) { tw = (w - 32) / 2; th = tw * 10 / 16; }
		paint_thumb (v, 16, y + 10, tw, th);
		long x = 16 + tw + 20, cw = w - x - 16;
		kv (x, top, cw, TR ("Système"), os_text (c.os));
		if (on)
		{
			uptime_text ((long) time (0) - v->run.started, b, sizeof b);
			kv (x, top + L, cw, TR ("Durée de fonctionnement"), b);
		}
		else
			kv (x, top + L, cw, TR ("Créée le"), c.created[0] ? c.created : "—");
		kv (x, top + 2 * L, cw, TR ("Accélération"), accel_text (v));
		cpu_text (v, a, sizeof a);
		kv (x, top + 3 * L, cw, TR ("Processeurs"), a);
		mem_text (c.memory_mb, a, sizeof a);
		kv (x, top + 4 * L, cw, on ? TR ("Mémoire attribuée") : TR ("Mémoire"), a);
		if (c.net) snprintf (a, sizeof a, TR ("NAT, %s"), nic_text (c.nic));
		else scpy (a, TR ("Aucun"), sizeof a);
		kv (x, top + 5 * L, cw, TR ("Réseau"), a);
		if (c.disk[0])
		{
			char p[VM_PATH_MAX], s1[32];
			vm_resolve (v->dir, c.disk, p, sizeof p);
			const char *base = strrchr (p, '/');
			bytes_or_dash (vm_file_size (p), s1, sizeof s1);
			snprintf (a, sizeof a, "%s, %s (%s)", base ? base + 1 : p, s1, bus_text (c.disk_bus));
		}
		else
			scpy (a, TR ("Aucun"), sizeof a);
		kv (x, top + 6 * L, cw, TR ("Disque dur"), a);
		if (c.floppy)				// (la disquette en cours, à la place du dossier)
		{
			const char *fb = strrchr (c.floppy_image, '/');
			kv (x, top + 7 * L, cw, TR ("Disquette (A:)"), c.floppy_image[0] ? (fb ? fb + 1 : c.floppy_image) : TR ("Vide"));
		}
		else
			kv (x, top + 7 * L, cw, TR ("Dossier"), v->dir);
		break;
	}
	case TAB_MEMORY:
	{
		long cw = w - 32;
		mem_text (c.memory_mb, a, sizeof a);
		kv (16, top, cw, TR ("Mémoire de démarrage"), a);
		if (on && v->st.mem > 0) size_text (v->st.mem, a, sizeof a);
		else scpy (a, on ? TR ("(en attente de QEMU)") : "—", sizeof a);
		kv (16, top + L, cw, TR ("Mémoire attribuée"), a);
		if (on && v->st.heap_kb >= 0) size_text (v->st.heap_kb * 1024, a, sizeof a);
		else scpy (a, "—", sizeof a);
		kv (16, top + 2 * L, cw, TR ("Mémoire du process QEMU"), a);
		long avail = sysconf (_SC_AVPHYS_PAGES), page = sysconf (_SC_PAGESIZE);
		mem_text (g_host_mb, b, sizeof b);
		if (avail > 0 && page > 0) size_text ((long long) avail * page, d, sizeof d);
		else scpy (d, "?", sizeof d);
		snprintf (a, sizeof a, TR ("%s, dont %s libres"), b, d);
		kv (16, top + 3 * L, cw, TR ("Mémoire de l'ordinateur"), a);
		break;
	}
	case TAB_CPU:
	{
		long cw = w - 32;
		snprintf (a, sizeof a, TR ("%d (%d processeur(s) × %d cœur(s))"), c.cpus * c.cores, c.cpus, c.cores);
		kv (16, top, cw, TR ("Processeurs virtuels"), a);
		if (on && v->st.cpu10 >= 0) snprintf (a, sizeof a, TR ("%d,%d %% de l'ordinateur (%d cœur(s))"), v->st.cpu10 / 10, v->st.cpu10 % 10, g_host_cores);
		else scpy (a, on ? TR ("(mesure en cours)") : "—", sizeof a);
		kv (16, top + L, cw, TR ("Utilisation"), a);
		if (on && v->st.threads > 0) snprintf (a, sizeof a, "%d", v->st.threads);
		else scpy (a, "—", sizeof a);
		kv (16, top + 2 * L, cw, TR ("Threads de QEMU"), a);
		kv (16, top + 3 * L, cw, TR ("Accélération"), accel_text (v));
		kv (16, top + 4 * L, cw, TR ("Hyperviseur Korin"), hv_text (true));
		if (on) snprintf (a, sizeof a, TR ("pid %d, port de commande (QMP) %d%s"), v->run.pid, v->run.port, qmp_ready (&v->q) ? "" : TR (", pas connecté"));
		else scpy (a, "—", sizeof a);
		kv (16, top + 5 * L, cw, TR ("Process"), a);
		break;
	}
	case TAB_NET:
	{
		long cw = w - 32;
		kv (16, top, cw, TR ("Carte"), c.net ? nic_text (c.nic) : TR ("Aucune"));
		kv (16, top + L, cw, TR ("Mode"), c.net ? TR ("NAT : la machine sort par la connexion de Korin") : TR ("Pas de réseau"));
		if (!c.net)
			break;
		kv (16, top + 2 * L, cw, TR ("Adresse de la machine"), TR ("10.0.2.15 (donnée par le DHCP de QEMU), passerelle 10.0.2.2, DNS 10.0.2.3"));
		long yy = top + 3 * L + 6;
		if (on && v->st.usernet[0])
		{
			ui_text ((long) TR ("Connexions (info usernet)"), 16, yy, jet (TJ_TEXT2), 13, (long) ui.font_b, 0);
			yy = mono_lines (v->st.usernet, 16, yy + 20, w - 32, bottom);
		}
		if (on && v->st.network[0] && yy + 40 < bottom)
		{
			ui_text ((long) TR ("Cartes (info network)"), 16, yy + 6, jet (TJ_TEXT2), 13, (long) ui.font_b, 0);
			mono_lines (v->st.network, 16, yy + 26, w - 32, bottom);
		}
		break;
	}
	case TAB_DISK:
	{
		long cw = w - 32;
		if (c.disk[0])
		{
			char p[VM_PATH_MAX];
			vm_resolve (v->dir, c.disk, p, sizeof p);
			kv (16, top, cw, TR ("Fichier"), p);
			snprintf (a, sizeof a, "%s, %s", on && v->st.fmt[0] ? v->st.fmt : vm_disk_format (p), bus_text (c.disk_bus));
			kv (16, top + L, cw, TR ("Format et bus"), a);
			if (on && v->st.vsize > 0) size_text (v->st.vsize, a, sizeof a);
			else snprintf (a, sizeof a, TR ("%d Go"), c.disk_size_gb);
			kv (16, top + 2 * L, cw, TR ("Taille du disque"), a);
			bytes_or_dash (vm_file_size (p), a, sizeof a);
			kv (16, top + 3 * L, cw, TR ("Taille du fichier"), a);
			if (on && v->st.rd >= 0)
			{
				size_text (v->st.rd, b, sizeof b);
				size_text (v->st.wr, d, sizeof d);
				snprintf (a, sizeof a, TR ("%s lus (%lld lectures), %s écrits (%lld écritures)"), b, v->st.rdops, d, v->st.wrops);
			}
			else
				scpy (a, "—", sizeof a);
			kv (16, top + 4 * L, cw, TR ("Depuis le démarrage"), a);
		}
		else
			kv (16, top, cw, TR ("Disque dur"), TR ("Aucun"));
		if (c.iso[0]) scpy (a, c.iso, sizeof a);
		else scpy (a, TR ("Vide"), sizeof a);
		kv (16, top + 5 * L, cw, TR ("DVD"), a);
		if (c.floppy)
		{
			if (c.floppy_image[0]) snprintf (a, sizeof a, "%s%s%s", c.floppy_image, c.floppy_ro ? " " : "", c.floppy_ro ? TR ("(protégée en écriture)") : "");
			else scpy (a, TR ("Vide"), sizeof a);
			kv (16, top + 6 * L, cw, TR ("Disquette (A:)"), a);
		}
		break;
	}
	}
}

// la souris : un onglet ; un double-clic sur la miniature (se connecter, ou démarrer puis se connecter)
static long details_mouse (long view, long kind, long x, long y, long info)
{
	if (kind != 1 || !((info >> 8) & 1))
		return 0;
	if (g_tab_y1 && y >= g_tab_y0 && y < g_tab_y1)
		for (int i = 0; i < TAB_N; i++)
			if (x >= g_tabx[i] && x < g_tabx[i + 1] && g_tab != i)
			{
				g_tab = i;
				ui_view_dirty (view);
				return 0;
			}
	if ((info & 0xFF) >= 2 && g_thumb_w && x >= g_thumb_x && x < g_thumb_x + g_thumb_w && y >= g_thumb_y
	    && y < g_thumb_y + g_thumb_h)
		g_pending = A_OPEN;
	return 0;
}

static void fill_row (const Vm *v, char *row, size_t cap)
{
	char mem[32], up[32] = "";
	mem_text (v->c.memory_mb, mem, sizeof mem);
	if (running (v))
		uptime_text ((long) time (0) - v->run.started, up, sizeof up);
	snprintf (row, cap, "%s\t%s\t%d\t%s\t%s\t%s", v->c.name, state_text (v->state), v->c.cpus * v->c.cores, mem, up, os_text (v->c.os));
}

static int g_rows_shown = -1;
static void refresh_list ()
{
	char row[300];
	int sel = -1;
	if (g_rows_shown != g_nvm)
	{
		ui_list_clear (g_list);
		for (int i = 0; i < g_nvm; i++)
		{
			fill_row (g_vm[i], row, sizeof row);
			ui_list_add (g_list, (long) row, i);
		}
		g_rows_shown = g_nvm;
	}
	else
		for (int i = 0; i < g_nvm; i++)
		{
			fill_row (g_vm[i], row, sizeof row);
			long d = 0;
			const char *old = (const char *) uikit_list_get (g_list, i, &d);
			if (!old || strcmp (old, row))
				ui_list_set (g_list, i, (long) row);
		}
	for (int i = 0; i < g_nvm; i++)
		if (!strcmp (g_vm[i]->dir, g_sel))
			sel = i;
	if (sel < 0 && g_nvm)
	{
		sel = 0;
		scpy (g_sel, g_vm[0]->dir, sizeof g_sel);
	}
	if (sel < 0)
		g_sel[0] = 0;
	if (ui_w_get_value (g_list) != sel)
		ui_w_set_value (g_list, sel);
	ui_w_draw (g_list);
}

static const char MENUS[] =
	"MFichier\n"
	"I1\tNouvelle machine virtuelle…\tCtrl+N\n"
	"I2\tAjouter une machine existante…\n"
	"-\n"
	"I3\tActualiser\tF5\n"
	"MMachine\n"
	"I10\tSe connecter\tCtrl+E\n"
	"I18\tParamètres…\tCtrl+P\n"
	"-\n"
	"I11\tDémarrer / Reprendre\tCtrl+D\n"
	"I12\tArrêter\n"
	"I13\tÉteindre\n"
	"I14\tSuspendre\n"
	"I15\tRedémarrer\n"
	"-\n"
	"I16\tInsérer un disque (ISO)…\n"
	"I17\tÉjecter le DVD\n"
	"I26\tInsérer / changer de disquette…\tCtrl+F\n"
	"I27\tÉjecter la disquette\n"
	"-\n"
	"I19\tRenommer…\tF2\n"
	"I20\tSupprimer…\n"
	"-\n"
	"I21\tOuvrir le dossier\n"
	"I22\tJournal de QEMU\n"
	"I23\tJournal du noyau (Korin OS)\n";

static long g_menu_sig = -1;
static void refresh_actions ()
{
	Vm *v = selected ();
	build_rows ();
	g_hot = -1;
	ui_view_dirty (g_actions);
	ui_view_dirty (g_details);
	ui_w_enable (g_tStart, can (A_START, v) || (v && !running (v)));
	ui_w_enable (g_tStop, can (A_STOP, v));
	ui_w_enable (g_tOff, can (A_OFF, v));
	ui_w_enable (g_tPause, can (A_PAUSE, v));
	ui_w_enable (g_tConnect, can (A_CONNECT, v));
	ui_w_enable (g_tSettings, can (A_SETTINGS, v));
	static const int ids[] = { A_CONNECT, A_START, A_STOP, A_OFF, A_PAUSE, A_RESET, A_INSERT, A_EJECT, A_SETTINGS,
				   A_RENAME, A_DELETE, A_FOLDER, A_LOG, A_KLOG, A_FLOPPY, A_FLOPPY_EJECT };
	long pairs[2 * 16], sig = 0;
	for (int i = 0; i < 16; i++)
	{
		bool ok = can (ids[i], v) || (ids[i] == A_START && v && !running (v));
		pairs[2 * i] = ids[i];
		pairs[2 * i + 1] = ok ? 0 : UMS_DISABLED;
		sig = sig * 2 + ok;
	}
	if (sig != g_menu_sig)
	{
		ui_menu_states ((long) pairs, 16);
		g_menu_sig = sig;
	}
}

static void refresh_all ()
{
	refresh_list ();
	refresh_actions ();
}

static long lay_out (long w, long h)
{
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	ui_w_move (g_tb, 8, 6, w - FRAME_CAP_W - 16, 0);
	long top = 52, ax = w - ACT_W - 10, lw = ax - 20;
	long bottom = h - 30;
	ui_w_move (g_head, 12, top, lw, 22);
	long lh = (bottom - top - 30) * 45 / 100;
	if (lh < 120) lh = 120;
	ui_w_move (g_list, 10, top + 26, lw, lh);
	ui_w_move (g_details, 10, top + 34 + lh, lw, bottom - (top + 34 + lh));
	ui_w_move (g_actions, ax, top, ACT_W, bottom - top);
	ui_w_move (g_status, 12, h - 26, w - 24, 22);
	ui_w_draw (0);
	ui_view_dirty (g_actions);
	ui_view_dirty (g_details);
	ui_view_flush ();
	ui_update_all ();
	return 0;
}

static void context_menu ()
{
	Vm *v = selected ();
	if (!v)
		return;
	static const int all[] = { A_CONNECT, A_START, A_STOP, A_OFF, A_PAUSE, A_RESET, -1, A_SETTINGS, A_INSERT, A_EJECT,
				   A_FLOPPY, A_FLOPPY_EJECT, A_RENAME, A_DELETE };
	int ids[sizeof all / sizeof all[0]], nid = 0;
	for (int id : all)
		if ((id != A_FLOPPY && id != A_FLOPPY_EJECT) || v->c.floppy)	// (la disquette : s'il y a un lecteur)
			ids[nid++] = id;
	static char items[1024];
	size_t n = 0;
	for (int k = 0; k < nid; k++)
	{
		int id = ids[k];
		const char *t = "-";
		for (int i = 0; id > 0 && i < g_nrows; i++)
			if (g_rows[i].id == id && !g_rows[i].section)
				t = g_rows[i].text;
		bool ok = id < 0 || can (id, v) || (id == A_START && !running (v));
		n += (size_t) snprintf (items + n, sizeof items - n, "%s%s", ok ? "" : "\x01", t) + 1;
	}
	items[n] = 0;
	long mx = ui_ev_field (&ui, EV_X), my = ui_ev_field (&ui, EV_Y);
	long r = ui_popup_local (mx, my, (long) items, 240);
	if (r >= 0 && r < nid && ids[r] > 0)
		do_action (ids[r]);
}

// ---- l'assistant « Nouvelle machine virtuelle » ------------------------------------------------------------------

enum { WZ_W = 800, WZ_H = 560, WZ_X = 236, WZ_PAGES = 9, WZ_TOP = 100 };
static const char *const WZ_STEPS[WZ_PAGES] = {
	"Nom et emplacement", "Système et micrologiciel", "Mémoire", "Processeurs", "Réseau", "Disque dur virtuel",
	"Installation", "Son et affichage", "Résumé",
};
static const char *const WZ_HELP[WZ_PAGES] = {
	"Donnez un nom à la machine. Elle est rangée dans un dossier de ce nom, avec son disque et ses réglages.",
	"Le type de système choisit des réglages adaptés pour les pages suivantes. Le micrologiciel ne se change plus guère une fois le système installé.",
	"La mémoire que la machine reçoit au démarrage. Elle est prise à l'ordinateur tant que la machine tourne.",
	"Le nombre de processeurs virtuels et de cœurs de chacun. Leur total ne dépasse pas les cœurs de l'ordinateur.",
	"La carte réseau de la machine. En NAT, la machine sort par la connexion de Korin et n'est pas visible du réseau.",
	"Le disque dur de la machine : un fichier qcow2 qui grandit à mesure qu'il se remplit, un disque existant, ou aucun pour l'instant.",
	"Le système s'installe depuis une image de DVD (ISO), montée dans le lecteur de la machine.",
	"La carte son et la carte graphique de la machine. La tablette USB fait suivre la souris sans la capturer.",
	"Vérifiez les réglages, puis Terminer : le dossier, le réglage (vm.ini) et le disque sont créés.",
};

struct Wizard
{
	long dlg, steps, title, help, page[WZ_PAGES];
	long prev, next, finish;
	int cur;
	// les widgets
	long name, loc, locBrowse, folderNote;
	long osLinux, osWin, osOther, osKorin, osDos, osWin9x, fwBios, fwUefi, fwNote, machine;
	long fdDrive, fdPath, fdBrowse;
	long memNum, memSlider, memNote;
	long cpus, cores, cpuNote, accel, accelNote;
	long netNone, netNat, nic;
	long dkNew, dkOld, dkNone, dkSize, dkPath, dkBrowse, dkBus;
	long isoYes, isoNo, isoPath, isoBrowse;
	long sound, display, tablet;
	long summary, startAfter;
	int memMax;
	// Korin OS : la page « Système Korin » (à la place du disque) et celle de l'installation
	long kPage, kInst, kList, kToggle, kAll, kNone, kFree, kNote, kBoot, kAdmin;
	bool kScanned, kBootOk;
	struct kimg_boot boot;
	char bootErr[400];
};
static Wizard W;
static struct kimg_item g_kit[KIMG_ITEMS_MAX];	// ce que l'on peut cocher (apps, /devtools, autres dossiers)
static int g_nkit;
static long long g_kbase;			// le système de base (bin, sbin, sys, lib, res, etc)

static const char *const WZ_KSTEPS[2] = { "Système Korin", "Installation" };
static const char *const WZ_KHELP[2] = {
	"Une copie du système qui tourne, sans vos fichiers ni vos comptes. Cochez les logiciels à recopier aussi.",
	"Rien à installer : la machine démarre directement sur la copie de Korin OS, comme un ordinateur neuf.",
};

static bool wz_korin () { return W.osKorin && ui_w_get_value (W.osKorin) != 0; }

// la mémoire du curseur : par 4 Mo jusqu'à 64, par 16 jusqu'à 512, puis par 64
static long mem_round (long m)
{
	long step = m <= 64 ? 4 : m <= 512 ? 16 : 64;
	m = (m + step / 2) / step * step;
	return m < 16 ? 16 : m;
}

static int mem_max ()
{
	int m = g_host_mb > 1024 ? g_host_mb - 512 : g_host_mb / 2;
	if (m < 64) m = 64;
	return m / 64 * 64;
}

static void wz_folder (char *out, size_t cap)
{
	const char *loc = (const char *) ui_w_get_text (W.loc), *name = (const char *) ui_w_get_text (W.name);
	char l[VM_PATH_MAX];
	norm_path (loc && *loc ? loc : g_base, l, sizeof l);
	size_t n = strlen (l);
	while (n > 1 && l[n - 1] == '/')
		l[--n] = 0;
	snprintf (out, cap, "%s/%s", l, name ? name : "");
}

static void wz_note_folder ()
{
	char d[VM_PATH_MAX], t[VM_PATH_MAX + 80];
	wz_folder (d, sizeof d);
	snprintf (t, sizeof t, TR ("La machine sera rangée dans %s"), d);
	ui_w_set_text (W.folderNote, (long) t);
}

static void wz_cpu_note ()
{
	char t[200];
	long n = ui_w_get_value (W.cpus) * ui_w_get_value (W.cores);
	snprintf (t, sizeof t, TR ("Soit %ld processeur(s) logique(s) ; l'ordinateur a %d cœur(s)."), n, g_host_cores);
	ui_w_set_text (W.cpuNote, (long) t);
}

static void wz_mem_note ()
{
	char t[300];
	snprintf (t, sizeof t, TR ("L'ordinateur a %d Mo de mémoire ; une machine en reçoit %d Mo au plus, pour laisser de la place à Korin."), g_host_mb, W.memMax);
	ui_w_set_text (W.memNote, (long) t);
}

static void wz_enable ()
{
	int dk = ui_w_get_value (W.dkNew) ? 0 : ui_w_get_value (W.dkOld) ? 1 : 2;
	ui_w_enable (W.dkSize, dk == 0);
	ui_w_enable (W.dkPath, dk == 1);
	ui_w_enable (W.dkBrowse, dk == 1);
	ui_w_enable (W.dkBus, dk != 2);
	bool iso = ui_w_get_value (W.isoYes) != 0;
	ui_w_enable (W.isoPath, iso);
	ui_w_enable (W.isoBrowse, iso);
	ui_w_enable (W.nic, ui_w_get_value (W.netNat) != 0);
	bool k = wz_korin ();				// (Korin OS : UEFI seulement, sur q35)
	ui_w_enable (W.fwBios, !k);
	ui_w_enable (W.machine, !k);
	bool fd = ui_w_get_value (W.fdDrive) != 0;
	ui_w_enable (W.fdPath, fd);
	ui_w_enable (W.fdBrowse, fd);
}

// le préréglage d'un type de système dans les pages qui suivent
static void wz_preset (int os)
{
	vm_config c;
	memset (&c, 0, sizeof c);
	vm_config_preset (&c, os);
	vm_config_clamp (&c, W.memMax, g_host_cores);
	ui_w_set_value (W.fwBios, !c.uefi);
	ui_w_set_value (W.fwUefi, c.uefi);
	ui_w_set_value (W.memNum, c.memory_mb);
	ui_w_set_value (W.memSlider, c.memory_mb);
	ui_w_set_value (W.cpus, c.cpus);
	ui_w_set_value (W.cores, c.cores);
	ui_w_set_value (W.nic, c.nic);
	ui_w_set_value (W.dkSize, c.disk_size_gb);
	ui_w_set_value (W.dkBus, c.disk_bus);
	ui_w_set_value (W.sound, c.sound);
	ui_w_set_value (W.display, c.display);
	ui_w_set_value (W.tablet, c.tablet);
	ui_w_set_value (W.machine, c.machine);
	ui_w_set_value (W.fdDrive, c.floppy);
	wz_cpu_note ();
}

static int wz_os ()
{
	return wz_korin () ? VM_OS_KORIN : ui_w_get_value (W.osWin) ? VM_OS_WINDOWS : ui_w_get_value (W.osLinux) ? VM_OS_LINUX
		: ui_w_get_value (W.osDos) ? VM_OS_DOS : ui_w_get_value (W.osWin9x) ? VM_OS_WIN9X : VM_OS_OTHER;
}

// la configuration des pages -> c ; dir : le dossier ; *disk : 0 créer, 1 existant, 2 aucun
static void wz_collect (vm_config *c, char *dir, size_t cap, int *disk, int *start)
{
	const char *name = (const char *) ui_w_get_text (W.name);
	vm_config_init (c, name ? name : "", wz_os ());
	wz_folder (dir, cap);
	c->uefi = ui_w_get_value (W.fwUefi) != 0;
	c->memory_mb = (int) ui_w_get_value (W.memNum);
	c->cpus = (int) ui_w_get_value (W.cpus);
	c->cores = (int) ui_w_get_value (W.cores);
	c->accel_hw = ui_w_get_value (W.accel) != 0;
	c->net = ui_w_get_value (W.netNat) != 0;
	c->nic = (int) ui_w_get_value (W.nic);
	*disk = ui_w_get_value (W.dkNew) ? 0 : ui_w_get_value (W.dkOld) ? 1 : 2;
	c->disk_bus = (int) ui_w_get_value (W.dkBus);
	c->disk_size_gb = (int) ui_w_get_value (W.dkSize);
	if (*disk == 0)
		scpy (c->disk, "disk.qcow2", sizeof c->disk);
	else if (*disk == 1)
	{
		norm_path ((const char *) ui_w_get_text (W.dkPath), c->disk, sizeof c->disk);
		long long s = vm_file_size (c->disk);
		c->disk_size_gb = s > 0 ? (int) ((s + (1ll << 30) - 1) >> 30) : 0;
	}
	else
	{
		c->disk[0] = 0;
		c->disk_size_gb = 0;
	}
	if (ui_w_get_value (W.isoYes))
		norm_path ((const char *) ui_w_get_text (W.isoPath), c->iso, sizeof c->iso);
	if (c->os == VM_OS_KORIN)			// (le disque : la copie du système, faite à Terminer)
	{
		*disk = 3;
		c->uefi = 1;
		c->disk_bus = VM_BUS_NVME;
		scpy (c->disk, "disk.qcow2", sizeof c->disk);
		c->disk_size_gb = 0;
		c->iso[0] = 0;
	}
	c->sound = (int) ui_w_get_value (W.sound);
	c->display = (int) ui_w_get_value (W.display);
	c->tablet = ui_w_get_value (W.tablet) != 0;
	c->machine = c->os == VM_OS_KORIN ? VM_MACH_Q35 : (int) ui_w_get_value (W.machine);
	c->floppy = c->os != VM_OS_KORIN && ui_w_get_value (W.fdDrive) != 0;
	if (c->floppy)
		norm_path ((const char *) ui_w_get_text (W.fdPath), c->floppy_image, sizeof c->floppy_image);
	vm_config_clamp (c, W.memMax, g_host_cores);
	if (start)
		*start = ui_w_get_value (W.startAfter) != 0;
}

static void wz_summary ()
{
	vm_config c;
	char dir[VM_PATH_MAX], mem[32];
	int disk = 0, start = 0;
	wz_collect (&c, dir, sizeof dir, &disk, &start);
	static char t[3000];
	mem_text (c.memory_mb, mem, sizeof mem);
	char dk[VM_PATH_MAX + 80];
	if (disk == 0) snprintf (dk, sizeof dk, TR ("nouveau, %d Go (qcow2, grandit à la demande), %s"), c.disk_size_gb, bus_text (c.disk_bus));
	else if (disk == 1) snprintf (dk, sizeof dk, "%s, %s", c.disk, bus_text (c.disk_bus));
	else if (disk == 3)
	{
		long long sel = 0;
		int n = 0;
		for (int i = 0; i < g_nkit; i++)
			if (g_kit[i].checked) { sel += g_kit[i].bytes; n++; }
		snprintf (dk, sizeof dk, TR ("copie du système qui tourne (%lld Mo) et de %d logiciel(s) (%lld Mo), %ld Go libres, NVMe"),
			  g_kbase >> 20, n, sel >> 20, ui_w_get_value (W.kFree));
	}
	else scpy (dk, TR ("aucun"), sizeof dk);
	char net[64];
	if (c.net) snprintf (net, sizeof net, TR ("NAT, %s"), nic_text (c.nic));
	else scpy (net, TR ("aucun"), sizeof net);
	char fd[VM_PATH_MAX + 40];
	if (!c.floppy) scpy (fd, TR ("aucun lecteur"), sizeof fd);
	else if (c.floppy_image[0]) snprintf (fd, sizeof fd, TR ("A: %s (démarrage)"), c.floppy_image);
	else scpy (fd, TR ("A: vide"), sizeof fd);
	snprintf (t, sizeof t,
		"%s : %s\n%s : %s\n%s : %s, %s, %s\n%s : %s\n%s : %d × %d = %d\n%s : %s\n%s : %s\n%s : %s\n%s : %s\n%s : %s\n%s : %s\n%s : %s%s\n",
		TR ("Nom"), c.name, TR ("Dossier"), dir, TR ("Système"), os_text (c.os), c.uefi ? "UEFI" : "BIOS", machine_text (c.machine),
		TR ("Mémoire"), mem, TR ("Processeurs"), c.cpus, c.cores, c.cpus * c.cores,
		TR ("Accélération"), c.accel_hw ? TR ("matérielle (hyperviseur Korin), repli logiciel") : TR ("logicielle (TCG)"),
		TR ("Réseau"), net, TR ("Disque dur"), dk, TR ("DVD"), c.iso[0] ? c.iso : TR ("vide (installer plus tard)"),
		TR ("Disquette"), fd, TR ("Son"), sound_text (c.sound), TR ("Affichage"), display_text (c.display),
		c.tablet ? TR (", tablette USB") : "");
	ui_w_set_text (W.summary, (long) t);
}

// ---- Korin OS : ce qui se recopie ----

static long long k_selected (int *count)
{
	long long t = 0;
	int n = 0;
	for (int i = 0; i < g_nkit; i++)
		if (g_kit[i].checked) { t += g_kit[i].bytes; n++; }
	if (count) *count = n;
	return t;
}

// le volume qui recevra le disque : le dossier choisi, ou le premier de ses parents qui existe
static long long k_host_free ()
{
	char d[VM_PATH_MAX];
	wz_folder (d, sizeof d);
	for (;;)
	{
		if (vm_exists (d))
			return kimg_free_bytes (d);
		char *s = strrchr (d, '/');
		if (!s || s == d)
			return kimg_free_bytes ("/");
		*s = 0;
	}
}

static void k_note ()
{
	int n = 0;
	long long sel = k_selected (&n), content = g_kbase + sel + (8ll << 20);
	long long disk = content + content / 16 + (ui_w_get_value (W.kFree) << 30) + (64ll << 20);
	long long hf = k_host_free ();
	char a[32], b[32], c1[32], d1[32], e[32], t[900];
	size_text (g_kbase, a, sizeof a);
	size_text (sel, b, sizeof b);
	size_text (disk, c1, sizeof c1);
	size_text (content + content / 16, d1, sizeof d1);
	if (hf >= 0) size_text (hf, e, sizeof e); else scpy (e, TR ("inconnue"), sizeof e);
	snprintf (t, sizeof t, TR ("Système de base : %s ; %d logiciel(s) coché(s) : %s.\nDisque de la machine : %s (qcow2 : le fichier ne prend que ce qui est écrit, ≈ %s). Place libre ici : %s."),
		  a, n, b, c1, d1, e);
	ui_w_set_text (W.kNote, (long) t);
}

static void k_boot_check ()
{
	kimg_boot_release (&W.boot);
	W.kBootOk = kimg_find_boot ("/", &W.boot, W.bootErr, sizeof W.bootErr) == 0;
	char t[600];
	if (W.kBootOk)
		snprintf (t, sizeof t, TR ("Démarrage : le chargeur, le noyau et l'initrd de %s."), W.boot.where);
	else
		scpy (t, W.bootErr, sizeof t);
	ui_w_set_text (W.kBoot, (long) t);
	ui_w_show (W.kAdmin, !W.kBootOk && getuid () != 0);
}

static void k_fill_list ()
{
	ui_list_clear (W.kList);
	for (int i = 0; i < g_nkit; i++)
	{
		char row[400], sz[32];
		size_text (g_kit[i].bytes, sz, sizeof sz);
		snprintf (row, sizeof row, "\t%s\t%s\t/%s", g_kit[i].label, sz, g_kit[i].rel);
		ui_list_add (W.kList, (long) row, i);
	}
	ui_w_draw (W.kList);
}

// la case de la première colonne
static long k_cell (long list, long row, long col, long x, long y, long w, long h, long sel)
{
	(void) list; (void) w; (void) sel;
	if (col != 0 || row < 0 || row >= g_nkit)
		return 0;
	long bx = x + 8, by = y + (h - 16) / 2;
	if (g_kit[row].checked)
	{
		ui_rbox (bx, by, 16, 16, 4, jet (TJ_ACCENT), jet (TJ_ACCENT));
		unsigned ink = jet (TJ_ACCENT_INK);
		ui_vp_line ((bx + 4) * 16, (by + 8) * 16, (bx + 7) * 16, (by + 11) * 16, 2 * 16, ink);
		ui_vp_line ((bx + 7) * 16, (by + 11) * 16, (bx + 12) * 16, (by + 5) * 16, 2 * 16, ink);
	}
	else
	{
		ui_rbox (bx, by, 16, 16, 4, jet (TJ_LINE_STRONG), jet (TJ_LINE_STRONG));
		ui_rbox (bx + 1, by + 1, 14, 14, 3, jet (TJ_SURFACE), jet (TJ_SURFACE));
	}
	return 1;
}

static void k_scan ()
{
	ui_w_set_text (W.kNote, (long) TR ("Lecture des tailles du système…"));
	ui_w_draw (W.kNote);
	ui_update_all ();
	g_nkit = kimg_scan ("/", g_kit, KIMG_ITEMS_MAX, &g_kbase);
	W.kScanned = true;
	k_fill_list ();
	k_boot_check ();
	k_note ();
}

static void k_set_all (int v)
{
	for (int i = 0; i < g_nkit; i++)
		g_kit[i].checked = v;
	ui_w_draw (W.kList);
	k_note ();
}

static void k_toggle ()
{
	long r = ui_w_get_value (W.kList);
	if (r < 0 || r >= g_nkit)
		return;
	g_kit[r].checked = !g_kit[r].checked;
	ui_w_draw (W.kList);
	k_note ();
}

static void wz_steps_names ()
{
	bool k = wz_korin ();
	ui_list_set (W.steps, 5, (long) TR (k ? WZ_KSTEPS[0] : WZ_STEPS[5]));
	ui_list_set (W.steps, 6, (long) TR (k ? WZ_KSTEPS[1] : WZ_STEPS[6]));
	ui_w_draw (W.steps);
}

static void wz_show (int n)
{
	W.cur = n;
	bool k = wz_korin ();
	for (int i = 0; i < WZ_PAGES; i++)
		ui_w_show (W.page[i], i == n && !(k && (i == 5 || i == 6)));
	ui_w_show (W.kPage, k && n == 5);
	ui_w_show (W.kInst, k && n == 6);
	bool alt = k && (n == 5 || n == 6);
	ui_w_set_text (W.title, (long) TR (alt ? WZ_KSTEPS[n - 5] : WZ_STEPS[n]));
	ui_w_set_text (W.help, (long) TR (alt ? WZ_KHELP[n - 5] : WZ_HELP[n]));
	ui_w_set_value (W.steps, n);
	ui_w_enable (W.prev, n > 0);
	ui_w_enable (W.next, n < WZ_PAGES - 1);
	if (n == WZ_PAGES - 1)
		wz_summary ();
	ui_fill (WZ_X - 8, 0, WZ_W - WZ_X + 8, WZ_H - 56, jet (TJ_FACE));
	ui_w_draw (0);
	ui_update_all ();
	if (k && n == 5 && !W.kScanned)
		k_scan ();
}

// la page courante peut-elle être quittée ? (sinon le message est montré)
static bool wz_valid (int n)
{
	char t[600];
	if (n == 0)
	{
		const char *name = (const char *) ui_w_get_text (W.name);
		if (!vm_name_ok (name))
		{
			ui_message ((long) TR ("Nouvelle machine virtuelle"), (long) TR ("Donnez un nom à la machine (63 octets au plus, sans / : \\ * ? \" < > |)."), UM_OK);
			ui_w_focus (W.name);
			return false;
		}
		char d[VM_PATH_MAX];
		wz_folder (d, sizeof d);
		if (vm_exists (d))
		{
			snprintf (t, sizeof t, TR ("Le dossier %s existe déjà : choisissez un autre nom ou un autre emplacement."), d);
			ui_message ((long) TR ("Nouvelle machine virtuelle"), (long) t, UM_OK);
			return false;
		}
	}
	if (n == 5 && wz_korin ())
	{
		if (!W.kScanned)
			k_scan ();
		if (!W.kBootOk)
		{
			ui_message ((long) TR ("Nouvelle machine virtuelle"), (long) W.bootErr, UM_OK);
			return false;
		}
		long long content = g_kbase + k_selected (0) + (8ll << 20), hf = k_host_free ();
		if (hf >= 0 && content + content / 16 + (32ll << 20) > hf)
		{
			char a[32], b[32];
			size_text (content, a, sizeof a);
			size_text (hf, b, sizeof b);
			snprintf (t, sizeof t, TR ("Il faut à peu près %s pour le disque de la machine ; il ne reste que %s ici. Décochez des logiciels, ou choisissez un autre emplacement."), a, b);
			ui_message ((long) TR ("Nouvelle machine virtuelle"), (long) t, UM_OK);
			return false;
		}
		return true;
	}
	if (n == 6 && wz_korin ())
		return true;
	if (n == 5 && ui_w_get_value (W.dkOld))
	{
		char p[VM_PATH_MAX];
		norm_path ((const char *) ui_w_get_text (W.dkPath), p, sizeof p);
		if (!vm_exists (p) || vm_is_dir (p))
		{
			ui_message ((long) TR ("Nouvelle machine virtuelle"), (long) TR ("Choisissez le fichier du disque existant (qcow2, img, vmdk, vdi, vhdx)."), UM_OK);
			return false;
		}
	}
	if (n == 6 && ui_w_get_value (W.fdDrive))
	{
		char p[VM_PATH_MAX];
		norm_path ((const char *) ui_w_get_text (W.fdPath), p, sizeof p);
		if (p[0] && (!vm_exists (p) || vm_is_dir (p)))
		{
			ui_message ((long) TR ("Nouvelle machine virtuelle"), (long) TR ("L'image de la disquette de démarrage est introuvable : choisissez-la, ou laissez le champ vide."), UM_OK);
			return false;
		}
	}
	if (n == 6 && ui_w_get_value (W.isoYes))
	{
		char p[VM_PATH_MAX];
		norm_path ((const char *) ui_w_get_text (W.isoPath), p, sizeof p);
		if (!vm_exists (p) || vm_is_dir (p))
		{
			ui_message ((long) TR ("Nouvelle machine virtuelle"), (long) TR ("Choisissez l'image ISO du système, ou « Installer plus tard »."), UM_OK);
			return false;
		}
	}
	return true;
}

static void wz_goto (int n)
{
	if (n < 0 || n >= WZ_PAGES || n == W.cur)
		return;
	for (int i = W.cur; i < n; i++)	// (en avant : chaque page entre les deux doit être bonne)
		if (!wz_valid (i))
		{
			wz_show (i);
			return;
		}
	wz_show (n);
}

static bool wz_finish ()
{
	for (int i = 0; i < WZ_PAGES; i++)
		if (!wz_valid (i))
		{
			wz_show (i);
			return false;
		}
	return true;
}

static long wz_fn (long dlg, long w, long code)
{
	if (code == UN_ACTIVATE && w == W.next) wz_goto (W.cur + 1);
	else if (code == UN_ACTIVATE && w == W.prev) wz_show (W.cur - 1);
	else if (code == UN_ACTIVATE && w == W.finish) { if (wz_finish ()) ui_dialog_close (dlg, 1); }
	else if (code == UN_CHANGE && w == W.steps) { long s = ui_w_get_value (W.steps); if (s != W.cur) wz_goto ((int) s); if (W.cur != s) ui_w_set_value (W.steps, W.cur); }
	else if (code == UN_CHANGE && (w == W.name || w == W.loc)) wz_note_folder ();
	else if (code == UN_ACTIVATE && w == W.locBrowse)
	{
		char got[VM_PATH_MAX], d[VM_PATH_MAX];
		if (ui_folder_choose ((long) g_base, (long) got, sizeof got) == 1)
		{
			norm_path (got, d, sizeof d);
			ui_w_set_text (W.loc, (long) d);
			wz_note_folder ();
		}
	}
	else if (code == UN_ACTIVATE && w == W.fdBrowse)
	{
		char p[VM_PATH_MAX];
		if (choose_floppy (p, sizeof p, 0)) ui_w_set_text (W.fdPath, (long) p);
	}
	else if (code == UN_CHANGE && (w == W.osLinux || w == W.osWin || w == W.osOther || w == W.osKorin || w == W.osDos
				       || w == W.osWin9x) && ui_w_get_value (w))
	{
		wz_preset (wz_os ());
		wz_steps_names ();
	}
	else if (w == W.kList && code == UN_ACTIVATE) k_toggle ();
	else if (w == W.kToggle && code == UN_ACTIVATE) k_toggle ();
	else if (w == W.kAll && code == UN_ACTIVATE) k_set_all (1);
	else if (w == W.kNone && code == UN_ACTIVATE) k_set_all (0);
	else if (w == W.kFree && code == UN_CHANGE) k_note ();
	else if (w == W.kAdmin && code == UN_ACTIVATE)
	{
		// (la partition de démarrage ne se monte que pour l'administrateur : vfs, VFS_BOOT_BEGIN)
		if (ui_elevate ((long) TR ("Lire le noyau et l'initrd sur la partition de démarrage, pour la machine Korin OS")) == 0)
			k_boot_check ();
	}
	else if (code == UN_CHANGE && w == W.memSlider) ui_w_set_value (W.memNum, mem_round (ui_w_get_value (w)));
	else if (code == UN_CHANGE && w == W.memNum) ui_w_set_value (W.memSlider, ui_w_get_value (w));
	else if (code == UN_CHANGE && (w == W.cpus || w == W.cores))
	{
		long c = ui_w_get_value (W.cpus), k = ui_w_get_value (W.cores);
		while (g_host_cores > 0 && c * k > g_host_cores && k > 1) k--;
		while (g_host_cores > 0 && c * k > g_host_cores && c > 1) c--;
		if (k != ui_w_get_value (W.cores)) ui_w_set_value (W.cores, k);
		if (c != ui_w_get_value (W.cpus)) ui_w_set_value (W.cpus, c);
		wz_cpu_note ();
	}
	else if (code == UN_ACTIVATE && w == W.dkBrowse)
	{
		char got[VM_PATH_MAX], d[VM_PATH_MAX], start[VM_PATH_MAX];
		home_path ("", start, sizeof start);
		ui_file_filter ((long) TR ("Disques virtuels|*.qcow2;*.img;*.raw;*.vmdk;*.vdi;*.vhdx;*.vhd|Tous les fichiers|*"));
		long r = ui_file_open ((long) start, (long) got, sizeof got);
		ui_file_filter (0);
		if (r == 1) { norm_path (got, d, sizeof d); ui_w_set_text (W.dkPath, (long) d); }
	}
	else if (code == UN_ACTIVATE && w == W.isoBrowse)
	{
		char p[VM_PATH_MAX];
		if (choose_iso (p, sizeof p)) ui_w_set_text (W.isoPath, (long) p);
	}
	if (code == UN_CHANGE)
		wz_enable ();
	return dlg;
}

// une étiquette et un contrôle sur une ligne de la page
static long wz_label (long page, long y, const char *t, long w = 180)
{
	return ui_w_set_parent (ui_label (WZ_X, y + 6, w, 20, (long) TR (t), 0), page);
}
static long wz_put (long page, long widget) { return ui_w_set_parent (widget, page); }

// ---- Korin OS : le disque fait dans un thread, sa progression dans un dialogue ----

static struct kimg_job g_job;
static long g_kskipped;			// fichiers sautés de la dernière copie (korin-copie.log)
static long g_kpBar, g_kpStage, g_kpFile;

static void *k_thread (void *p)
{
	kimg_build ((struct kimg_job *) p);
	return 0;
}

static long k_tick (long dlg)
{
	static const char *const st[] = { "Lecture de l'arbre du système…", "Table des partitions et FAT32…", "Copie des fichiers…",
					  "Fin du disque (qcow2)…", "Terminé." };
	char t[300], a[32], b[32];
	int s = g_job.stage < 0 || g_job.stage > 4 ? 0 : g_job.stage;
	if (s == 2 && g_job.total > 0)
	{
		size_text (g_job.done, a, sizeof a);
		size_text (g_job.total, b, sizeof b);
		snprintf (t, sizeof t, TR ("Copie des fichiers : %s sur %s (%ld fichiers)"), a, b, g_job.files);
	}
	else
		scpy (t, TR (st[s]), sizeof t);
	ui_w_set_text (g_kpStage, (long) t);
	ui_w_set_text (g_kpFile, (long) (s == 2 ? (const char *) g_job.current : ""));
	long v = g_job.total > 0 ? (long) (g_job.done * 1000 / g_job.total) : 0;
	ui_w_set_value (g_kpBar, s >= 3 ? 1000 : v);
	if (g_job.stage == 4)
		ui_dialog_close (dlg, 1);
	return dlg;
}

// le disque de la machine Korin OS, dans dir (disk.qcow2) -> true ; c : sa taille notée dans vm.ini
static bool k_build (const char *dir, vm_config *c, long free_gb)
{
	memset (&g_job, 0, sizeof g_job);
	scpy (g_job.root, "/", sizeof g_job.root);
	vm_resolve (dir, c->disk, g_job.out, sizeof g_job.out);
	g_job.qcow2 = 1;
	g_job.free_mb = free_gb * 1024;
	g_job.boot = W.boot;
	g_job.items = g_kit;
	g_job.nitems = g_nkit;
	snprintf (g_job.skiplog, sizeof g_job.skiplog, "%s/korin-copie.log", dir);
	pthread_t th;
	if (pthread_create (&th, 0, k_thread, &g_job) != 0)
	{
		ui_message ((long) TR ("Nouvelle machine virtuelle"), (long) TR ("Le travail de copie ne démarre pas (pthread)."), UM_OK);
		kimg_boot_release (&W.boot);
		return false;
	}
	long d = ui_dialog_begin (600, 190, (long) TR ("Le disque de Korin OS"));
	ui_label (16, 16, 400, 26, (long) TR ("Copie du système dans la machine"), ULB_TITLE);
	g_kpStage = ui_label (16, 52, 568, 22, (long) "", 0);
	g_kpBar = ui_progress (16, 82, 568, 14, 1000, 0);
	g_kpFile = ui_label (16, 102, 568, 22, (long) "", ULB_DIM);
	ui_dialog_button (d, 0, (long) TR ("Annuler"), 0, 0, 600 - 16);
	ui_dialog_cancel (d, 0);
	ui_dialog_timer (d, (long) k_tick, 200);
	long r = ui_dialog_run (d, 0, 0);
	if (r != 1)
		g_job.cancel = 1;			// (le thread s'arrête au prochain morceau et efface le fichier)
	ui_dialog_end (d);
	pthread_join (th, 0);
	kimg_boot_release (&W.boot);
	char t[900];
	if (g_job.result != 0)
	{
		if (g_job.result == -2)
			status (TR ("La création de la machine Korin OS est annulée."));
		else
		{
			snprintf (t, sizeof t, TR ("Le disque de la machine n'a pas pu être fait : %s"), g_job.err);
			ui_message ((long) TR ("Nouvelle machine virtuelle"), (long) t, UM_OK);
		}
		return false;
	}
	c->disk_size_gb = (int) ((g_job.disk_bytes + (1ll << 30) - 1) >> 30);
	char ini[VM_PATH_MAX + 8];
	snprintf (ini, sizeof ini, "%s/%s", dir, VM_INI);
	vm_config_save (c, ini);
	g_kskipped = g_job.skipped;
	return true;
}

static void wizard ()
{
	memset (&W, 0, sizeof W);
	W.memMax = mem_max ();
	long d = ui_dialog_begin (WZ_W, WZ_H, (long) TR ("Nouvelle machine virtuelle"));
	if (!d)
		return;
	W.dlg = d;
	long CW = WZ_W - WZ_X - 20;
	// à gauche : les étapes
	ui_fill (0, 0, WZ_X - 16, WZ_H - 56, jet (TJ_SUNKEN));
	ui_label (16, 16, WZ_X - 40, 24, (long) TR ("Nouvelle machine"), ULB_TITLE);
	W.steps = ui_list (8, 48, WZ_X - 32, WZ_H - 120, UL_SIDEBAR | UL_NOSORT);
	for (int i = 0; i < WZ_PAGES; i++)
		ui_list_add (W.steps, (long) TR (WZ_STEPS[i]), i);
	W.title = ui_label (WZ_X, 16, CW - 120, 26, (long) "", ULB_TITLE);
	W.help = ui_label (WZ_X, 46, CW, 44, (long) "", ULB_WRAP | ULB_DIM);
	for (int i = 0; i < WZ_PAGES; i++)
		W.page[i] = ui_panel (WZ_X - 4, WZ_TOP - 4, CW + 8, WZ_H - WZ_TOP - 64, 0);
	long y, X2 = WZ_X + 190, P;
	// 1. nom et emplacement
	P = W.page[0]; y = WZ_TOP;
	wz_label (P, y, "Nom :");
	W.name = wz_put (P, ui_textbox (X2, y, CW - 190, CTL, 0));
	ui_textbox_hint (W.name, (long) TR ("par exemple Debian 13"));
	y += 44;
	wz_label (P, y, "Emplacement :");
	W.loc = wz_put (P, ui_textbox (X2, y, CW - 190 - 112, CTL, 0));
	ui_w_set_text (W.loc, (long) g_base);
	W.locBrowse = wz_put (P, ui_pushbutton (WZ_X + CW - 104, y, 104, CTL, (long) TR ("Parcourir…"), 0));
	y += 44;
	W.folderNote = wz_put (P, ui_label (X2, y, CW - 190, 44, (long) "", ULB_WRAP | ULB_DIM));
	// 2. système et micrologiciel
	P = W.page[1]; y = WZ_TOP;
	wz_put (P, ui_label (WZ_X, y, CW, 22, (long) TR ("Type de système"), ULB_BOLD));
	y += 28;
	W.osLinux = wz_put (P, ui_radio (WZ_X + 12, y, CW - 12, 26, (long) TR ("Linux : 2 Go, 2 cœurs, disque et réseau virtio"), 1));
	W.osWin = wz_put (P, ui_radio (WZ_X + 12, y + 27, CW - 12, 26, (long) TR ("Windows : 4 Go, 2 cœurs, UEFI, disque SATA, carte e1000"), 1));
	W.osDos = wz_put (P, ui_radio (WZ_X + 12, y + 54, CW - 12, 26, (long) TR ("DOS / Windows 3.x : PC i440fx, 32 Mo, disquette, Sound Blaster 16, NE2000"), 1));
	W.osWin9x = wz_put (P, ui_radio (WZ_X + 12, y + 81, CW - 12, 26, (long) TR ("Windows 95 / 98 : PC i440fx, 128 Mo, Sound Blaster 16, PCnet, Cirrus"), 1));
	W.osOther = wz_put (P, ui_radio (WZ_X + 12, y + 108, CW - 12, 26, (long) TR ("Autre système (BSD...) : du matériel que tous connaissent"), 1));
	W.osKorin = wz_put (P, ui_radio (WZ_X + 12, y + 135, CW - 12, 26, (long) TR ("Korin OS : une copie du système qui tourne (UEFI, disque NVMe, réseau USB)"), 1));
	y += 168;
	wz_put (P, ui_label (WZ_X, y, CW, 22, (long) TR ("Micrologiciel et machine"), ULB_BOLD));
	y += 26;
	W.fwBios = wz_put (P, ui_radio (WZ_X + 12, y, 250, 26, (long) TR ("BIOS (SeaBIOS)"), 2));
	W.fwUefi = wz_put (P, ui_radio (WZ_X + 270, y, CW - 270, 26, (long) TR ("UEFI (edk2) : GPT, Windows 11"), 2));
	y += 32;
	wz_label (P, y, "Machine :", 120);
	W.machine = wz_put (P, ui_dropdown (WZ_X + 120, y, CW - 120, CTL, (long) TR ("q35 : PCIe, AHCI (les systèmes récents)|pc : i440fx, IDE, ISA (DOS, Windows 3.x / 9x)")));
	y += 38;
	char fw[VM_PATH_MAX];
	snprintf (fw, sizeof fw, "%s/%s", VM_QEMU_SHARE, VM_UEFI_CODE);
	W.fwNote = wz_put (P, ui_label (WZ_X, y, CW, 36, (long) (vm_exists (fw) ? "" : TR ("Le micrologiciel UEFI vient avec le paquet qemu, qui n'est pas installé.")), ULB_WRAP | ULB_DIM));
	// 3. mémoire
	P = W.page[2]; y = WZ_TOP;
	wz_label (P, y, "Mémoire (Mo) :");
	W.memNum = wz_put (P, ui_numeric (X2, y, 140, CTL, 16, W.memMax, 2048));
	y += 44;
	W.memSlider = wz_put (P, ui_slider (WZ_X, y, CW, CTL, 16, W.memMax, 2048));
	y += 44;
	W.memNote = wz_put (P, ui_label (WZ_X, y, CW, 44, (long) "", ULB_WRAP | ULB_DIM));
	// 4. processeurs
	P = W.page[3]; y = WZ_TOP;
	int hc = g_host_cores > 0 ? g_host_cores : 64;
	wz_label (P, y, "Processeurs virtuels :");
	W.cpus = wz_put (P, ui_numeric (X2, y, 120, CTL, 1, hc > 16 ? 16 : hc, 1));
	y += 44;
	wz_label (P, y, "Cœurs par processeur :");
	W.cores = wz_put (P, ui_numeric (X2, y, 120, CTL, 1, hc, 2));
	y += 44;
	W.cpuNote = wz_put (P, ui_label (WZ_X, y, CW, 24, (long) "", ULB_DIM));
	y += 44;
	W.accel = wz_put (P, ui_checkbox (WZ_X, y, CW, 26, (long) TR ("Accélération matérielle (hyperviseur Korin)"), 1));
	y += 30;
	W.accelNote = wz_put (P, ui_label (WZ_X + 28, y, CW - 28, 64, (long) hv_text (false), ULB_WRAP | ULB_DIM));
	// 5. réseau
	P = W.page[4]; y = WZ_TOP;
	W.netNone = wz_put (P, ui_radio (WZ_X, y, CW, 26, (long) TR ("Pas de réseau"), 3));
	W.netNat = wz_put (P, ui_radio (WZ_X, y + 30, CW, 26, (long) TR ("Réseau NAT : la machine sort par la connexion de Korin"), 3));
	ui_w_set_value (W.netNat, 1);
	y += 76;
	wz_label (P, y, "Carte réseau :");
	W.nic = wz_put (P, ui_dropdown (X2, y, CW - 190, CTL, (long) TR ("virtio-net (rapide ; Linux)|Intel e1000 (Windows, la plupart des systèmes)|Realtek RTL8139 (systèmes anciens)|USB usb-net (Korin OS)|NE2000 PCI|NE2000 ISA (DOS, Windows 3.x)|AMD PCnet (Windows 9x)")));
	// 6. disque dur
	P = W.page[5]; y = WZ_TOP;
	W.dkNew = wz_put (P, ui_radio (WZ_X, y, CW, 26, (long) TR ("Créer un disque dur virtuel"), 4));
	ui_w_set_value (W.dkNew, 1);
	y += 32;
	wz_label (P, y, "Taille (Go) :");
	W.dkSize = wz_put (P, ui_numeric (X2, y, 120, CTL, 1, 4096, 20));
	wz_put (P, ui_label (X2 + 132, y + 6, CW - 190 - 132, 20, (long) TR ("disk.qcow2, grandit à la demande"), ULB_DIM));
	y += 46;
	W.dkOld = wz_put (P, ui_radio (WZ_X, y, CW, 26, (long) TR ("Utiliser un disque dur virtuel existant"), 4));
	y += 32;
	W.dkPath = wz_put (P, ui_textbox (WZ_X + 28, y, CW - 28 - 112, CTL, 0));
	W.dkBrowse = wz_put (P, ui_pushbutton (WZ_X + CW - 104, y, 104, CTL, (long) TR ("Parcourir…"), 0));
	y += 46;
	W.dkNone = wz_put (P, ui_radio (WZ_X, y, CW, 26, (long) TR ("Ajouter un disque plus tard"), 4));
	y += 44;
	wz_label (P, y, "Bus du disque :");
	W.dkBus = wz_put (P, ui_dropdown (X2, y, CW - 190, CTL, (long) TR ("virtio (rapide ; Linux)|SATA / IDE (Windows, DOS, tous les systèmes)|NVMe (Korin OS)")));
	// 7. installation
	P = W.page[6]; y = WZ_TOP;
	W.isoYes = wz_put (P, ui_radio (WZ_X, y, CW, 26, (long) TR ("Installer un système depuis une image de DVD (ISO)"), 5));
	y += 32;
	W.isoPath = wz_put (P, ui_textbox (WZ_X + 28, y, CW - 28 - 112, CTL, 0));
	ui_textbox_hint (W.isoPath, (long) TR ("le fichier .iso"));
	W.isoBrowse = wz_put (P, ui_pushbutton (WZ_X + CW - 104, y, 104, CTL, (long) TR ("Parcourir…"), 0));
	y += 46;
	W.isoNo = wz_put (P, ui_radio (WZ_X, y, CW, 26, (long) TR ("Installer un système plus tard"), 5));
	ui_w_set_value (W.isoNo, 1);
	y += 44;
	W.fdDrive = wz_put (P, ui_checkbox (WZ_X, y, CW, 26, (long) TR ("Un lecteur de disquette (A:) ; démarrer sur cette disquette :"), 0));
	y += 32;
	W.fdPath = wz_put (P, ui_textbox (WZ_X + 28, y, CW - 28 - 112, CTL, 0));
	ui_textbox_hint (W.fdPath, (long) TR ("l'image de la disquette (.img, .ima, .vfd), ou rien : lecteur vide"));
	W.fdBrowse = wz_put (P, ui_pushbutton (WZ_X + CW - 104, y, 104, CTL, (long) TR ("Parcourir…"), 0));
	y += 40;
	wz_put (P, ui_label (WZ_X + 28, y, CW - 28, 40, (long) TR ("Les disquettes se changent pendant la marche : « Changer de disquette… » dans le volet Actions."), ULB_WRAP | ULB_DIM));
	// 6 et 7 de Korin OS : ce qui se recopie, et rien à installer
	W.kPage = ui_panel (WZ_X - 4, WZ_TOP - 4, CW + 8, WZ_H - WZ_TOP - 64, 0);
	W.kInst = ui_panel (WZ_X - 4, WZ_TOP - 4, CW + 8, WZ_H - WZ_TOP - 64, 0);
	P = W.kPage; y = WZ_TOP;
	W.kList = wz_put (P, ui_list (WZ_X, y, CW, 168, UL_HEADER | UL_NOSORT | UL_STRIPES));
	ui_list_column (W.kList, (long) "", 32, 0);
	ui_list_column (W.kList, (long) TR ("Logiciel"), 220, 0);
	ui_list_column (W.kList, (long) TR ("Taille"), 80, ULC_RIGHT);
	ui_list_column (W.kList, (long) TR ("Dossier"), 200, 0);
	ui_list_cell (W.kList, (long) k_cell);
	y += 174;
	W.kToggle = wz_put (P, ui_pushbutton (WZ_X, y, 170, CTL, (long) TR ("Cocher / décocher"), 0));
	W.kAll = wz_put (P, ui_pushbutton (WZ_X + 178, y, 90, CTL, (long) TR ("Tout"), 0));
	W.kNone = wz_put (P, ui_pushbutton (WZ_X + 276, y, 90, CTL, (long) TR ("Aucun"), 0));
	ui_w_tip (W.kToggle, (long) TR ("Ou un double-clic sur la ligne"));
	y += 38;
	wz_label (P, y, "Place libre en plus (Go) :", 200);
	W.kFree = wz_put (P, ui_numeric (WZ_X + 200, y, 120, CTL, 1, 1024, 2));
	y += 36;
	W.kNote = wz_put (P, ui_label (WZ_X, y, CW, 62, (long) "", ULB_WRAP | ULB_DIM));
	y += 64;
	W.kBoot = wz_put (P, ui_label (WZ_X, y, CW - 150, 40, (long) "", ULB_WRAP | ULB_DIM));
	W.kAdmin = wz_put (P, ui_pushbutton (WZ_X + CW - 140, y, 140, CTL, (long) TR ("Administrateur…"), 0));
	ui_w_show (W.kAdmin, 0);
	P = W.kInst; y = WZ_TOP;
	wz_put (P, ui_label (WZ_X, y, CW, 120, (long) TR ("La machine démarre sur la copie de Korin OS : son premier démarrage est celui d'un ordinateur neuf (le compte « Utilisateur », sans mot de passe ; ni vos fichiers, ni vos comptes, ni vos mots de passe Wi-Fi ne sont recopiés).\n\nLe journal de son noyau va dans korin-debug.log, dans le dossier de la machine."), ULB_WRAP | ULB_DIM));
	// 8. son et affichage
	P = W.page[7]; y = WZ_TOP;
	wz_label (P, y, "Son :");
	W.sound = wz_put (P, ui_dropdown (X2, y, CW - 190, CTL, (long) TR ("Aucun|Intel HD Audio|AC97|Sound Blaster 16 et AdLib (DOS, Windows 3.x / 9x)")));
	y += 44;
	wz_label (P, y, "Affichage :");
	W.display = wz_put (P, ui_dropdown (X2, y, CW - 190, CTL, (long) TR ("Standard (VGA)|virtio-vga|Cirrus Logic GD5446 (Windows 3.x / 9x)")));
	y += 44;
	W.tablet = wz_put (P, ui_checkbox (WZ_X, y, CW, 26, (long) TR ("Tablette USB : la souris passe de Korin à la machine sans être capturée"), 1));
	// 9. résumé
	P = W.page[8]; y = WZ_TOP;
	W.summary = wz_put (P, ui_textarea (WZ_X, y, CW, WZ_H - WZ_TOP - 120, UTF_READONLY | UTA_VSCROLL));
	W.startAfter = wz_put (P, ui_checkbox (WZ_X, WZ_H - 106, CW, 26, (long) TR ("Démarrer la machine une fois créée"), 0));
	// en bas : Précédent, Suivant, Terminer, Annuler
	ui_fill (0, WZ_H - 56, WZ_W, 1, jet (TJ_LINE));
	long by = (long) WZ_H - CTL - 12;
	long e = ui_dialog_button (d, 0, (long) TR ("Annuler"), 0, 0, WZ_W - 16);
	W.finish = ui_pushbutton (e - 120, by, 120, CTL, (long) TR ("Terminer"), 0);
	W.next = ui_pushbutton (e - 248, by, 120, CTL, (long) TR ("Suivant >"), UB_DEFAULT);
	W.prev = ui_pushbutton (e - 376, by, 120, CTL, (long) TR ("< Précédent"), 0);
	ui_dialog_cancel (d, 0);
	ui_w_set_value (W.osLinux, 1);
	wz_preset (VM_OS_LINUX);
	wz_mem_note ();
	wz_note_folder ();
	wz_enable ();
	wz_show (0);
	ui_w_focus (W.name);
	long r = ui_dialog_run (d, (long) wz_fn, 0);
	vm_config c;
	char dir[VM_PATH_MAX];
	int disk = 2, start = 0;
	long kfree_gb = 2;
	if (r == 1)
	{
		wz_collect (&c, dir, sizeof dir, &disk, &start);
		kfree_gb = ui_w_get_value (W.kFree);
	}
	ui_dialog_end (d);
	if (r != 1)
	{
		kimg_boot_release (&W.boot);
		return;
	}
	// la machine : son dossier, vm.ini, ses variables UEFI, son disque
	char t[900];
	if (vm_mkdirs (dir) != 0)
	{
		snprintf (t, sizeof t, TR ("Le dossier %s n'a pas pu être créé."), dir);
		ui_message ((long) TR ("Nouvelle machine virtuelle"), (long) t, UM_OK);
		return;
	}
	char ini[VM_PATH_MAX + 8];
	snprintf (ini, sizeof ini, "%s/%s", dir, VM_INI);
	if (vm_config_save (&c, ini) != 0)
	{
		snprintf (t, sizeof t, TR ("Le réglage n'a pas pu être écrit dans %s."), ini);
		ui_message ((long) TR ("Nouvelle machine virtuelle"), (long) t, UM_OK);
		return;
	}
	if (c.uefi)
		ensure_efivars (dir);		// (sans QEMU : refaite au premier démarrage)
	check_qemu ();
	bool disk_later = false;
	if (disk == 3 && !k_build (dir, &c, kfree_gb))	// (Korin OS : la copie du système ; ratée, la machine s'en va)
	{
		char p[VM_PATH_MAX + 16];
		const char *files[] = { VM_INI, VM_EFIVARS };
		for (const char *f : files)
		{
			snprintf (p, sizeof p, "%s/%s", dir, f);
			unlink (p);
		}
		rmdir (dir);
		return;
	}
	if (disk == 0)
	{
		char p[VM_PATH_MAX];
		vm_resolve (dir, c.disk, p, sizeof p);
		if (g_img_ok)
			create_disk (p, c.disk_size_gb, false);
		else
			disk_later = true;
	}
	size_t bl = strlen (g_base);
	if (strncmp (dir, g_base, bl) || dir[bl] != '/')
		extra_add (dir);
	scan_vms ();
	scpy (g_sel, dir, sizeof g_sel);
	if (disk == 3 && g_kskipped)
		snprintf (t, sizeof t, TR ("« %s » est créée ; %ld fichier(s) n'ont pas pu être lus et manquent (korin-copie.log, dans son dossier)."), c.name, g_kskipped);
	else if (disk_later)
		snprintf (t, sizeof t, TR ("« %s » est créée. QEMU n'est pas installé : son disque sera créé au premier démarrage."), c.name);
	else
		snprintf (t, sizeof t, TR ("« %s » est créée."), c.name);
	status (t);
	Vm *v = find_vm (dir);
	if (start && v)
		act_start (v);
}

// ---- le dialogue « Paramètres » ----------------------------------------------------------------------------------

enum { PS_W = 800, PS_H = 540, PS_X = 236, PS_TOP = 64 };
enum { PG_FW, PG_MEM, PG_CPU, PG_DISK, PG_DVD, PG_FLOPPY, PG_NET, PG_SOUND, PG_DISPLAY, PG_NAME, PG_ACCEL, PG_N };
static const char *const PS_ROWS[] = {
	"#Matériel", "Micrologiciel", "Mémoire", "Processeur", "Disque dur", "DVD", "Disquette", "Réseau", "Son", "Affichage",
	"#Gestion", "Nom", "Accélération",
};
static const int PS_PAGE_OF_ROW[] = { -1, PG_FW, PG_MEM, PG_CPU, PG_DISK, PG_DVD, PG_FLOPPY, PG_NET, PG_SOUND, PG_DISPLAY, -1, PG_NAME,
				      PG_ACCEL };
enum { PS_NROWS = sizeof PS_ROWS / sizeof PS_ROWS[0] };

struct Settings
{
	Vm *v;
	vm_config c;			// les réglages en cours d'édition
	long dlg, side, title, page[PG_N], ok, apply, runNote;
	int cur;
	long fwBios, fwUefi, machine;
	long fdDrive, fdPath, fdBrowse, fdEject, fdRo;
	long memNum, memSlider;
	long cpus, cores, cpuNote;
	long dkPath, dkBrowse, dkRemove, dkInfo, dkBus, dkGrow, dkGrowBtn, dkCreateSize, dkCreateBtn;
	long isoPath, isoBrowse, isoEject;
	long netNone, netNat, nic;
	long sound, display, tablet;
	long name, nameNote;
	long acHw, acSw, acNote;
	int memMax;
	bool dirty;
};
static Settings S;

static void ps_disk_info ()
{
	char t[600], p[VM_PATH_MAX], s1[32];
	if (!S.c.disk[0])
		scpy (t, TR ("La machine n'a pas de disque dur."), sizeof t);
	else
	{
		vm_resolve (S.v->dir, S.c.disk, p, sizeof p);
		long long fs = vm_file_size (p);
		if (fs < 0)
			snprintf (t, sizeof t, TR ("Taille : %d Go ; le fichier n'existe pas encore (créé au démarrage)."), S.c.disk_size_gb);
		else
		{
			size_text (fs, s1, sizeof s1);
			snprintf (t, sizeof t, TR ("Taille : %d Go ; le fichier occupe %s (%s)."), S.c.disk_size_gb, s1, vm_disk_format (p));
		}
	}
	ui_w_set_text (S.dkInfo, (long) t);
	ui_w_set_text (S.dkPath, (long) S.c.disk);
}

static void ps_enable ()
{
	bool off = !running (S.v);
	long hw[] = { S.fwBios, S.fwUefi, S.machine, S.fdDrive, S.memNum, S.memSlider, S.cpus, S.cores, S.dkBrowse, S.dkRemove, S.dkBus,
		      S.netNone, S.netNat, S.nic, S.sound, S.display, S.tablet, S.acHw, S.acSw };
	for (long w : hw)
		ui_w_enable (w, off);
	bool disk = S.c.disk[0] != 0;
	bool qcow = disk && !strcmp (vm_disk_format (S.c.disk), "qcow2");
	ui_w_enable (S.dkGrow, off && qcow && g_img_ok);
	ui_w_enable (S.dkGrowBtn, off && qcow && g_img_ok);
	ui_w_enable (S.dkCreateSize, off && !disk);
	ui_w_enable (S.dkCreateBtn, off && !disk);
	ui_w_enable (S.dkRemove, off && disk);
	ui_w_enable (S.nic, off && ui_w_get_value (S.netNat));
	ui_w_enable (S.isoEject, S.c.iso[0] != 0);
	bool fd = ui_w_get_value (S.fdDrive) != 0;
	ui_w_enable (S.fdBrowse, fd);
	ui_w_enable (S.fdEject, fd && S.c.floppy_image[0]);
	ui_w_enable (S.fdRo, fd);
	if (S.c.os == VM_OS_KORIN)
		ui_w_enable (S.machine, 0);		// (Korin OS : q35)
	ui_w_show (S.runNote, !off && S.cur != PG_DVD && S.cur != PG_FLOPPY && S.cur != PG_NAME);
}

static void ps_show (int pg)
{
	S.cur = pg;
	for (int i = 0; i < PG_N; i++)
		ui_w_show (S.page[i], i == pg);
	for (int r = 0; r < PS_NROWS; r++)
		if (PS_PAGE_OF_ROW[r] == pg)
		{
			ui_w_set_text (S.title, (long) TR (PS_ROWS[r]));
			if (ui_w_get_value (S.side) != r)
				ui_w_set_value (S.side, r);
		}
	ps_enable ();
	ui_fill (PS_X - 8, 0, PS_W - PS_X + 8, PS_H - 56, jet (TJ_FACE));
	ui_w_draw (0);
	ui_update_all ();
}

// les widgets -> S.c
static void ps_collect ()
{
	vm_config &c = S.c;
	c.uefi = ui_w_get_value (S.fwUefi) != 0;
	c.machine = (int) ui_w_get_value (S.machine);
	c.floppy = ui_w_get_value (S.fdDrive) != 0;
	c.floppy_ro = ui_w_get_value (S.fdRo) != 0;
	c.memory_mb = (int) ui_w_get_value (S.memNum);
	c.cpus = (int) ui_w_get_value (S.cpus);
	c.cores = (int) ui_w_get_value (S.cores);
	c.disk_bus = (int) ui_w_get_value (S.dkBus);
	c.net = ui_w_get_value (S.netNat) != 0;
	c.nic = (int) ui_w_get_value (S.nic);
	c.sound = (int) ui_w_get_value (S.sound);
	c.display = (int) ui_w_get_value (S.display);
	c.tablet = ui_w_get_value (S.tablet) != 0;
	c.accel_hw = ui_w_get_value (S.acHw) != 0;
	vm_config_clamp (&c, S.memMax, g_host_cores);
}

// S.c -> la machine (vm.ini), le nom compris ; le DVD de la machine qui tourne suit -> true
static bool ps_apply ()
{
	ps_collect ();
	Vm *v = S.v;
	const char *nm = (const char *) ui_w_get_text (S.name);
	char name[VM_NAME_MAX];
	scpy (name, nm, sizeof name);
	if (!vm_name_ok (name))
	{
		ps_show (PG_NAME);
		ui_message ((long) TR ("Paramètres"), (long) TR ("Ce nom n'est pas permis : ni « / », ni « : », ni « \\ », ni « * ? \" < > | », 63 octets au plus."), UM_OK);
		return false;
	}
	if (running (v) && strcmp (S.c.iso, v->c.iso))		// le DVD change pendant la marche
	{
		if (!live_medium (v, S.c.iso[0] ? S.c.iso : 0))
			return false;
	}
	if (running (v) && v->c.floppy && (strcmp (S.c.floppy_image, v->c.floppy_image) || S.c.floppy_ro != v->c.floppy_ro))
	{								// la disquette aussi
		if (!live_floppy (v, S.c.floppy_image[0] ? S.c.floppy_image : 0, S.c.floppy_ro))
			return false;
	}
	char keep[VM_NAME_MAX];
	scpy (keep, v->c.name, sizeof keep);
	if (running (v))
	{
		// (machine en marche : seuls le DVD, la disquette et le nom changent ; le reste attend l'arrêt)
		scpy (v->c.iso, S.c.iso, sizeof v->c.iso);
		scpy (v->c.floppy_image, S.c.floppy_image, sizeof v->c.floppy_image);
		v->c.floppy_ro = S.c.floppy_ro;
	}
	else
	{
		v->c = S.c;
		scpy (v->c.name, keep, sizeof v->c.name);
	}
	if (!save_vm (v))
		return false;
	if (strcmp (name, keep) && !rename_vm (v, name))
		return false;
	S.c = v->c;
	S.dirty = false;
	ui_w_enable (S.apply, 0);
	return true;
}

static long ps_fn (long dlg, long w, long code)
{
	bool changed = false;
	if (code == UN_CHANGE && w == S.side)
	{
		long r = ui_w_get_value (S.side);
		if (r >= 0 && r < PS_NROWS && PS_PAGE_OF_ROW[r] >= 0)
			ps_show (PS_PAGE_OF_ROW[r]);
		return dlg;
	}
	if (code == UN_ACTIVATE && w == S.apply) { ps_apply (); ps_disk_info (); ps_enable (); return dlg; }
	if (code == UN_ACTIVATE && w == S.ok)
	{
		if (!S.dirty || ps_apply ())
			ui_dialog_close (dlg, 1);
		return dlg;
	}
	if (code == UN_ACTIVATE && w == S.dkBrowse)
	{
		char got[VM_PATH_MAX], d[VM_PATH_MAX], start[VM_PATH_MAX];
		scpy (start, S.v->dir, sizeof start);
		ui_file_filter ((long) TR ("Disques virtuels|*.qcow2;*.img;*.raw;*.vmdk;*.vdi;*.vhdx;*.vhd|Tous les fichiers|*"));
		long r = ui_file_open ((long) start, (long) got, sizeof got);
		ui_file_filter (0);
		if (r == 1)
		{
			norm_path (got, d, sizeof d);
			size_t dl = strlen (S.v->dir);	// (dans le dossier de la machine : un chemin relatif)
			if (!strncmp (d, S.v->dir, dl) && d[dl] == '/') scpy (S.c.disk, d + dl + 1, sizeof S.c.disk);
			else scpy (S.c.disk, d, sizeof S.c.disk);
			long long s = vm_file_size (d);
			if (s > 0) S.c.disk_size_gb = (int) ((s + (1ll << 30) - 1) >> 30);
			ps_disk_info ();
			changed = true;
		}
	}
	else if (code == UN_ACTIVATE && w == S.dkRemove)
	{
		if (ui_message ((long) TR ("Disque dur"), (long) TR ("Retirer le disque de la machine ? Le fichier n'est pas effacé."), UM_YESNO) == 1)
		{
			S.c.disk[0] = 0;
			ps_disk_info ();
			changed = true;
		}
	}
	else if (code == UN_ACTIVATE && w == S.dkCreateBtn)
	{
		scpy (S.c.disk, "disk.qcow2", sizeof S.c.disk);
		S.c.disk_size_gb = (int) ui_w_get_value (S.dkCreateSize);
		char p[VM_PATH_MAX];
		vm_resolve (S.v->dir, S.c.disk, p, sizeof p);
		if (vm_exists (p))
			ui_message ((long) TR ("Disque dur"), (long) TR ("Le dossier de la machine a déjà un disk.qcow2 : il est repris tel quel."), UM_OK);
		else if (g_img_ok)
			create_disk (p, S.c.disk_size_gb, false);
		ps_disk_info ();
		changed = true;
	}
	else if (code == UN_ACTIVATE && w == S.dkGrowBtn)
	{
		long gb = ui_w_get_value (S.dkGrow);
		char p[VM_PATH_MAX], size[24], out[1024], t[1400];
		vm_resolve (S.v->dir, S.c.disk, p, sizeof p);
		if (gb <= S.c.disk_size_gb)
			ui_message ((long) TR ("Disque dur"), (long) TR ("Le disque ne fait que grandir : donnez une taille plus grande que l'actuelle."), UM_OK);
		else if (!vm_exists (p))
		{
			S.c.disk_size_gb = (int) gb;	// (pas encore créé : il le sera à cette taille)
			ps_disk_info ();
			changed = true;
		}
		else
		{
			snprintf (t, sizeof t, TR ("Agrandir le disque à %ld Go ? Il faudra ensuite agrandir la partition dans le système de la machine."), gb);
			if (ui_message ((long) TR ("Disque dur"), (long) t, UM_YESNO) == 1)
			{
				snprintf (size, sizeof size, "%ldG", gb);
				char *argv[] = { (char *) VM_QEMU_IMG, (char *) "resize", p, size, 0 };
				int r = vm_tool (argv, out, sizeof out);
				if (r == 0)
				{
					S.c.disk_size_gb = (int) gb;
					S.v->c.disk_size_gb = (int) gb;
					save_vm (S.v);
				}
				else
				{
					snprintf (t, sizeof t, TR ("qemu-img resize a échoué (%d) :\n%s"), r, out);
					ui_message ((long) TR ("Disque dur"), (long) t, UM_OK);
				}
				ps_disk_info ();
			}
		}
	}
	else if (code == UN_ACTIVATE && w == S.isoBrowse)
	{
		char p[VM_PATH_MAX];
		if (choose_iso (p, sizeof p)) { scpy (S.c.iso, p, sizeof S.c.iso); ui_w_set_text (S.isoPath, (long) p); changed = true; }
	}
	else if (code == UN_ACTIVATE && w == S.fdBrowse)
	{
		char p[VM_PATH_MAX];
		if (choose_floppy (p, sizeof p, S.c.floppy_image)) { scpy (S.c.floppy_image, p, sizeof S.c.floppy_image); ui_w_set_text (S.fdPath, (long) p); changed = true; }
	}
	else if (code == UN_ACTIVATE && w == S.fdEject)
	{
		S.c.floppy_image[0] = 0;
		ui_w_set_text (S.fdPath, (long) "");
		changed = true;
	}
	else if (code == UN_ACTIVATE && w == S.isoEject)
	{
		S.c.iso[0] = 0;
		ui_w_set_text (S.isoPath, (long) "");
		changed = true;
	}
	else if (code == UN_CHANGE && w == S.memSlider) { ui_w_set_value (S.memNum, mem_round (ui_w_get_value (w))); changed = true; }
	else if (code == UN_CHANGE && w == S.memNum) { ui_w_set_value (S.memSlider, ui_w_get_value (w)); changed = true; }
	else if (code == UN_CHANGE && (w == S.cpus || w == S.cores))
	{
		long c = ui_w_get_value (S.cpus), k = ui_w_get_value (S.cores);
		while (g_host_cores > 0 && c * k > g_host_cores && k > 1) k--;
		while (g_host_cores > 0 && c * k > g_host_cores && c > 1) c--;
		if (k != ui_w_get_value (S.cores)) ui_w_set_value (S.cores, k);
		if (c != ui_w_get_value (S.cpus)) ui_w_set_value (S.cpus, c);
		char t[200];
		snprintf (t, sizeof t, TR ("Soit %ld processeur(s) logique(s) ; l'ordinateur a %d cœur(s)."), c * k, g_host_cores);
		ui_w_set_text (S.cpuNote, (long) t);
		changed = true;
	}
	else if (code == UN_CHANGE)
		changed = true;
	if (changed)
	{
		S.dirty = true;
		ui_w_enable (S.apply, 1);
		ps_enable ();
	}
	return dlg;
}

static long ps_label (long page, long y, const char *t)
{
	return ui_w_set_parent (ui_label (PS_X, y + 6, 180, 20, (long) TR (t), 0), page);
}

static void settings (Vm *v)
{
	memset (&S, 0, sizeof S);
	S.v = v;
	S.c = v->c;
	S.memMax = mem_max ();
	if (S.c.memory_mb > S.memMax)
		S.memMax = S.c.memory_mb;
	char title[VM_NAME_MAX + 40];
	snprintf (title, sizeof title, TR ("Paramètres de %s"), v->c.name);
	long d = ui_dialog_begin (PS_W, PS_H, (long) title);
	if (!d)
		return;
	S.dlg = d;
	long CW = PS_W - PS_X - 20, X2 = PS_X + 190, y, P;
	ui_fill (0, 0, PS_X - 16, PS_H - 56, jet (TJ_SUNKEN));
	ui_label (16, 16, PS_X - 40, 24, (long) v->c.name, ULB_TITLE);
	S.side = ui_list (8, 48, PS_X - 32, PS_H - 120, UL_SIDEBAR | UL_NOSORT);
	for (int r = 0; r < PS_NROWS; r++)
		ui_list_add (S.side, (long) TR (PS_ROWS[r]), r);
	S.title = ui_label (PS_X, 16, CW - 120, 26, (long) "", ULB_TITLE);
	S.runNote = ui_label (PS_X, 44, CW, 20, (long) TR ("La machine tourne : arrêtez-la pour changer ce réglage."), ULB_DIM);
	for (int i = 0; i < PG_N; i++)
		S.page[i] = ui_panel (PS_X - 4, PS_TOP - 4, CW + 8, PS_H - PS_TOP - 64, 0);
	// micrologiciel
	P = S.page[PG_FW]; y = PS_TOP + 8;
	S.fwBios = ui_w_set_parent (ui_radio (PS_X, y, CW, 26, (long) TR ("BIOS (SeaBIOS) : l'amorçage classique (MBR)"), 11), P);
	S.fwUefi = ui_w_set_parent (ui_radio (PS_X, y + 30, CW, 26, (long) TR ("UEFI (edk2) : l'amorçage GPT, Windows 11"), 11), P);
	ui_w_set_value (S.c.uefi ? S.fwUefi : S.fwBios, 1);
	ui_w_set_parent (ui_label (PS_X, y + 70, CW, 60, (long) TR ("Un système installé démarre en général avec le micrologiciel de son installation : changer de micrologiciel l'empêche souvent de démarrer."), ULB_WRAP | ULB_DIM), P);
	ps_label (P, y + 136, "Machine :");
	S.machine = ui_w_set_parent (ui_dropdown (X2, y + 136, CW - 190, CTL, (long) TR ("q35 : PCIe, AHCI (les systèmes récents)|pc : i440fx, IDE, ISA (DOS, Windows 3.x / 9x)")), P);
	ui_w_set_value (S.machine, S.c.machine);
	ui_w_set_parent (ui_label (PS_X, y + 176, CW, 44, (long) TR ("Changer de machine change le matériel que voit le système installé : un vieux système va sur pc."), ULB_WRAP | ULB_DIM), P);
	// mémoire
	P = S.page[PG_MEM]; y = PS_TOP + 8;
	ps_label (P, y, "Mémoire (Mo) :");
	S.memNum = ui_w_set_parent (ui_numeric (X2, y, 140, CTL, 16, S.memMax, S.c.memory_mb), P);
	S.memSlider = ui_w_set_parent (ui_slider (PS_X, y + 44, CW, CTL, 16, S.memMax, S.c.memory_mb), P);
	char t[300];
	snprintf (t, sizeof t, TR ("L'ordinateur a %d Mo de mémoire ; une machine en reçoit %d Mo au plus, pour laisser de la place à Korin."), g_host_mb, S.memMax);
	ui_w_set_parent (ui_label (PS_X, y + 88, CW, 44, (long) t, ULB_WRAP | ULB_DIM), P);
	// processeur
	P = S.page[PG_CPU]; y = PS_TOP + 8;
	int hc = g_host_cores > 0 ? g_host_cores : 64;
	ps_label (P, y, "Processeurs virtuels :");
	S.cpus = ui_w_set_parent (ui_numeric (X2, y, 120, CTL, 1, hc > 16 ? 16 : hc, S.c.cpus), P);
	ps_label (P, y + 44, "Cœurs par processeur :");
	S.cores = ui_w_set_parent (ui_numeric (X2, y + 44, 120, CTL, 1, hc, S.c.cores), P);
	snprintf (t, sizeof t, TR ("Soit %d processeur(s) logique(s) ; l'ordinateur a %d cœur(s)."), S.c.cpus * S.c.cores, g_host_cores);
	S.cpuNote = ui_w_set_parent (ui_label (PS_X, y + 88, CW, 24, (long) t, ULB_DIM), P);
	// disque dur
	P = S.page[PG_DISK]; y = PS_TOP + 8;
	ps_label (P, y, "Fichier :");
	S.dkPath = ui_w_set_parent (ui_textbox (X2, y, CW - 190 - 112, CTL, UTF_READONLY), P);
	S.dkBrowse = ui_w_set_parent (ui_pushbutton (PS_X + CW - 104, y, 104, CTL, (long) TR ("Parcourir…"), 0), P);
	S.dkInfo = ui_w_set_parent (ui_label (X2, y + 38, CW - 190, 40, (long) "", ULB_WRAP | ULB_DIM), P);
	y += 84;
	ps_label (P, y, "Bus :");
	S.dkBus = ui_w_set_parent (ui_dropdown (X2, y, CW - 190, CTL, (long) TR ("virtio (rapide ; Linux)|SATA / IDE (Windows, DOS, tous les systèmes)|NVMe (Korin OS)")), P);
	ui_w_set_value (S.dkBus, S.c.disk_bus);
	y += 48;
	ps_label (P, y, "Agrandir à (Go) :");
	S.dkGrow = ui_w_set_parent (ui_numeric (X2, y, 120, CTL, 1, 16384, S.c.disk_size_gb > 0 ? S.c.disk_size_gb : 20), P);
	S.dkGrowBtn = ui_w_set_parent (ui_pushbutton (X2 + 132, y, 120, CTL, (long) TR ("Agrandir"), 0), P);
	y += 48;
	ps_label (P, y, "Nouveau disque (Go) :");
	S.dkCreateSize = ui_w_set_parent (ui_numeric (X2, y, 120, CTL, 1, 4096, 20), P);
	S.dkCreateBtn = ui_w_set_parent (ui_pushbutton (X2 + 132, y, 120, CTL, (long) TR ("Créer"), 0), P);
	y += 48;
	S.dkRemove = ui_w_set_parent (ui_pushbutton (X2, y, 200, CTL, (long) TR ("Retirer le disque"), 0), P);
	ps_disk_info ();
	// DVD
	P = S.page[PG_DVD]; y = PS_TOP + 8;
	ps_label (P, y, "Image (ISO) :");
	S.isoPath = ui_w_set_parent (ui_textbox (X2, y, CW - 190 - 112, CTL, UTF_READONLY), P);
	ui_w_set_text (S.isoPath, (long) S.c.iso);
	ui_textbox_hint (S.isoPath, (long) TR ("lecteur vide"));
	S.isoBrowse = ui_w_set_parent (ui_pushbutton (PS_X + CW - 104, y, 104, CTL, (long) TR ("Parcourir…"), 0), P);
	S.isoEject = ui_w_set_parent (ui_pushbutton (X2, y + 44, 120, CTL, (long) TR ("Éjecter"), 0), P);
	ui_w_set_parent (ui_label (PS_X, y + 90, CW, 44, (long) TR ("Le DVD se change aussi pendant la marche de la machine : l'image va dans son lecteur dès OK ou Appliquer."), ULB_WRAP | ULB_DIM), P);
	// disquette
	P = S.page[PG_FLOPPY]; y = PS_TOP + 8;
	S.fdDrive = ui_w_set_parent (ui_checkbox (PS_X, y, CW, 26, (long) TR ("Un lecteur de disquette (A:)"), S.c.floppy), P);
	ps_label (P, y + 40, "Disquette :");
	S.fdPath = ui_w_set_parent (ui_textbox (X2, y + 40, CW - 190 - 112, CTL, UTF_READONLY), P);
	ui_w_set_text (S.fdPath, (long) S.c.floppy_image);
	ui_textbox_hint (S.fdPath, (long) TR ("lecteur vide"));
	S.fdBrowse = ui_w_set_parent (ui_pushbutton (PS_X + CW - 104, y + 40, 104, CTL, (long) TR ("Parcourir…"), 0), P);
	S.fdEject = ui_w_set_parent (ui_pushbutton (X2, y + 84, 120, CTL, (long) TR ("Éjecter"), 0), P);
	S.fdRo = ui_w_set_parent (ui_checkbox (PS_X, y + 128, CW, 26, (long) TR ("Protégée en écriture (le système de la machine ne peut pas l'écrire)"), S.c.floppy_ro), P);
	ui_w_set_parent (ui_label (PS_X, y + 166, CW, 64, (long) TR ("La disquette se change pendant la marche de la machine (dès OK ou Appliquer, ou « Changer de disquette… »). Le lecteur lui-même ne s'ajoute ou ne se retire que machine arrêtée. Images : .img, .ima, .vfd, .dsk (720 Ko, 1,44 Mo, 2,88 Mo…)."), ULB_WRAP | ULB_DIM), P);
	// réseau
	P = S.page[PG_NET]; y = PS_TOP + 8;
	S.netNone = ui_w_set_parent (ui_radio (PS_X, y, CW, 26, (long) TR ("Pas de réseau"), 13), P);
	S.netNat = ui_w_set_parent (ui_radio (PS_X, y + 30, CW, 26, (long) TR ("Réseau NAT : la machine sort par la connexion de Korin"), 13), P);
	ui_w_set_value (S.c.net ? S.netNat : S.netNone, 1);
	ps_label (P, y + 76, "Carte réseau :");
	S.nic = ui_w_set_parent (ui_dropdown (X2, y + 76, CW - 190, CTL, (long) TR ("virtio-net (rapide ; Linux)|Intel e1000 (Windows, la plupart des systèmes)|Realtek RTL8139 (systèmes anciens)|USB usb-net (Korin OS)|NE2000 PCI|NE2000 ISA (DOS, Windows 3.x)|AMD PCnet (Windows 9x)")), P);
	ui_w_set_value (S.nic, S.c.nic);
	// son
	P = S.page[PG_SOUND]; y = PS_TOP + 8;
	ps_label (P, y, "Carte son :");
	S.sound = ui_w_set_parent (ui_dropdown (X2, y, CW - 190, CTL, (long) TR ("Aucun|Intel HD Audio|AC97|Sound Blaster 16 et AdLib (DOS, Windows 3.x / 9x)")), P);
	ui_w_set_value (S.sound, S.c.sound);
	ui_w_set_parent (ui_label (PS_X, y + 44, CW, 44, (long) TR ("Le son de la machine passe par le mélangeur de Korin (AudioKit)."), ULB_WRAP | ULB_DIM), P);
	// affichage
	P = S.page[PG_DISPLAY]; y = PS_TOP + 8;
	ps_label (P, y, "Carte graphique :");
	S.display = ui_w_set_parent (ui_dropdown (X2, y, CW - 190, CTL, (long) TR ("Standard (VGA)|virtio-vga|Cirrus Logic GD5446 (Windows 3.x / 9x)")), P);
	ui_w_set_value (S.display, S.c.display);
	S.tablet = ui_w_set_parent (ui_checkbox (PS_X, y + 44, CW, 26, (long) TR ("Tablette USB : la souris passe de Korin à la machine sans être capturée"), S.c.tablet), P);
	// nom
	P = S.page[PG_NAME]; y = PS_TOP + 8;
	ps_label (P, y, "Nom :");
	S.name = ui_w_set_parent (ui_textbox (X2, y, CW - 190, CTL, 0), P);
	ui_w_set_text (S.name, (long) v->c.name);
	snprintf (t, sizeof t, TR ("Dossier : %s"), v->dir);
	S.nameNote = ui_w_set_parent (ui_label (PS_X, y + 44, CW, 60, (long) t, ULB_WRAP | ULB_DIM), P);
	// accélération
	P = S.page[PG_ACCEL]; y = PS_TOP + 8;
	S.acHw = ui_w_set_parent (ui_radio (PS_X, y, CW, 26, (long) TR ("Accélération matérielle (hyperviseur Korin) ; repli logiciel s'il manque"), 14), P);
	S.acSw = ui_w_set_parent (ui_radio (PS_X, y + 30, CW, 26, (long) TR ("Logicielle : l'émulation de QEMU (TCG), partout, plus lente"), 14), P);
	ui_w_set_value (S.c.accel_hw ? S.acHw : S.acSw, 1);
	S.acNote = ui_w_set_parent (ui_label (PS_X, y + 70, CW, 64, (long) hv_text (false), ULB_WRAP | ULB_DIM), P);
	// en bas : OK, Annuler, Appliquer (OK est à l'app : les réglages refusés gardent le dialogue ouvert)
	ui_fill (0, PS_H - 56, PS_W, 1, jet (TJ_LINE));
	long by = (long) PS_H - CTL - 12;
	S.apply = ui_pushbutton (PS_W - 16 - 120, by, 120, CTL, (long) TR ("Appliquer"), 0);
	long e = ui_dialog_button (d, 0, (long) TR ("Annuler"), 0, 0, PS_W - 16 - 128);
	S.ok = ui_pushbutton (e - 120, by, 120, CTL, (long) TR ("OK"), UB_DEFAULT);
	ui_w_enable (S.apply, 0);
	ui_dialog_cancel (d, 0);
	ps_show (PG_FW);
	long r = ui_dialog_run (d, (long) ps_fn, 0);
	ui_dialog_end (d);
	if (r == 1)
		status (running (v) ? TR ("Paramètres enregistrés : le matériel changera au prochain démarrage.") : TR ("Paramètres enregistrés."));
	scan_vms ();
}

// ---- la miniature : QEMU écrit son écran (screendump, PPM), un thread le lit et le réduit ----------------------------

enum { TH_MAXW = 320, TH_MAXH = 200 };
static pthread_mutex_t g_thm = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_thc = PTHREAD_COND_INITIALIZER;
static char g_th_req[VM_PATH_MAX + 16], g_th_req_dir[VM_PATH_MAX];
static bool g_th_want;
static unsigned char *g_th_bmp;		// le résultat (BMP), à prendre par take_thumb
static size_t g_th_n;
static char g_th_dir[VM_PATH_MAX];
static int g_th_sw, g_th_sh;

static void *thumb_thread (void *)
{
	for (;;)
	{
		char path[VM_PATH_MAX + 16], dir[VM_PATH_MAX];
		pthread_mutex_lock (&g_thm);
		while (!g_th_want)
			pthread_cond_wait (&g_thc, &g_thm);
		g_th_want = false;
		scpy (path, g_th_req, sizeof path);
		scpy (dir, g_th_req_dir, sizeof dir);
		pthread_mutex_unlock (&g_thm);
		size_t n = 0;
		int w = 0, h = 0, sw = 0, sh = 0;
		unsigned char *b = thumb_ppm_to_bmp (path, TH_MAXW, TH_MAXH, &n, &w, &h, &sw, &sh);
		if (!b)
			continue;
		pthread_mutex_lock (&g_thm);
		free (g_th_bmp);
		g_th_bmp = b;
		g_th_n = n;
		scpy (g_th_dir, dir, sizeof g_th_dir);
		g_th_sw = sw;
		g_th_sh = sh;
		pthread_mutex_unlock (&g_thm);
	}
	return 0;
}

static void shot_path (const Vm *v, char *o, size_t cap)
{
	char key[96];
	vm_run_key (v->dir, key, sizeof key);
	snprintf (o, cap, "%s/%s.ppm", vm_run_dir (), key);
}

static void request_thumb (const Vm *v)
{
	pthread_mutex_lock (&g_thm);
	shot_path (v, g_th_req, sizeof g_th_req);
	scpy (g_th_req_dir, v->dir, sizeof g_th_req_dir);
	g_th_want = true;
	pthread_cond_signal (&g_thc);
	pthread_mutex_unlock (&g_thm);
}

// la miniature réduite par le thread : décodée (UIKit) dans la boucle de l'interface
static void take_thumb ()
{
	pthread_mutex_lock (&g_thm);
	unsigned char *b = g_th_bmp;
	size_t n = g_th_n;
	char dir[VM_PATH_MAX];
	scpy (dir, g_th_dir, sizeof dir);
	int sw = g_th_sw, sh = g_th_sh;
	g_th_bmp = 0;
	pthread_mutex_unlock (&g_thm);
	if (!b)
		return;
	if (!strcmp (dir, g_sel))
	{
		long img = ui_image_decode ((long) b, (long) n);
		if (img)
		{
			if (g_thumb_img)
				ui_image_free (g_thumb_img);
			g_thumb_img = img;
			scpy (g_thumb_dir, dir, sizeof g_thumb_dir);
			g_thumb_sw = sw;
			g_thumb_sh = sh;
			ui_view_dirty (g_details);
		}
	}
	free (b);
}

// la fenêtre de l'app se voit-elle ? (ni réduite, ni sur un autre espace de travail)
static bool g_visible = true;
static void check_visible ()
{
	static unsigned char wins[WE_PER_MSG * WE_SIZE];
	long first = 0, n;
	int me = (int) getpid ();
	bool seen = false, vis = false;
	do
	{
		n = ui_win_details (first, (long) wins);
		if (n <= 0)
			break;
		long k = n - first;
		if (k > WE_PER_MSG) k = WE_PER_MSG;
		for (long e = 0; e < k; e++)
		{
			int pid, state;
			memcpy (&pid, wins + e * WE_SIZE + WE_PID, 4);
			memcpy (&state, wins + e * WE_SIZE + WE_STATE, 4);
			if (pid != me)
				continue;
			seen = true;
			if (!(state & WES_MINI))
				vis = true;
		}
		first += WE_PER_MSG;
	} while (first < n);
	g_visible = seen ? vis : true;		// (la liste illisible : on la croit visible)
}

// les mesures de la machine choisie, toutes les 2 s : le noyau (processeur, mémoire du process), QMP sans attendre
static void stats_tick ()
{
	Vm *v = selected ();
	long t = now_ms ();
	if (!v || !running (v) || t - v->st.last < 2000)
		return;
	v->st.last = t;
	long long rt = 0, heap = -1;
	int thr = 0;
	if (vm_proc_stats (v->run.pid, &rt, &thr, &heap) == 0)
	{
		if (v->st.rt_ms && t > v->st.rt_ms && g_host_cores > 0 && rt >= v->st.rt_prev)
			v->st.cpu10 = (int) ((rt - v->st.rt_prev) * 1000 / ((long long) (t - v->st.rt_ms) * g_host_cores));
		v->st.rt_prev = rt;
		v->st.rt_ms = t;
		v->st.threads = thr;
		v->st.heap_kb = heap;
		ui_view_dirty (g_details);
	}
	if (!qmp_ready (&v->q) || (v->st.pending > 0 && t - v->st.shot_ms < 10000))
		return;				// (des réponses manquent encore : pas de nouvelles demandes)
	v->st.pending = 0;
	v->st.shot_ms = t;
	qmp *q = &v->q;
	if (!v->st.once)
	{
		v->st.once = true;
		if (qmp_send (q, "query-accelerators", 0, "ac") == 0) v->st.pending++;
		if (qmp_send (q, "query-memory-size-summary", 0, "mm") == 0) v->st.pending++;
		if (qmp_send (q, "human-monitor-command", "{\"command-line\": \"info network\"}", "nw") == 0) v->st.pending++;
	}
	if (qmp_send (q, "query-blockstats", 0, "bs") == 0) v->st.pending++;
	if (qmp_send (q, "query-block", 0, "bk") == 0) v->st.pending++;
	if (v->c.net && qmp_send (q, "human-monitor-command", "{\"command-line\": \"info usernet\"}", "un") == 0) v->st.pending++;
	if (g_visible && g_tab == TAB_SUMMARY && (v->state == ST_RUNNING || v->state == ST_PAUSED))
	{
		char p[VM_PATH_MAX + 16], qp[VM_PATH_MAX * 2], args[VM_PATH_MAX * 2 + 32];
		vm_mkdirs (vm_run_dir ());
		shot_path (v, p, sizeof p);
		qmp_json_quote (p, qp, sizeof qp);
		snprintf (args, sizeof args, "{\"filename\": %s}", qp);
		if (qmp_send (q, "screendump", args, "sd") == 0) v->st.pending++;
	}
}

// ---- main --------------------------------------------------------------------------------------------------------

int main (int argc, char **argv)
{
	(void) argc; (void) argv;
	if (!uikit_open (&ui))
		return 1;
	{
		char lang[96];
		snprintf (lang, sizeof lang, "/apps/vmmanager.app/lang-%s.txt", (const char *) ui_lang ());
		ui_tr_load ((long) lang);
	}
	s_jet = (const unsigned *) ui_tokens ();
	home_path ("VMs", g_base, sizeof g_base);
	home_path ("etc/vmmanager.txt", g_extra_file, sizeof g_extra_file);
	g_host_mb = vm_host_mb ();
	g_host_cores = vm_host_cores ();
	check_qemu ();
	if (ui_window_ex (-1, -1, WIN_W, WIN_H, (long) TR ("Machines virtuelles"), WF_RESIZABLE) <= 0)
		return 1;
	ui_min_size (780, 500);
	g_tb = ui_toolbar (8, 6, WIN_W - FRAME_CAP_W - 16, 0);
	g_tNew = ui_toolbar_add (g_tb, (long) "\xE2\x98\x90", (long) TR ("Nouvelle"), 0);		// ☐ (glyph-tb-new)
	g_tConnect = ui_toolbar_add (g_tb, 0, (long) TR ("Se connecter"), UTB_SEP);
	g_tStart = ui_toolbar_add (g_tb, (long) "\xE2\x96\xB6", (long) TR ("Démarrer"), UTB_SEP);	// ▶ (glyph-tb-play)
	g_tPause = ui_toolbar_add (g_tb, 0, (long) TR ("Suspendre"), 0);
	g_tStop = ui_toolbar_add (g_tb, 0, (long) TR ("Arrêter"), 0);
	g_tOff = ui_toolbar_add (g_tb, (long) "\xE2\x9C\x95", (long) TR ("Éteindre"), 0);		// ✕ (glyph-tb-cross)
	g_tSettings = ui_toolbar_add (g_tb, 0, (long) TR ("Paramètres"), UTB_SEP);
	ui_w_tip (g_tNew, (long) TR ("Nouvelle machine virtuelle (Ctrl+N)"));
	ui_w_tip (g_tConnect, (long) TR ("Ouvre l'écran de la machine : clavier et souris"));
	ui_w_tip (g_tStop, (long) TR ("Demande au système de la machine de s'arrêter (ACPI)"));
	ui_w_tip (g_tOff, (long) TR ("Coupe la machine sans attendre son système"));
	g_head = ui_label (0, 0, 10, 22, (long) TR ("Machines virtuelles"), ULB_BOLD);
	g_list = ui_list (0, 0, 10, 10, UL_HEADER | UL_NOSORT | UL_STRIPES);
	ui_list_column (g_list, (long) TR ("Nom"), 170, 0);
	ui_list_column (g_list, (long) TR ("État"), 110, 0);
	ui_list_column (g_list, (long) TR ("Processeurs"), 105, ULC_RIGHT);
	ui_list_column (g_list, (long) TR ("Mémoire"), 90, ULC_RIGHT);
	ui_list_column (g_list, (long) TR ("Durée de fonctionnement"), 175, ULC_RIGHT);
	ui_list_column (g_list, (long) TR ("Système"), 110, 0);
	g_details = ui_view (0, 0, 10, 10, 0);
	ui_view_on (g_details, (long) details_paint, (long) details_mouse, 0, 0);
	g_actions = ui_view (0, 0, 10, 10, 0);
	ui_view_on (g_actions, (long) actions_paint, (long) actions_mouse, 0, 0);
	g_status = ui_label (0, 0, 10, 22, (long) "", ULB_DIM);
	ui_menu ((long) MENUS);
	ui_on_resize ((long) lay_out, 0);
	scan_vms ();
	poll_vms ();
	refresh_all ();
	lay_out (ui.w, ui.h);
	if (!g_qemu_ok)
		status (TR ("QEMU n'est pas installé (paquet qemu) : les machines se créent et se règlent, mais ne démarrent pas."));
	long last_poll = now_ms (), last_scan = last_poll, last_vis = last_poll;
	pthread_t th;
	pthread_create (&th, 0, thumb_thread, 0);
	for (;;)
	{
		long t = ui_event (250);
		if (t == WEV_CLOSE)
			break;
		int act = A_NONE;
		if (t == WEV_MENU)
			act = (int) ui_ev_field (&ui, EV_CODE);
		else if (t > 0)
		{
			bool press = t == WEV_KEY && ui_ev_field (&ui, EV_KIND) != 0;
			long code = 0, taken = 0;
			long w = uikit_w_event (&code, &taken);
			if (w == g_list && code == UN_CHANGE)
			{
				long d = -1, row = ui_w_get_value (g_list);
				if (row >= 0) uikit_list_get (g_list, row, &d);
				if (d >= 0 && d < g_nvm) scpy (g_sel, g_vm[d]->dir, sizeof g_sel);
				refresh_actions ();
			}
			else if (w == g_list && code == UN_ACTIVATE)
				act = A_OPEN;			// (comme Hyper-V : se connecter, et démarrer s'il le faut)
			else if (w == g_list && code == UN_CONTEXT)
			{
				long d = -1, row = ui_w_get_value (g_list);
				if (row >= 0) uikit_list_get (g_list, row, &d);
				if (d >= 0 && d < g_nvm) scpy (g_sel, g_vm[d]->dir, sizeof g_sel);
				refresh_actions ();
				ui_view_flush ();
				context_menu ();
			}
			else if (code == UN_ACTIVATE && w == g_tNew) act = A_NEW;
			else if (code == UN_ACTIVATE && w == g_tConnect) act = A_CONNECT;
			else if (code == UN_ACTIVATE && w == g_tStart) act = A_START;
			else if (code == UN_ACTIVATE && w == g_tPause) act = A_PAUSE;
			else if (code == UN_ACTIVATE && w == g_tStop) act = A_STOP;
			else if (code == UN_ACTIVATE && w == g_tOff) act = A_OFF;
			else if (code == UN_ACTIVATE && w == g_tSettings) act = A_SETTINGS;
			else if (press && !taken)
			{
				long id = ui_menu_key (0);
				if (id >= 0) act = (int) id;
				else if (ui_ev_field (&ui, EV_CODE) == KEY_DELETE) act = A_DELETE;
			}
		}
		else
			ui_w_idle ();
		if (g_pending != A_NONE)
		{
			act = g_pending;
			g_pending = A_NONE;
		}
		bool dirty = false;
		if (act != A_NONE)
		{
			do_action (act);
			dirty = true;
		}
		long n = now_ms ();
		if (n - last_scan >= 5000)
		{
			scan_vms ();
			last_scan = n;
			dirty = true;
		}
		if (dirty || n - last_poll >= 1000)
		{
			poll_vms ();
			last_poll = n;
			refresh_all ();
		}
		if (n - last_vis >= 2000)
		{
			check_visible ();
			last_vis = n;
		}
		stats_tick ();
		take_thumb ();
		if (g_crashed)
		{
			Vm *v = g_crashed;
			g_crashed = 0;
			char log[VM_PATH_MAX + 16], tail[1200], msg[1600];
			snprintf (log, sizeof log, "%s/%s", v->dir, VM_LOG);
			vm_tail (log, tail, sizeof tail, 8);
			snprintf (msg, sizeof msg, TR ("QEMU s'est arrêté juste après le démarrage de « %s ». La fin de son journal (%s) :\n\n%s"), v->c.name, log, tail);
			ui_message ((long) TR ("Machines virtuelles"), (long) msg, UM_OK);
		}
		ui_view_flush ();
	}
	for (int i = 0; i < g_nvm; i++)
		qmp_close (&g_vm[i]->q);		// (les machines continuent : l'app rouverte les retrouve)
	return 0;
}
