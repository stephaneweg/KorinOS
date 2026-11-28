/* hvtest : essai de l'hyperviseur (SYS_HV, src/kernel/arch/x86_64/nvmm) sans QEMU ni libnvmm. Un invité en mode
 * réel de quelques octets : une sortie d'E/S (port 0xE9), une lecture et une écriture de sa mémoire, un accès hors
 * de sa mémoire (sortie MEMORY, comme un MMIO), CPUID, puis HLT. « run hvtest » au moniteur ; sans l'option hv de
 * boot.cfg, dit que l'hyperviseur est éteint (ce n'est pas un échec). Sans bibliothèque (syscall direct). */
#include <stdint.h>

#include <korin/syscall_nr.h>
#include <dev/nvmm/nvmm.h>
#include <dev/nvmm/nvmm_ioctl.h>

typedef uint64_t u64;
typedef int64_t i64;

static inline i64 sc(u64 n, u64 a, u64 b, u64 c)
{
	i64 ret;
	__asm__ volatile("syscall" : "=a"(ret) : "a"(n), "D"(a), "S"(b), "d"(c) : "rcx", "r11", "memory");
	return ret;
}
#define HV(op, args) sc(SYS_HV, (op), (u64)(args), sizeof *(args))

static void put(const char *s)
{
	u64 n = 0;
	while (s[n])
		n++;
	sc(SYS_PRINT, (u64)s, n, 0);
}

static void putx(u64 v)
{
	char b[20];
	int i = 19;
	b[i] = 0;
	do
		b[--i] = "0123456789abcdef"[v & 15];
	while (v >>= 4);
	b[--i] = 'x';
	b[--i] = '0';
	put(&b[i]);
}

static int fails, passes;

static void check(const char *what, int ok, u64 got)
{
	if (ok) {
		passes++;
		return;
	}
	fails++;
	put("hvtest : ÉCHEC ");
	put(what);
	put(" (");
	putx(got);
	put(")\n");
}

/* mémoire de l'invité : 32 Ko à partir de GPA 0 ; au-delà, rien (sortie MEMORY) */
#define GUEST_SIZE 0x8000
static uint8_t guest[GUEST_SIZE] __attribute__((aligned(4096)));
static struct nvmm_comm_page comm __attribute__((aligned(4096)));

/* en mode réel, à 0x1000 */
static const uint8_t code[] = {
	0xBA, 0xE9, 0x00,		/* mov dx, 0xE9 */
	0xB0, 0x4B,			/* mov al, 'K' */
	0xEE,				/* out dx, al          -> sortie IO */
	0xA1, 0x00, 0x20,		/* mov ax, [0x2000]    (0x1234) */
	0xA3, 0x00, 0x30,		/* mov [0x3000], ax */
	0xC6, 0x06, 0x00, 0x90, 0x77,	/* mov byte [0x9000], 0x77 -> sortie MEMORY (hors mémoire) */
	0x66, 0x31, 0xC0,		/* xor eax, eax */
	0x0F, 0xA2,			/* cpuid (rendu par le noyau) */
	0x66, 0xA3, 0x00, 0x31,		/* mov [0x3100], eax   (feuille max) */
	0x66, 0x89, 0x1E, 0x04, 0x31,	/* mov [0x3104], ebx   (vendeur) */
	0xF4,				/* hlt                 -> sortie HALTED */
};

/* un autre thread arrête le vCPU qui boucle (HV_OP_VCPU_STOP : l'invité sort sur l'interruption entre cœurs) */
static u64 stack[2048] __attribute__((aligned(16)));
static volatile int stopper_done;
static nvmm_machid_t stop_machid;

static void stopper(u64 arg)
{
	(void)arg;
	sc(SYS_SLEEP, 300, 0, 0);
	struct hv_vcpu_stop sp = {.machid = stop_machid, .cpuid = 0};
	HV(HV_OP_VCPU_STOP, &sp);
	stopper_done = 1;
	sc(SYS_THREAD_EXIT, 0, 0, 0);
}

static i64 run(struct nvmm_ioc_vcpu_run *r)
{
	r->machid = 0;
	r->cpuid = 0;
	return HV(HV_OP_VCPU_RUN, r);
}

void _start(void)
{
	i64 st = sc(SYS_HV, HV_OP_STATUS, 0, 0);
	put("hvtest : état ");
	putx((u64)st);
	put(st == HV_STATUS_SVM ? " (AMD-V)\n" : st == HV_STATUS_VMX ? " (VT-x)\n" : "\n");
	if (st == HV_STATUS_OFF || st < 0) {
		put("hvtest : hyperviseur éteint (cmdline = hv dans boot.cfg) : rien à essayer\n");
		sc(SYS_EXIT, 0, 0, 0);
	}
	if (st != HV_STATUS_SVM && st != HV_STATUS_VMX) {
		put("hvtest : ni SVM ni VMX sur ce processeur\n");
		sc(SYS_EXIT, 0, 0, 0);
	}

	struct nvmm_ioc_capability cap;
	check("capability", HV(HV_OP_CAPABILITY, &cap) == 0, 0);
	check("version", cap.cap.version == NVMM_KERN_VERSION, cap.cap.version);

	struct nvmm_ioc_machine_create mc;
	i64 r = HV(HV_OP_MACHINE_CREATE, &mc);
	check("machine_create", r == 0, (u64)r);
	nvmm_machid_t m = mc.machid;

	for (u64 i = 0; i < sizeof code; i++)
		guest[0x1000 + i] = code[i];
	guest[0x2000] = 0x34;
	guest[0x2001] = 0x12;

	struct nvmm_ioc_hva_map hm = {.machid = m, .hva = (uintptr_t)guest, .size = GUEST_SIZE};
	check("hva_map", HV(HV_OP_HVA_MAP, &hm) == 0, 0);
	struct nvmm_ioc_gpa_map gm = {.machid = m, .hva = (uintptr_t)guest, .gpa = 0, .size = GUEST_SIZE, .prot = 7};
	check("gpa_map", HV(HV_OP_GPA_MAP, &gm) == 0, 0);

	struct nvmm_ioc_vcpu_create vc = {.machid = m, .cpuid = 0, .comm_uva = (uintptr_t)&comm};
	r = HV(HV_OP_VCPU_CREATE, &vc);
	check("vcpu_create", r == 0, (u64)r);

	/* l'état de départ (reset) relu, puis CS:IP = 0:0x1000 */
	comm.state_wanted = NVMM_X64_STATE_ALL;
	struct nvmm_ioc_vcpu_getstate gs = {.machid = m, .cpuid = 0};
	check("getstate", HV(HV_OP_VCPU_GETSTATE, &gs) == 0, 0);
	check("reset rip", comm.state.gprs[NVMM_X64_GPR_RIP] == 0xFFF0, comm.state.gprs[NVMM_X64_GPR_RIP]);
	comm.state.segs[NVMM_X64_SEG_CS].selector = 0;
	comm.state.segs[NVMM_X64_SEG_CS].base = 0;
	comm.state.segs[NVMM_X64_SEG_DS].selector = 0;
	comm.state.segs[NVMM_X64_SEG_DS].base = 0;
	comm.state.gprs[NVMM_X64_GPR_RIP] = 0x1000;
	comm.state.gprs[NVMM_X64_GPR_RFLAGS] = 2;
	comm.state_commit |= NVMM_X64_STATE_SEGS | NVMM_X64_STATE_GPRS;

	struct nvmm_ioc_vcpu_run vr;
	vr.machid = m;
	r = run(&vr);
	check("run 1", r == 0, (u64)r);
	check("sortie IO", vr.exit.reason == NVMM_VCPU_EXIT_IO, vr.exit.reason);
	check("port 0xE9", vr.exit.u.io.port == 0xE9 && !vr.exit.u.io.in, vr.exit.u.io.port);
	comm.state_wanted = NVMM_X64_STATE_GPRS;
	HV(HV_OP_VCPU_GETSTATE, &gs);
	check("al = K", (comm.state.gprs[NVMM_X64_GPR_RAX] & 0xFF) == 'K', comm.state.gprs[NVMM_X64_GPR_RAX]);
	put("hvtest : l'invité écrit « ");
	char ch[2] = {(char)comm.state.gprs[NVMM_X64_GPR_RAX], 0};
	put(ch);
	put(" » sur le port 0xE9\n");
	comm.state.gprs[NVMM_X64_GPR_RIP] = vr.exit.u.io.npc;
	comm.state_commit |= NVMM_X64_STATE_GPRS;

	r = run(&vr);
	check("run 2", r == 0, (u64)r);
	check("sortie MEMORY", vr.exit.reason == NVMM_VCPU_EXIT_MEMORY, vr.exit.reason);
	check("gpa 0x9000", vr.exit.u.mem.gpa == 0x9000, vr.exit.u.mem.gpa);
	check("écriture", vr.exit.u.mem.prot == 2, (u64)vr.exit.u.mem.prot);
	check("mémoire écrite par l'invité", guest[0x3000] == 0x34 && guest[0x3001] == 0x12, guest[0x3000]);
	/* l'instruction (5 octets) faite à la main : ce que la libnvmm (nvmm_assist_mem) fait pour QEMU */
	comm.state_wanted = NVMM_X64_STATE_GPRS;
	HV(HV_OP_VCPU_GETSTATE, &gs);
	comm.state.gprs[NVMM_X64_GPR_RIP] += 5;
	comm.state_commit |= NVMM_X64_STATE_GPRS;

	r = run(&vr);
	check("run 3", r == 0, (u64)r);
	check("sortie HALTED", vr.exit.reason == NVMM_VCPU_EXIT_HALTED, vr.exit.reason);
	u64 maxleaf = *(uint32_t *)(guest + 0x3100), vendor = *(uint32_t *)(guest + 0x3104);
	check("cpuid", maxleaf > 0 && (vendor == 0x68747541 || vendor == 0x756e6547), vendor);

	/* arrêt demandé (HV_OP_VCPU_STOP) : la course suivante rend STOPPED tout de suite */
	struct hv_vcpu_stop sp = {.machid = m, .cpuid = 0};
	check("vcpu_stop", HV(HV_OP_VCPU_STOP, &sp) == 0, 0);
	r = run(&vr);
	check("sortie STOPPED", r == 0 && vr.exit.reason == NVMM_VCPU_EXIT_STOPPED, vr.exit.reason);

	/* un invité qui boucle (jmp $) : le noyau garde la main (minuterie de l'hôte), un autre thread l'arrête */
	guest[0x1200] = 0xEB;
	guest[0x1201] = 0xFE;
	comm.state_wanted = NVMM_X64_STATE_GPRS;
	HV(HV_OP_VCPU_GETSTATE, &gs);
	comm.state.gprs[NVMM_X64_GPR_RIP] = 0x1200;
	comm.state_commit |= NVMM_X64_STATE_GPRS;
	stop_machid = m;
	i64 t0 = sc(SYS_TIME_MS, 0, 0, 0);
	sc(SYS_THREAD_CREATE, (u64)stopper, (u64)&stack[2048], 0);
	r = run(&vr);
	i64 dt = sc(SYS_TIME_MS, 0, 0, 0) - t0;
	check("boucle arrêtée", r == 0 && vr.exit.reason == NVMM_VCPU_EXIT_STOPPED, vr.exit.reason);
	check("au bout de ~300 ms", dt >= 250 && dt < 5000, (u64)dt);
	put("hvtest : invité en boucle arrêté au bout de ");
	putx((u64)dt);
	put(" ms\n");
	while (!stopper_done)
		sc(SYS_YIELD, 0, 0, 0);

	struct nvmm_ioc_machine_destroy md = {.machid = m};
	check("machine_destroy", HV(HV_OP_MACHINE_DESTROY, &md) == 0, 0);
	check("machine partie", HV(HV_OP_VCPU_RUN, &vr) == -2 /* E_NOENT */, 0);

	/* une machine laissée vivante : rendue par la fin du process (nvmm_korin_proc_exit) */
	HV(HV_OP_MACHINE_CREATE, &mc);

	put("hvtest : ");
	putx((u64)passes);
	put(" réussis, ");
	putx((u64)fails);
	put(" échecs\n");
	sc(SYS_EXIT, fails ? 1 : 0, 0, 0);
}
