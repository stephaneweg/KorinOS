#!/bin/sh
# Banc d'essai du service nvgpu (étape 4) : construit avec ASan/UBSan, lance chaque mode (svc_harness.c), puis les
# assertions de taille et les drapeaux des canaux contre les en-têtes de nouveau (ref/check4.c), puis la non-régression
# de « nvgpu copy » et « gsp » (run_copy_tests.sh).
set -e
D=$(cd "$(dirname "$0")" && pwd)
S=/home/user/KorinOS/src/svc/nvgpu
cd "$D"
gcc -std=gnu11 -g -O1 -Wall -Wextra -fsanitize=address,undefined -Iinc2 -I$S svc_harness.c -o svch
for m in 0 20 21 23 24 25 26; do
	ASAN_OPTIONS=detect_leaks=0 ROOT=$D/root ./svch ../vbios2.rom $m > s$m.txt 2>&1 || true
	echo "service, mode $m : $(grep -c 'runtime error\|AddressSanitizer' s$m.txt) erreur(s) de sanitizer ; $(tail -1 s$m.txt)"
done
gcc -std=gnu11 -Wall -Iref ref/check4.c -o ref/check4 && ./ref/check4
gcc -std=c11 -Wall -Wextra -pedantic -fsyntax-only -x c - <<'X'
#include "/home/user/KorinOS/src/svc/nvgpu/nvgpu_proto.h"
int main(void) { return (int)sizeof(struct nvg_info); }
X
echo "nvgpu_proto.h : C11 strict sans erreur"
sh run_copy_tests.sh 2>&1 | grep -v "warning\|^ *[0-9]* |\|^ *|\|fake_kern.h:" || true
ROOT=$D/root ./copyh ../vbios2.rom gsp > g.txt 2>&1 || true
echo "gsp : $(tail -1 g.txt)"
