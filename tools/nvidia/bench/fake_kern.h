/* fake_kern.h : un faux noyau de Korin pour les bancs d'essai (inclus après nvgpu.c) : DEV_MAP, DMA_ALLOC, les
 * tampons partagés (BUF_*), les services (SVC_* : un appel du client fait tourner le service dans le même fil), les
 * pids (le service 10, le client 20). Les adresses « physiques » croissent à partir de 4 Gio. */
#define SVC_PID 10
#define CLI_PID 20
int fake_admin;
static int cur_pid = SVC_PID;
static u8 *bar0;
static long fake_ms;
static int faults, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { faults++; printf("[FAUX] *** FAUTE : " __VA_ARGS__); printf("\n"); } } while (0)

static struct { u8 *va; u64 pa, size; int buf; } dma[1024];
static int ndma;
static u64 next_pa = 0x100000000ull;

static u8 *p2v(u64 pa, u64 len)
{
	for (int i = 0; i < ndma; i++)
		if (pa >= dma[i].pa && pa + len <= dma[i].pa + dma[i].size) {
			if (dma[i].buf < 0) {
				printf("[FAUX] *** accès du GPU à un tampon rendu (%lx)\n", (unsigned long)pa);
				faults++;
				return 0;
			}
			return dma[i].va + (pa - dma[i].pa);
		}
	return 0;
}

static u8 *fake_dma(u64 size, u64 *pa, int buf)
{
	u64 sz = (size + 0xfff) & ~0xfffull;
	u8 *va = aligned_alloc(4096, sz);
	memset(va, buf ? 0 : 0xa5, sz); /* (DMA : des 0xa5, pour voir si le pilote met à zéro lui-même) */
	dma[ndma].va = va, dma[ndma].pa = next_pa, dma[ndma].size = sz, dma[ndma].buf = buf;
	ndma++;
	*pa = next_pa;
	next_pa += sz + 0x1000;
	return va;
}

/* ---- les tampons partagés */
static struct { int used, owner, grant, map_owner, map_svc, d; u8 *va; u64 pa, size; } fbuf[128];
static int fbuf_live(void)
{
	int n = 0;
	for (int i = 0; i < 128; i++)
		n += fbuf[i].used;
	return n;
}

static long buf_op(long n, long a, long b)
{
	switch (n) {
	case SYS_BUF_CREATE: {
		for (int i = 0; i < 128; i++)
			if (!fbuf[i].used) {
				u64 pa;
				fbuf[i].va = fake_dma((u64)a, &pa, 1);
				fbuf[i].d = ndma - 1;
				fbuf[i].used = 1, fbuf[i].owner = cur_pid, fbuf[i].grant = 0, fbuf[i].pa = pa;
				fbuf[i].size = ((u64)a + 0xfff) & ~0xfffull;
				fbuf[i].map_owner = 1, fbuf[i].map_svc = 0;
				return i;
			}
		return E_NOMEM;
	}
	case SYS_BUF_GRANT:
		if (a < 0 || a >= 128 || !fbuf[a].used || fbuf[a].owner != cur_pid)
			return E_PERM;
		fbuf[a].grant = (int)b;
		return 0;
	case SYS_BUF_MAP:
		if (a < 0 || a >= 128 || !fbuf[a].used)
			return E_INVAL;
		if (cur_pid == fbuf[a].owner)
			fbuf[a].map_owner = 1;
		else if (cur_pid == fbuf[a].grant)
			fbuf[a].map_svc = 1;
		else
			return E_PERM;
		return (long)(intptr_t)fbuf[a].va;
	case SYS_BUF_INFO: {
		if (a < 0 || a >= 128 || !fbuf[a].used)
			return E_INVAL;
		u64 *o = (u64 *)(intptr_t)b;
		o[0] = cur_pid == SVC_PID ? fbuf[a].pa : 0, o[1] = fbuf[a].size, o[2] = (u64)fbuf[a].owner, o[3] = (u64)fbuf[a].grant;
		return 0;
	}
	case SYS_BUF_FREE:
		if (a < 0 || a >= 128 || !fbuf[a].used)
			return E_INVAL;
		if (cur_pid == fbuf[a].owner && fbuf[a].map_owner)
			fbuf[a].map_owner = 0;
		else if (cur_pid == fbuf[a].grant && fbuf[a].map_svc)
			fbuf[a].map_svc = 0;
		else
			return E_INVAL;
		if (!fbuf[a].map_owner && !fbuf[a].map_svc) { /* la dernière référence : les pages rendues */
			memset(fbuf[a].va, 0xdd, fbuf[a].size);
			dma[fbuf[a].d].buf = -1;
			fbuf[a].used = 0;
		}
		return 0;
	}
	return E_INVAL;
}

/* ---- les services : un seul, « nvgpu » */
static int svc_registered;
static long fake_req, reply_req;
static u64 reply_msg[64];
static void tick(void);
static long fake_call(u64 *m);

long ksys(long n, long a, long b, long c)
{
	(void)c;
	switch (n) {
	case SYS_DEV_MAP:
		return (long)(intptr_t)bar0;
	case SYS_DMA_ALLOC: {
		u64 pa;
		u8 *va = fake_dma((u64)a, &pa, 0);
		*(long *)(intptr_t)b = (long)pa;
		return (long)(intptr_t)va;
	}
	case SYS_GETPID:
		return cur_pid;
	case SYS_PROC_FLAGS:
		return 0x102; /* (droits ; sortie dans un tube : vslog écrit tout) */
	case SYS_WS_SIGNAL:
		return -19;
	case SYS_PROC_UID:
		return 1000;
	case SYS_BUF_CREATE: case SYS_BUF_GRANT: case SYS_BUF_MAP: case SYS_BUF_FREE: case SYS_BUF_INFO:
		return buf_op(n, a, b);
	case SYS_SVC_REGISTER:
		if (svc_registered)
			return -17;
		svc_registered = 1;
		return 1;
	case SYS_SVC_OPEN:
		return svc_registered && !strcmp((const char *)(intptr_t)a, "nvgpu") ? 5 : E_NOENT;
	case SYS_SVC_CALL:
		return fake_call((u64 *)(intptr_t)b);
	case SYS_SVC_REPLY:
		memcpy(reply_msg, (void *)(intptr_t)b, 48);
		reply_req = a;
		return 0;
	case SYS_SVC_NEXT:
		return 0;
	case SYS_THREAD_CREATE:
		return 2;
	case SYS_THREAD_EXIT:
		return 0;
	}
	printf("[FAUX] appel système %ld inattendu\n", n);
	faults++;
	return -38;
}
