/* test.h - inclus par nvgpu.c après svc.h : « nvgpu test », un client du service (nvgpu_proto.h) qui fait ce que
 * fera NVK, sans NVK : il marche depuis un compte ordinaire (rien n'y demande de droits : SVC_OPEN, BUF_CREATE,
 * BUF_GRANT), le service lancé avant (sudo nvgpu start). Journal : /home/public/nvgpu-test.log.
 *	1. INFO, VRAM_USED, TIMESTAMP ; un appareil ; un morceau de 4 Mo (A, C, commandes, barrières, résultats)
 *	   lié en GART, 1 Mo de VRAM (B) lié aussi
 *	2. un contexte COPY (canal sur un moteur de copie sans graphique) : B -> C (B doit être à zéro : la VRAM est
 *	   remise à zéro par le service), puis A -> B -> C vérifié octet pour octet, puis le débit (64 x 1 Mo dans
 *	   chaque sens entre trois sémaphores de l'hôte horodatés) ;
 *	3. un contexte comme celui de NVK (copie + 2D + 3D + M2MF + calcul : un canal GR, le contexte doré servi) : un
 *	   lot sans shader qui touche chaque objet : SET_OBJECT des cinq sous-canaux, le sémaphore du calcul
 *	   (SET_REPORT_SEMAPHORE de TURING_COMPUTE_A), celui de la 3D (TURING_A), 64 octets écrits par M2MF
 *	   (KEPLER_INLINE_TO_MEMORY_B, données en ligne), 4 Ko copiés par la copie du GR avec son sémaphore ; tout
 *	   relu ;
 *	4. les attentes (NVG_OP_WAIT, CTX_STATUS), quelques refus attendus (poignées, bornes), puis tout est rendu
 *	   et la VRAM prise revient à ce qu'elle était. */

#define TEST_LOG_FILE "/home/public/nvgpu-test.log"
#define T_CHUNK (4u << 20)
#define T_A 0x000000
#define T_C 0x100000
#define T_PUSH1 0x200000
#define T_PUSH2 0x210000
#define T_FENCE 0x220000
#define T_RES 0x221000
#define T_GRCE 0x230000
#define T_VA_CHUNK 0x0000000100000000ull
#define T_VA_B 0x0000000200000000ull
#define T_SIZE (1u << 20)

static long tchan = -1;
static int tbad, tgood;

/* un appel au service -> le résultat (0, E_*) ; out : a b c d rendus ; dout : les données rendues */
static long tcall(u64 op, u64 a, u64 b, u64 c, u64 d, const void *data, u32 len, u64 *out, void *dout, u32 dmax)
{
	static u64 m[64];
	memset(m, 0, sizeof m);
	m[0] = op;
	m[1] = a;
	m[2] = b;
	m[3] = c;
	m[4] = d;
	if (len > NVG_DATA_MAX)
		len = NVG_DATA_MAX;
	MSG32(m, 40) = len;
	if (len)
		memcpy((u8 *)m + NVG_MSG_DATA, data, len);
	long r = korin_sys2(SYS_SVC_CALL, tchan, m);
	if (r >= 0)
		r = (long)m[0];
	if (out)
		memcpy(out, m + 1, 32);
	if (dout)
		memcpy(dout, (u8 *)m + NVG_MSG_DATA, dmax < NVG_DATA_MAX ? dmax : NVG_DATA_MAX);
	return r;
}

static void tcheck(int ok, const char *what)
{
	if (ok)
		tgood++;
	else
		tbad++;
	slog("%s : %s\n", ok ? "  ok " : "  ÉCHEC", what);
}

/* ---- les commandes, écrites dans le morceau (struct tpush : un tampon de commandes du client) */
struct tpush {
	u32 *p;
	u64 va;
	u32 n, max, start;
};

static void tp_hdr(struct tpush *t, u32 op, u32 subc, u32 mthd, u32 n)
{
	if (t->n < t->max)
		t->p[t->n++] = (op << 29) | (n << 16) | (subc << 13) | (mthd >> 2);
}

static void tp_data(struct tpush *t, u32 v)
{
	if (t->n < t->max)
		t->p[t->n++] = v;
}

/* une méthode et ses n données, en adresses croissantes (SEC_OP INC_METHOD) */
static void tp_m(struct tpush *t, u32 subc, u32 mthd, u32 n, const u32 *v)
{
	tp_hdr(t, 1, subc, mthd, n);
	for (u32 i = 0; i < n; i++)
		tp_data(t, v[i]);
}

static void tp_1(struct tpush *t, u32 subc, u32 mthd, u32 v)
{
	tp_m(t, subc, mthd, 1, &v);
}

/* la suite depuis le dernier envoi -> l'entrée à donner */
static struct nvg_exec tp_take(struct tpush *t)
{
	struct nvg_exec e = {t->va + t->start * 4u, (t->n - t->start) * 4u, 0};
	t->start = t->n;
	return e;
}

/* nve0_bo_move_copy (lignes de 4 Ko), avec le sémaphore d'un mot de la copie si sem */
static void tp_copy(struct tpush *t, u32 subc, u64 src, u64 dst, u32 size, u64 sem, u32 payload)
{
	const u32 lines = size >= 0x1000 ? size >> 12 : 1, len = size >= 0x1000 ? 0x1000 : size;
	const u32 d[8] = {(u32)(src >> 32), (u32)src, (u32)(dst >> 32), (u32)dst, len, len, len, lines};
	tp_m(t, subc, NVC5B5_OFFSET_IN_UPPER, 8, d);
	u32 launch = NVC5B5_LAUNCH_DMA_NON_PIPELINED | NVC5B5_LAUNCH_DMA_FLUSH_ENABLE | NVC5B5_LAUNCH_DMA_SRC_PITCH |
		     NVC5B5_LAUNCH_DMA_DST_PITCH | (lines > 1 ? NVC5B5_LAUNCH_DMA_MULTI_LINE : 0);
	if (sem) {
		const u32 s[3] = {(u32)(sem >> 32), (u32)sem, payload};
		tp_m(t, subc, NVC5B5_SET_SEMAPHORE_A, 3, s);
		launch |= NVC5B5_LAUNCH_DMA_SEMAPHORE_ONE_WORD;
	}
	tp_1(t, subc, NVC5B5_LAUNCH_DMA, launch);
}

/* le sémaphore de l'hôte, horodaté (comme pb_host_sem de copy.h) */
static void tp_host_sem(struct tpush *t, u64 sem, u32 payload)
{
	const u32 s[3] = {(u32)sem, (u32)(sem >> 32), payload};
	const u32 m[4] = {0, 0, 0, NVC46F_MEM_OP_D_OPERATION_MEMBAR};
	tp_m(t, CHAN_PUSH_HOST, NVC46F_SEM_ADDR_LO, 3, s);
	tp_1(t, CHAN_PUSH_HOST, NVC46F_SEM_EXECUTE,
	     NVC46F_SEM_EXECUTE_RELEASE | NVC46F_SEM_EXECUTE_RELEASE_WFI_EN | NVC46F_SEM_EXECUTE_RELEASE_TIMESTAMP_EN);
	tp_m(t, CHAN_PUSH_HOST, NVC46F_MEM_OP_A, 4, m);
}

/* un lot, puis l'attente de sa barrière (NVG_OP_WAIT, et la barrière relue dans le morceau) -> 0 si fini */
static int texec_wait(u64 ctx, struct tpush *t, volatile struct nvg_fence *f, int ms, const char *what)
{
	struct nvg_exec e = tp_take(t);
	u64 out[4];
	long r = tcall(NVG_OP_EXEC, ctx, 1, 0, 0, &e, sizeof e, out, 0, 0);
	if (r < 0) {
		slog("   %s : EXEC refusé (%ld)\n", what, r);
		return -1;
	}
	const u64 v = out[0];
	long t0 = sys_time_ms();
	r = tcall(NVG_OP_WAIT, ctx, v, (u64)ms, 0, 0, 0, out, 0, 0);
	slog("   %s : lot de %u mots, barrière %lu : %s en %ld ms (barrière lue %lu, perte %#x)\n", what, e.bytes / 4,
	     (unsigned long)v, r == 0 ? "fini" : r == E_TIMEDOUT ? "PAS FINI" : "PERDU", sys_time_ms() - t0,
	     (unsigned long)f->value, f->lost);
	return r == 0 && f->value >= v ? 0 : -1;
}

static int test_client(void)
{
	int rc = 1;
	long buf = -1;
	u64 dev = 0, mem = 0, ctx1 = 0, ctx2 = 0;
	u64 out[4];
	struct nvg_info in;
	tchan = korin_sys2(SYS_SVC_OPEN, NVG_SVC_NAME, 0);
	if (tchan < 0) {
		slog("le service ne tourne pas : sudo nvgpu start d'abord\n");
		return 1;
	}
	slog("nvgpu test : essai du service (journal dans " TEST_LOG_FILE ")\n");

	slog("== 1. le GPU, un appareil, la mémoire\n");
	if (tcall(NVG_OP_INFO, 0, 0, 0, 0, 0, 0, 0, &in, sizeof in) < 0 || in.version != NVG_VERSION) {
		slog("   INFO refusé (version %u)\n", in.version);
		goto out;
	}
	slog("   « %s » %04x:%04x rév. %02x, puce %03x, %u GPC, %u TPC, %u warps par SM, L2 %u Ko, VRAM %lu Mo "
	     "(tas %lu Mo), BAR %lu, adresses %lx .. %lx, service pid %u, état %u\n", in.name, in.vendor, in.device,
	     in.revision, in.chipset, in.gpc_count, in.tpc_count, in.max_warps_per_mp, in.l2_kb,
	     (unsigned long)(in.vram_total >> 20), (unsigned long)(in.vram_size >> 20), (unsigned long)in.bar_size,
	     (unsigned long)in.va_start, (unsigned long)in.va_end, in.pid, in.state);
	tcheck(in.state == 1 && in.chipset == 0x167 && in.cls_compute == TURING_COMPUTE_A, "INFO : un TU117 prêt");
	tcall(NVG_OP_VRAM_USED, 0, 0, 0, 0, 0, 0, out, 0, 0);
	const u64 vram_before = out[0];
	u64 ts0 = 0, ts1 = 0;
	tcall(NVG_OP_TIMESTAMP, 0, 0, 0, 0, 0, 0, out, 0, 0);
	ts0 = out[0];
	sys_sleep(2);
	tcall(NVG_OP_TIMESTAMP, 0, 0, 0, 0, 0, 0, out, 0, 0);
	ts1 = out[0];
	tcheck(ts1 > ts0, "TIMESTAMP : l'heure du GPU avance");
	if (tcall(NVG_OP_DEV_CREATE, 0, 0, 0, 0, 0, 0, out, 0, 0) < 0) {
		tcheck(0, "DEV_CREATE");
		goto out;
	}
	dev = out[0];
	buf = korin_sys1(SYS_BUF_CREATE, T_CHUNK);
	if (buf < 0 || korin_sys2(SYS_BUF_GRANT, buf, in.pid) < 0) {
		slog("   morceau de 4 Mo refusé (%ld)\n", buf);
		goto out;
	}
	u8 *cpu = (u8 *)korin_sys1(SYS_BUF_MAP, buf);
	long r = tcall(NVG_OP_CHUNK, (u64)buf, 0, 0, 0, 0, 0, out, 0, 0);
	tcheck(r == 0 && out[1] == T_CHUNK, "CHUNK : le morceau donné au service");
	if (r < 0)
		goto out;
	r = tcall(NVG_OP_VRAM_ALLOC, dev, T_SIZE, 0x10000, 0, 0, 0, out, 0, 0);
	tcheck(r == 0, "VRAM_ALLOC : 1 Mo de VRAM (B)");
	if (r < 0)
		goto out;
	mem = out[0];
	{
		struct nvg_bind b[2] = {{T_VA_CHUNK, T_CHUNK, NVG_BIND_GART, (u32)buf, 0, 0, 0},
					{T_VA_B, T_SIZE, NVG_BIND_VRAM, (u32)mem, 0, 0, 0}};
		r = tcall(NVG_OP_BIND, dev, 2, 0, 0, b, sizeof b, 0, 0, 0);
		tcheck(r == 0, "BIND : le morceau en GART, B en VRAM");
		if (r < 0)
			goto out;
		struct nvg_bind bad = {T_VA_CHUNK + 0x10, 0x1000, NVG_BIND_GART, (u32)buf, 0, 0, 0};
		tcheck(tcall(NVG_OP_BIND, dev, 1, 0, 0, &bad, sizeof bad, 0, 0, 0) == E_INVAL,
		       "BIND refusé : adresse pas alignée");
		struct nvg_bind big = {T_VA_CHUNK, 2 * T_CHUNK, NVG_BIND_GART, (u32)buf, 0, 0, 0};
		tcheck(tcall(NVG_OP_BIND, dev, 1, 0, 0, &big, sizeof big, 0, 0, 0) == E_INVAL,
		       "BIND refusé : plus grand que le morceau");
		struct nvg_bind hi = {NVG_VA_END, 0x1000, NVG_BIND_GART, (u32)buf, 0, 0, 0};
		tcheck(tcall(NVG_OP_BIND, dev, 1, 0, 0, &hi, sizeof hi, 0, 0, 0) == E_INVAL,
		       "BIND refusé : les adresses du service");
	}
	/* A : un motif ; C : 0xcc */
	{
		u32 x = 0x12345678;
		for (u32 i = 0; i < T_SIZE; i++) {
			x = x * 1664525u + 1013904223u;
			cpu[T_A + i] = (u8)(x >> 24);
		}
		memset(cpu + T_C, 0xcc, T_SIZE);
		memset(cpu + T_FENCE, 0xee, 0x1000);
		memset(cpu + T_RES, 0, 0x1000);
		memset(cpu + T_GRCE, 0, 0x1000);
	}
	volatile struct nvg_fence *f1 = (volatile struct nvg_fence *)(cpu + T_FENCE);
	volatile struct nvg_fence *f2 = (volatile struct nvg_fence *)(cpu + T_FENCE + 0x10);
	volatile u32 *res = (volatile u32 *)(cpu + T_RES);
	const u64 va_a = T_VA_CHUNK + T_A, va_c = T_VA_CHUNK + T_C, va_res = T_VA_CHUNK + T_RES;

	slog("== 2. un contexte de copie : B (VRAM, remise à zéro) -> C, A -> B -> C, débit\n");
	r = tcall(NVG_OP_CTX_CREATE, dev, NVG_ENGINE_COPY, (u64)buf, T_FENCE, 0, 0, out, 0, 0);
	tcheck(r == 0, "CTX_CREATE COPY");
	if (r < 0)
		goto out;
	ctx1 = out[0];
	slog("   contexte %#lx : canal %lu\n", (unsigned long)ctx1, (unsigned long)out[2]);
	tcheck(f1->value == 0 && f1->lost == 0, "la barrière mise à zéro par le service");
	{
		struct tpush t = {(u32 *)(cpu + T_PUSH1), T_VA_CHUNK + T_PUSH1, 0, 0x10000 / 4, 0};
		tp_1(&t, CHAN_PUSH_CE, NVC46F_SET_OBJECT, TURING_DMA_COPY_A);
		tp_copy(&t, CHAN_PUSH_CE, T_VA_B, va_c, T_SIZE, 0, 0);
		int w = texec_wait(ctx1, &t, f1, 2000, "B -> C");
		u32 nz = 0;
		for (u32 i = 0; i < T_SIZE; i++)
			nz += cpu[T_C + i] != 0;
		tcheck(w == 0 && nz == 0, "la VRAM neuve est à zéro (B -> C)");
		if (nz)
			slog("   %u octet(s) de C pas à zéro (premiers : %02x %02x %02x %02x)\n", nz, cpu[T_C], cpu[T_C + 1],
			     cpu[T_C + 2], cpu[T_C + 3]);
		memset(cpu + T_C, 0xcc, T_SIZE);
		tp_copy(&t, CHAN_PUSH_CE, va_a, T_VA_B, T_SIZE, 0, 0);
		tp_copy(&t, CHAN_PUSH_CE, T_VA_B, va_c, T_SIZE, 0, 0);
		w = texec_wait(ctx1, &t, f1, 2000, "A -> B -> C");
		tcheck(w == 0 && !memcmp(cpu + T_C, cpu + T_A, T_SIZE), "A -> B (VRAM) -> C : C == A octet pour octet");
		memset(cpu + T_C, 0xcc, T_SIZE);
		t.n = t.start = 0; /* (tout le premier lot est fini : le tampon resert) */
		tp_host_sem(&t, va_res + 0x00, 0xb0);
		for (int i = 0; i < 64; i++)
			tp_copy(&t, CHAN_PUSH_CE, va_a, T_VA_B, T_SIZE, 0, 0);
		tp_host_sem(&t, va_res + 0x10, 0xb1);
		for (int i = 0; i < 64; i++)
			tp_copy(&t, CHAN_PUSH_CE, T_VA_B, va_c, T_SIZE, 0, 0);
		tp_host_sem(&t, va_res + 0x20, 0xb2);
		w = texec_wait(ctx1, &t, f1, 5000, "débit (2 x 64 Mo)");
		const u64 t0 = res[2] | (u64)res[3] << 32, t1 = res[6] | (u64)res[7] << 32, t2 = res[10] | (u64)res[11] << 32;
		const int ts_ok = w == 0 && res[0] == 0xb0 && res[4] == 0xb1 && res[8] == 0xb2 && t1 > t0 && t2 > t1;
		if (ts_ok)
			slog("   débit (heure du GPU) : vers la VRAM %lu Mo/s, depuis %lu Mo/s\n",
			     (unsigned long)(64ull * T_SIZE * 1000 / (t1 - t0)), (unsigned long)(64ull * T_SIZE * 1000 / (t2 - t1)));
		tcheck(ts_ok && !memcmp(cpu + T_C, cpu + T_A, T_SIZE), "débit : 128 copies, sémaphores horodatés, C == A");
	}

	slog("== 3. un contexte comme celui de NVK : canal GR (contexte doré), copie, 2D, 3D, M2MF, calcul\n");
	r = tcall(NVG_OP_CTX_CREATE, dev, NVG_ENGINE_ALL, (u64)buf, T_FENCE + 0x10, 0, 0, out, 0, 0);
	tcheck(r == 0 && out[1] == NVG_ENGINE_ALL, "CTX_CREATE copie + 2D + 3D + M2MF + calcul (canal GR)");
	if (r < 0)
		goto out;
	ctx2 = out[0];
	slog("   contexte %#lx : canal %lu\n", (unsigned long)ctx2, (unsigned long)out[2]);
	{
		struct tpush t = {(u32 *)(cpu + T_PUSH2), T_VA_CHUNK + T_PUSH2, 0, 0x10000 / 4, 0};
		/* les sous-canaux de NVK (nv_push.h : SUBC_NV9097 0, NV90C0 1, NV9039 2, NV902D 3, NV90B5 4) */
		tp_1(&t, 1, NVC46F_SET_OBJECT, TURING_COMPUTE_A);
		tp_1(&t, 0, NVC46F_SET_OBJECT, TURING_A);
		tp_1(&t, 2, NVC46F_SET_OBJECT, KEPLER_INLINE_TO_MEMORY_B);
		tp_1(&t, 3, NVC46F_SET_OBJECT, FERMI_TWOD_A);
		tp_1(&t, 4, NVC46F_SET_OBJECT, TURING_DMA_COPY_A);
		const u64 sc = va_res + 0x100, s3 = va_res + 0x104, sce = va_res + 0x108, i2m = va_res + 0x200;
		/* NVC5C0 SET_REPORT_SEMAPHORE_A..D : RELEASE, un mot */
		const u32 c0[4] = {(u32)(sc >> 32), (u32)sc, 0xc0c0c0c0u, 1u << 28};
		tp_m(&t, 1, 0x1b00, 4, c0);
		/* NVC597 SET_REPORT_SEMAPHORE_A..D : RELEASE, après les écritures, PIPELINE_LOCATION_ALL, un mot */
		const u32 c3[4] = {(u32)(s3 >> 32), (u32)s3, 0x3d3d3d3du, (1u << 28) | (0xfu << 12) | (1u << 4)};
		tp_m(&t, 0, 0x1b00, 4, c3);
		/* NVA140 : LINE_LENGTH_IN, LINE_COUNT, OFFSET_OUT_UPPER, OFFSET_OUT, puis LAUNCH_DMA (PITCH, FLUSH_ONLY)
		 * et les données en ligne (LOAD_INLINE_DATA) par un en-tête « un seul incrément » */
		const u32 l[4] = {64, 1, (u32)(i2m >> 32), (u32)i2m};
		tp_m(&t, 2, 0x0180, 4, l);
		tp_hdr(&t, 5, 2, 0x01b0, 17);
		tp_data(&t, 1u | (1u << 4));
		for (u32 i = 0; i < 16; i++)
			tp_data(&t, 0x12340000u + i);
		tp_copy(&t, 4, va_a, T_VA_CHUNK + T_GRCE, 0x1000, sce, 0xce0ce0ceu);
		int w = texec_wait(ctx2, &t, f2, 2000, "le lot du canal GR");
		tcheck(w == 0, "le canal GR exécute (barrière de l'hôte après le lot)");
		tcheck(res[0x100 / 4] == 0xc0c0c0c0u, "sémaphore de TURING_COMPUTE_A écrit");
		tcheck(res[0x104 / 4] == 0x3d3d3d3du, "sémaphore de TURING_A écrit");
		int i2m_ok = 1;
		for (u32 i = 0; i < 16; i++)
			i2m_ok &= res[0x200 / 4 + i] == 0x12340000u + i;
		tcheck(i2m_ok, "64 octets écrits par KEPLER_INLINE_TO_MEMORY_B");
		tcheck(res[0x108 / 4] == 0xce0ce0ceu && !memcmp(cpu + T_GRCE, cpu + T_A, 0x1000),
		       "4 Ko copiés par la copie du canal GR, son sémaphore écrit");
		slog("   résultats : calcul %08x, 3D %08x, copie %08x, M2MF %08x %08x .. %08x\n", res[0x40], res[0x41],
		     res[0x42], res[0x80], res[0x81], res[0x8f]);
	}

	slog("== 4. attentes, refus attendus, fin\n");
	{
		r = tcall(NVG_OP_CTX_STATUS, ctx2, 0, 0, 0, 0, 0, out, 0, 0);
		tcheck(r == 0 && out[0] == out[1] && out[2] == 0, "CTX_STATUS : tout fini, vivant");
		tcheck(tcall(NVG_OP_WAIT, ctx2, out[1] + 1, 10, 0, 0, 0, 0, 0, 0) == E_INVAL,
		       "WAIT refusé : une valeur jamais donnée");
		tcheck(tcall(NVG_OP_EXEC, ctx2 ^ 0x10000, 1, 0, 0, 0, 0, 0, 0, 0) == E_INVAL,
		       "EXEC refusé : poignée d'un autre âge");
		struct nvg_exec e = {NVG_VA_END, 64, 0};
		tcheck(tcall(NVG_OP_EXEC, ctx2, 1, 0, 0, &e, sizeof e, 0, 0, 0) == E_INVAL,
		       "EXEC refusé : commandes hors des adresses du client");
		tcheck(tcall(NVG_OP_CTX_CREATE, dev, 1u << 5, (u64)buf, T_FENCE + 0x20, 0, 0, 0, 0, 0) == E_INVAL,
		       "CTX_CREATE refusé : BIND n'est pas un canal");
		tcheck(tcall(NVG_OP_VRAM_FREE, dev, mem + 1, 0, 0, 0, 0, 0, 0, 0) == E_INVAL, "VRAM_FREE refusé : poignée");
		if (!sysfront_rights() && korin_sys1(SYS_PROC_UID, korin_sys0(SYS_GETPID)) > 0)
			tcheck(tcall(NVG_OP_STOP, 0, 0, 0, 0, 0, 0, 0, 0, 0) == E_PERM, "STOP refusé à un compte ordinaire");
		tcheck(tcall(NVG_OP_CHUNK_FREE, (u64)buf, 0, 0, 0, 0, 0, 0, 0, 0) == E_BUSY,
		       "CHUNK_FREE refusé : une barrière y est");
	}
	r = tcall(NVG_OP_CTX_DESTROY, ctx1, 0, 0, 0, 0, 0, 0, 0, 0);
	r |= tcall(NVG_OP_CTX_DESTROY, ctx2, 0, 0, 0, 0, 0, 0, 0, 0);
	tcheck(r == 0, "CTX_DESTROY des deux contextes");
	ctx1 = ctx2 = 0;
	tcheck(tcall(NVG_OP_VRAM_FREE, dev, mem, 0, 0, 0, 0, 0, 0, 0) == 0, "VRAM_FREE");
	mem = 0;
	tcheck(tcall(NVG_OP_CHUNK_FREE, (u64)buf, 0, 0, 0, 0, 0, 0, 0, 0) == 0, "CHUNK_FREE");
	tcheck(tcall(NVG_OP_DEV_DESTROY, dev, 0, 0, 0, 0, 0, 0, 0, 0) == 0, "DEV_DESTROY");
	dev = 0;
	tcall(NVG_OP_VRAM_USED, 0, 0, 0, 0, 0, 0, out, 0, 0);
	tcheck(out[0] == vram_before && out[2] == 0, "la VRAM prise revient à ce qu'elle était");
	rc = 0;
out:
	if (ctx1)
		tcall(NVG_OP_CTX_DESTROY, ctx1, 0, 0, 0, 0, 0, 0, 0, 0);
	if (ctx2)
		tcall(NVG_OP_CTX_DESTROY, ctx2, 0, 0, 0, 0, 0, 0, 0, 0);
	if (dev)
		tcall(NVG_OP_DEV_DESTROY, dev, 0, 0, 0, 0, 0, 0, 0, 0);
	if (buf >= 0)
		korin_sys1(SYS_BUF_FREE, buf);
	if (rc == 0 && !tbad)
		slog("RÉUSSI : %d vérifications ; copie par le moteur de copie, canal GR avec calcul, 3D, M2MF et copie, "
		     "à travers le service\n", tgood);
	else
		slog("ÉCHEC : %d vérification(s) fausse(s) sur %d%s\n", tbad, tbad + tgood,
		     rc ? " (arrêté avant la fin : voir plus haut)" : "");
	if (tee)
		save_file(TEST_LOG_FILE, tee, tee_len);
	return rc || tbad ? 1 : 0;
}

/* nvgpu status | stop : une demande au service */
static int svc_front(int stop)
{
	tchan = korin_sys2(SYS_SVC_OPEN, NVG_SVC_NAME, 0);
	if (tchan < 0) {
		slog("le service ne tourne pas (sudo nvgpu start)\n");
		return 1;
	}
	char t[NVG_DATA_MAX + 1];
	memset(t, 0, sizeof t);
	long r = tcall(stop ? NVG_OP_STOP : NVG_OP_STATUS, 0, 0, 0, 0, 0, 0, 0, t, NVG_DATA_MAX);
	if (r < 0) {
		slog("%s refusé (%ld)%s\n", stop ? "arrêt" : "état", r, r == E_PERM ? " : sudo nvgpu stop" : "");
		return 1;
	}
	if (!stop) {
		slog("%s", t);
		return 0;
	}
	slog("arrêt demandé : le service rend tout et arrête GSP-RM (journal dans " NVG_LOG_FILE ")\n");
	for (int i = 0; i < 200; i++) {
		if (korin_sys2(SYS_SVC_OPEN, NVG_SVC_NAME, 0) < 0) {
			slog("service arrêté\n");
			return 0;
		}
		sys_sleep(100);
	}
	slog("le service répond encore après 20 s : voir le journal\n");
	return 1;
}
