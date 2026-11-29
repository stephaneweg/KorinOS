/*
 * qmptest.c -- l'essai sur l'hôte (Linux) des modules de Machines virtuelles (src/apps/vmmanager : vmconfig.c,
 * vmrun.c, qmp.c) contre un vrai QEMU : la ligne de commande que l'app construit (avec -display none et
 * -audiodev none à la place de korin), le lancement, le .run, le client QMP (état, pause, reprise, DVD inséré puis
 * éjecté, redémarrage, arrêt ACPI, quit) et qemu-img (create, resize). Lancé par tools/vmmanager/hosttest.sh.
 *
 *   qmptest QEMU_SYSTEM QEMU_IMG DOSSIER_TEMPORAIRE [MICROLOGICIELS]
 * Avec MICROLOGICIELS (le dossier d'edk2-x86_64-code.fd) : une machine du type Korin OS (UEFI, NVMe, usb-net).
 */
#include "vmconfig.h"
#include "vmrun.h"
#include "qmp.h"
#include "thumb.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf ("ÉCHEC %s:%d : %s\n", __FILE__, __LINE__, #c); fails++; } else printf ("ok   %s\n", #c); } while (0)

static char g_events[512];
static void on_event (const char *name, const char *json, void *data)
{
	(void) json; (void) data;
	size_t l = strlen (g_events);
	snprintf (g_events + l, sizeof g_events - l, "%s ", name);
}

static char g_replies[512];
static char g_shot[512];
static void on_reply (const char *id, const char *json, void *data)
{
	(void) data;
	size_t l = strlen (g_replies);
	snprintf (g_replies + l, sizeof g_replies - l, "%s ", id);
	char acc[32];
	if (!strcmp (id, "ac") && qmp_json_str (json, "enabled", acc, sizeof acc))
		printf ("     accélérateur : %s\n", acc);
	long long m;
	if (!strcmp (id, "mm") && qmp_json_num (json, "base-memory", &m))
		printf ("     mémoire : %lld Mo\n", m >> 20);
	char un[256];
	if (!strcmp (id, "un") && qmp_json_str (json, "return", un, sizeof un))
		printf ("     info usernet : %.60s...\n", un);
}

static void msleep (int ms)
{
	struct timespec t = { ms / 1000, (ms % 1000) * 1000000L };
	nanosleep (&t, 0);
}

static int wait_event (struct qmp *q, const char *name, int ms)
{
	for (int t = 0; t < ms; t += 50)
	{
		qmp_pump (q, on_event, 0);
		if (strstr (g_events, name))
			return 1;
		msleep (50);
	}
	return 0;
}

static int status_is (struct qmp *q, const char *want)
{
	char rep[1024], st[32] = "";
	if (qmp_exec (q, "query-status", 0, rep, sizeof rep, 3000, on_event, 0) != 0)
		return 0;
	qmp_json_str (rep, "status", st, sizeof st);
	printf ("     état : %s\n", st);
	return !strcmp (st, want);
}

int main (int argc, char **argv)
{
	if (argc < 4)
	{
		fprintf (stderr, "qmptest QEMU_SYSTEM QEMU_IMG DOSSIER\n");
		return 2;
	}
	const char *qemu = argv[1], *img = argv[2], *dir = argv[3];
	char p[512], out[4096];

	/* qemu-img : un disque qcow2, puis agrandi */
	snprintf (p, sizeof p, "%s/disk.qcow2", dir);
	char *cr[] = { (char *) img, "create", "-f", "qcow2", p, "1G", 0 };
	int r = vm_tool (cr, out, sizeof out);
	printf ("     qemu-img create : %d %s", r, out);
	CHECK (r == 0 && vm_exists (p));
	char *rs[] = { (char *) img, "resize", p, "2G", 0 };
	r = vm_tool (rs, out, sizeof out);
	printf ("     qemu-img resize : %d %s", r, out);
	CHECK (r == 0);
	char *inf[] = { (char *) img, "info", p, 0 };
	r = vm_tool (inf, out, sizeof out);
	CHECK (r == 0 && strstr (out, "virtual size: 2 GiB"));
	/* une image de DVD (des octets quelconques : une image brute) */
	snprintf (p, sizeof p, "%s/test.iso", dir);
	FILE *f = fopen (p, "wb");
	for (int i = 0; f && i < 2048; i++)
		fputc (0, f);
	if (f)
		fclose (f);

	/* la machine et sa ligne de commande */
	struct vm_config c;
	const char *share = argc > 4 ? argv[4] : 0;
	vm_config_init (&c, "essai, QMP", share ? VM_OS_KORIN : VM_OS_LINUX);
	strcpy (c.disk, "disk.qcow2");
	c.memory_mb = 128;
	c.tablet = 1;
	snprintf (p, sizeof p, "%s/%s", dir, VM_INI);
	CHECK (vm_config_save (&c, p) == 0);
	int port = vm_run_free_port ();
	CHECK (port >= VM_QMP_BASE);
	struct vm_launch l = { qemu, share, "none", "none", port, 0 };
	if (share)
	{
		char src[600], dst[600];
		snprintf (src, sizeof src, "%s/%s", share, VM_UEFI_VARS);
		snprintf (dst, sizeof dst, "%s/%s", dir, VM_EFIVARS);
		CHECK (vm_copy_file (src, dst) == 0);
	}
	char buf[8192], *av[96];
	int n = vm_build_argv (&c, dir, &l, buf, sizeof buf, av, 96);
	CHECK (n > 0);
	vm_argv_text (av, out, sizeof out);
	printf ("     %s\n", out);
	snprintf (p, sizeof p, "%s/%s", dir, VM_LOG);
	int pid = 0;
	CHECK (vm_spawn (av, p, &pid) == 0 && pid > 0);
	struct vm_run run = { pid, port, (long) time (0), "" };
	snprintf (run.dir, sizeof run.dir, "%s", dir);
	CHECK (vm_run_write (dir, &run) == 0);
	struct vm_run back;
	CHECK (vm_run_read (dir, &back) == 0 && back.pid == pid && back.port == port);

	/* QMP : la connexion (QEMU met un moment à écouter) */
	struct qmp q;
	qmp_init (&q);
	int ok = 0;
	for (int t = 0; t < 100 && !ok; t++)
	{
		ok = qmp_open (&q, port, 2000) == 0;
		if (!ok)
			msleep (100);
	}
	CHECK (ok);
	if (!ok)
	{
		vm_tail (p, out, sizeof out, 10);
		printf ("journal de QEMU :\n%s\n", out);
		kill (pid, SIGKILL);
		return 1;
	}
	CHECK (status_is (&q, "running"));
	/* les demandes sans attendre (id), et un qmp_exec au milieu */
	q.on_reply = on_reply;
	snprintf (g_shot, sizeof g_shot, "%s/shot.ppm", dir);
	char sd[600], qs[700];
	qmp_json_quote (g_shot, sd, sizeof sd);
	snprintf (qs, sizeof qs, "{\"filename\": %s}", sd);
	CHECK (qmp_send (&q, "query-accelerators", 0, "ac") == 0 && qmp_send (&q, "query-memory-size-summary", 0, "mm") == 0);
	CHECK (qmp_send (&q, "human-monitor-command", "{\"command-line\": \"info usernet\"}", "un") == 0);
	CHECK (qmp_send (&q, "screendump", qs, "sd") == 0 && qmp_send (&q, "query-blockstats", 0, "bs") == 0);
	CHECK (status_is (&q, "running"));
	for (int t = 0; t < 60 && !strstr (g_replies, "bs"); t++)
	{
		qmp_pump (&q, on_event, 0);
		msleep (50);
	}
	printf ("     réponses : %s\n", g_replies);
	CHECK (strstr (g_replies, "ac ") && strstr (g_replies, "mm ") && strstr (g_replies, "un ") && strstr (g_replies, "sd ") && strstr (g_replies, "bs "));
	CHECK (vm_file_size (g_shot) > 100);
	size_t nb = 0;
	int tw = 0, th = 0, sw = 0, sh = 0;
	unsigned char *bmp = thumb_ppm_to_bmp (g_shot, 240, 150, &nb, &tw, &th, &sw, &sh);
	printf ("     miniature : %d × %d (écran %d × %d), BMP de %zu octets\n", tw, th, sw, sh, nb);
	CHECK (bmp && tw > 0 && tw <= 240 && th <= 150 && bmp[0] == 'B' && nb == 54 + (size_t) ((tw * 3 + 3) & ~3) * (size_t) th);
	if (bmp)
	{
		char bp[600];
		snprintf (bp, sizeof bp, "%s/shot.bmp", dir);
		FILE *bf = fopen (bp, "wb");
		if (bf) { fwrite (bmp, 1, nb, bf); fclose (bf); }
		free (bmp);
	}
	/* le disque dans query-block et query-blockstats (sans le DVD ni les micrologiciels) */
	static char blk2[65536], seg[16384];
	long long vs = 0, rb = -1;
	CHECK (qmp_exec (&q, "query-block", 0, blk2, sizeof blk2, 3000, on_event, 0) == 0 && qmp_disk_entry (blk2, seg, sizeof seg));
	CHECK (qmp_json_num (seg, "virtual-size", &vs) && vs == 2ll << 30);
	char drv[16] = "";
	qmp_json_str (seg, "drv", drv, sizeof drv);
	printf ("     disque : %.40s... %lld octets, %s\n", seg, vs, drv);
	CHECK (!strcmp (drv, "qcow2"));
	CHECK (qmp_exec (&q, "query-blockstats", 0, blk2, sizeof blk2, 3000, on_event, 0) == 0 && qmp_disk_entry (blk2, seg, sizeof seg));
	qmp_json_drop (seg, "parent");
	CHECK (!strstr (seg, "\"parent\"") && qmp_json_num (seg, "rd_bytes", &rb) && rb >= 0);
	printf ("     disque : %lld octets lus\n", rb);
	CHECK (qmp_exec (&q, "stop", 0, out, sizeof out, 3000, on_event, 0) == 0);
	CHECK (wait_event (&q, "STOP", 3000));
	CHECK (status_is (&q, "paused"));
	CHECK (qmp_exec (&q, "cont", 0, out, sizeof out, 3000, on_event, 0) == 0);
	CHECK (wait_event (&q, "RESUME", 3000));
	CHECK (status_is (&q, "running"));

	/* le DVD : une image mise pendant la marche, puis éjectée */
	char iso[600], args[1024];
	snprintf (p, sizeof p, "%s/test.iso", dir);
	qmp_json_quote (p, iso, sizeof iso);
	snprintf (args, sizeof args, "{\"id\": \"ide2-cd0\", \"filename\": %s, \"format\": \"raw\", \"read-only-mode\": \"read-only\"}", iso);
	r = qmp_exec (&q, "blockdev-change-medium", args, out, sizeof out, 3000, on_event, 0);
	printf ("     blockdev-change-medium (id) : %d %s\n", r, out);
	if (r != 0)
	{
		snprintf (args, sizeof args, "{\"device\": \"ide2-cd0\", \"filename\": %s, \"format\": \"raw\", \"read-only-mode\": \"read-only\"}", iso);
		r = qmp_exec (&q, "blockdev-change-medium", args, out, sizeof out, 3000, on_event, 0);
		printf ("     blockdev-change-medium (device) : %d %s\n", r, out);
	}
	CHECK (r == 0);
	static char blk[16384];
	CHECK (qmp_exec (&q, "query-block", 0, blk, sizeof blk, 3000, on_event, 0) == 0 && strstr (blk, "test.iso"));
	r = qmp_exec (&q, "eject", "{\"id\": \"ide2-cd0\", \"force\": true}", out, sizeof out, 3000, on_event, 0);
	printf ("     eject (id) : %d %s\n", r, out);
	if (r != 0)
	{
		r = qmp_exec (&q, "eject", "{\"device\": \"ide2-cd0\", \"force\": true}", out, sizeof out, 3000, on_event, 0);
		printf ("     eject (device) : %d %s\n", r, out);
	}
	CHECK (r == 0);
	CHECK (qmp_exec (&q, "query-block", 0, blk, sizeof blk, 3000, on_event, 0) == 0 && !strstr (blk, "test.iso"));

	/* redémarrage, arrêt ACPI (sans système dans la machine : l'événement seul), quit */
	CHECK (qmp_exec (&q, "system_reset", 0, out, sizeof out, 3000, on_event, 0) == 0);
	CHECK (wait_event (&q, "RESET", 3000));
	CHECK (qmp_exec (&q, "system_powerdown", 0, out, sizeof out, 3000, on_event, 0) == 0);
	CHECK (wait_event (&q, "POWERDOWN", 3000));
	CHECK (qmp_exec (&q, "quit", 0, out, sizeof out, 3000, on_event, 0) == 0);
	int st = -1, gone = 0;
	for (int t = 0; t < 100 && !gone; t++)
	{
		gone = vm_reap (pid, &st);
		if (!gone)
			msleep (50);
	}
	CHECK (gone && st == 0);
	CHECK (!vm_pid_alive (pid));
	CHECK (vm_run_read (dir, &back) != 0);		/* (le .run d'un process fini est retiré) */
	printf ("     événements : %s\n", g_events);
	qmp_close (&q);
	printf ("qmptest : %d échec(s)\n", fails);
	return fails != 0;
}
