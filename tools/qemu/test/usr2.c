/* usr2 : envoie SIGUSR2 à un process (l'essai de -display korin,show=off : « montre-toi », docs/QEMU.md ; Korin n'a
 * pas de commande kill). Sans pid : celui de /tmp/vm.pid (-pidfile de vm.sh). */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
	long pid = argc > 1 ? strtol(argv[1], 0, 10) : 0;
	if (pid <= 0) {
		FILE *f = fopen("/tmp/vm.pid", "r");
		if (f) {
			if (fscanf(f, "%ld", &pid) != 1)
				pid = 0;
			fclose(f);
		}
	}
	if (pid <= 0) {
		fprintf(stderr, "usr2 : pas de pid (argument, ou /tmp/vm.pid)\n");
		return 1;
	}
	int r = kill((int) pid, SIGUSR2);
	printf("usr2 : SIGUSR2 -> %ld : %s\n", pid, r == 0 ? "ok" : "erreur");
	return r != 0;
}
