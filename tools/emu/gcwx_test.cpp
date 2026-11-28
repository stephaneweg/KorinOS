// gcwx_test.cpp -- le JIT x86-64 de gcemu en W^X (28/11/2026) : un petit programme PowerPC (une boucle, un appel, du
// code qui se modifie lui-même : stw puis icbi) traduit et exécuté avec un tampon de code jamais inscriptible et
// exécutable à la fois (codeAlloc en RW, codeProtect par mprotect). Sur Linux x86-64 (le NX y est appliqué) :
//     g++ -O2 -w -ffp-contract=off -Isrc/apps/gcemu -o /tmp/gcwx tools/emu/gcwx_test.cpp src/apps/gcemu/gc/*.cpp
//     /tmp/gcwx            W^X : r3 = 3000, r8 = 7, r5 = 42 -> code 0
//     /tmp/gcwx rwx        l'ancien tampon RWX (le journal w^x de Korin le note)
//     NOHOOK=1 /tmp/gcwx   tampon RW sans bascule : doit planter (l'essai voit bien une bascule oubliée)
// Pour Korin : la même ligne avec x86_64-onyx-elf-g++ -specs=build/pc/posix/lib/posix.specs, puis le programme lancé
// dans un terminal (QEMU : tools/pc/qemu_nvme.py).
#include "gc/gc.h"
#include <sys/mman.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <vector>
#include <stdlib.h>
using namespace gc;
static int nprot;
static void *alloc_rw (u32 n) { void *p = mmap (0, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); return p == MAP_FAILED ? 0 : p; }
static bool prot (void *p, u32 n, bool w)
{
	uintptr_t a = (uintptr_t) p & ~(uintptr_t) 4095, e = ((uintptr_t) p + n + 4095) & ~(uintptr_t) 4095;
	nprot++;
	return mprotect ((void *) a, e - a, w ? PROT_READ | PROT_WRITE : PROT_READ | PROT_EXEC) == 0;
}
static void be (std::vector<u8> &v, u32 off, u32 x) { v[off] = x >> 24; v[off + 1] = x >> 16; v[off + 2] = x >> 8; v[off + 3] = x; }
int main (int argc, char **argv)
{
	bool wx = argc < 2;
	codeAlloc = wx ? alloc_rw : [] (u32 n) -> void * { void *p = mmap (0, n, 7, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); return p == MAP_FAILED ? 0 : p; };
	if (wx && !getenv ("NOHOOK")) codeProtect = prot;
	const u32 B = 0x80003100;
	u32 prog[22] = {0};
	auto li = [] (int d, int s) { return (14u << 26) | (d << 21) | (s & 0xFFFF); };
	prog[0] = li (3, 0); prog[1] = li (4, 1000);
	prog[2] = (14u << 26) | (3 << 21) | (3 << 16) | 3;			// addi r3,r3,3
	prog[3] = (13u << 26) | (4 << 21) | (4 << 16) | 0xFFFF;			// addic. r4,r4,-1
	prog[4] = (16u << 26) | (4 << 21) | (2 << 16) | ((u32) -8 & 0xFFFC);	// bne -8
	prog[5] = (18u << 26) | ((20 - 5) * 4) | 1;				// bl T
	prog[6] = (15u << 26) | (6 << 21) | 0x38A0;				// lis r6,0x38A0
	prog[7] = (24u << 26) | (6 << 21) | (6 << 16) | 0x002A;			// ori r6,r6,0x2A  (li r5,42)
	prog[8] = (15u << 26) | (7 << 21) | 0x8000;				// lis r7,0x8000
	prog[9] = (24u << 26) | (7 << 21) | (7 << 16) | 0x3150;			// ori r7,r7,0x3150 (T)
	prog[10] = (36u << 26) | (6 << 21) | (7 << 16);				// stw r6,0(r7)
	prog[11] = (31u << 26) | (7 << 11) | (982 << 1);			// icbi 0,r7
	prog[12] = 0x7C0004AC; prog[13] = 0x4C00012C;				// sync, isync
	prog[14] = (31u << 26) | (5 << 21) | (8 << 16) | (5 << 11) | (444 << 1);	// mr r8,r5
	prog[15] = (18u << 26) | ((20 - 15) * 4) | 1;				// bl T
	prog[16] = 0x48000000;							// b .
	prog[20] = li (5, 7); prog[21] = 0x4E800020;				// T: li r5,7 ; blr
	std::vector<u8> dol (0x100 + sizeof prog, 0);
	be (dol, 0x00, 0x100); be (dol, 0x48, B); be (dol, 0x90, sizeof prog); be (dol, 0xE0, B);
	for (int i = 0; i < 22; i++) be (dol, 0x100 + i * 4, prog[i]);
	Machine *m = new Machine ();
	if (!m->loadDol (dol.data (), (u32) dol.size ())) { puts ("loadDol: échec"); return 1; }
	if (!m->jitEnable ()) { puts ("jitEnable: échec"); return 1; }
	for (int k = 0; k < 50 && !m->halted; k++) m->jitRun (m->cycles + 200000);
	printf ("%s : r3 = %u (3000), r8 = %u (7), r5 = %u (42), pc %08X, %llu blocs traduits, %d mprotect%s%s\n",
		wx ? "W^X" : "RWX", m->gpr[3], m->gpr[8], m->gpr[5], m->pc, (unsigned long long) m->jitCompiles, nprot,
		m->halted ? ", arrêt : " : "", m->halted ? m->haltMsg : "");
	return m->gpr[3] == 3000 && m->gpr[8] == 7 && m->gpr[5] == 42 ? 0 : 1;
}
