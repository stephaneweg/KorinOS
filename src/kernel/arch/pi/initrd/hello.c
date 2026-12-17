/* hello : premier process du noyau en C du Pi, build d'essai (le hello.asm du PC, en C pour AArch64).
 * Écrit trois lignes, une par seconde, avec son pid, puis s'arrête (code 0). Sert aussi à btest
 * (MOD_LAUNCH). */
#include <stdint.h>

#include <korin/syscall_nr.h>

#include "../../pc/initrd/lib/sc.h"

static char *copy(char *d, const char *s)
{
	while (*s)
		*d++ = *s++;
	return d;
}

static char *decimal(char *d, uint64_t v)
{
	char b[20];
	int i = 20;
	do
		b[--i] = (char)('0' + v % 10);
	while (v /= 10);
	while (i < 20)
		*d++ = b[i++];
	return d;
}

ENTRY_ATTR void _start(void)
{
	uint64_t pid = (uint64_t)korin_syscall(SYS_GETPID, 0, 0, 0, 0, 0, 0);
	for (uint64_t round = 1; round <= 3; round++) {
		char line[128], *p = line;
		p = copy(p, "Bonjour depuis le process ");
		p = decimal(p, pid);
		p = copy(p, " (mode utilisateur), tour ");
		p = decimal(p, round);
		*p++ = '\n';
		korin_syscall(SYS_PRINT, (uint64_t)line, (uint64_t)(p - line), 0, 0, 0, 0);
		korin_syscall(SYS_SLEEP, 1000, 0, 0, 0, 0, 0);
	}
	korin_syscall(SYS_EXIT, 0, 0, 0, 0, 0, 0);
	for (;;)
		;
}
