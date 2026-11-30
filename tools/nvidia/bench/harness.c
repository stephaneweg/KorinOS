#define main nvgpu_main
#include "nvgpu.c"
#undef main
static u8 *bar0, *dmabuf; static long dmalen;
long sys_open(const char *p, long fl) { char q[512]; snprintf(q, sizeof q, "%s%s", getenv("ROOT"), p); FILE *f = fopen(q, "rb"); return f ? (long)(intptr_t)f : -2; }
long sys_read(long fd, void *b, u64 n) { return fread(b, 1, n, (FILE *)(intptr_t)fd); }
long sys_write(long fd, const void *b, u64 n) { return n; }
long sys_close(long fd) { fclose((FILE *)(intptr_t)fd); return 0; }
long sys_sleep(long ms) { return 0; }
long korin_sys2(long n, long a, void *b) {
	if (n == SYS_DEV_MAP) return (long)(intptr_t)bar0;
	dmabuf = aligned_alloc(4096, a); dmalen = a; *(long *)b = 0x123456000; return (long)(intptr_t)dmabuf; }
long pci_open(long t) { return 0; }
long pci_find_class(u32 c, u32 m, long *from, struct pci_info *f) { if (*from) return -1; *from = 1; memset(f, 0, sizeof *f);
	f->vendor = 0x10de; f->device = 0x1fbc; f->cls = 3; f->addr = 0x100; f->bar[0] = 0x6d000000; f->cap_pm = 0x60; return 0; }
void pci_format_addr(u32 a, char *s) { strcpy(s, "0000:01:00.0"); }
long pci_claim(u32 a, struct pci_info *c) { long z = 0; pci_find_class(0, 0, &z, c); return 0; }
long pci_release(u32 a) { return 0; }
u64 pci_cfg_read(u32 a, unsigned o, unsigned s) { return o == 4 ? 6 : 0; }
long pci_cfg_write(u32 a, unsigned o, unsigned s, u32 v) { printf("[cfg %x <- %x]\n", o, v); return 0; }
static void w32(u32 o, u32 v) { memcpy(bar0 + o, &v, 4); }
int main(int argc, char **argv) {
	bar0 = calloc(1, 16 << 20);
	FILE *f = fopen(argv[1], "rb"); fread(bar0 + 0x300000, 1, 1 << 20, f); fclose(f);
	w32(0, 0x167000a1); w32(0x100ce0, 0x207); w32(0x625f04, 0); w32(0x110000 + 0x100, 0x10); w32(0x110000 + 0x108, 0x40420100); w32(0x118128, 1); w32(0x118234, 0xff);
	char *av[] = {"nvgpu", "frts", argc > 2 ? argv[2] : "", 0};
	int r = nvgpu_main(argc > 2 ? 3 : 2, av);
	/* le DMEMMAPPER et la commande patchés */
	u8 *dm = dmabuf + 0x9a00;
	printf("rc %d ; init_cmd %x ; cmd :", r, *(u32 *)(dm + 0x360 + 0x2c));
	for (int i = 0; i < 11; i++) printf(" %08x", *(u32 *)(dm + 0x3b0 + 4 * i));
	printf("\nimage[0..16] :"); for (int i = 0; i < 16; i++) printf(" %02x", dmabuf[i]); printf("\n");
	return 0; }
