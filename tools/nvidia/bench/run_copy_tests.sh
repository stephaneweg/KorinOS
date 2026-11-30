#!/bin/sh
# Banc d'essai de « nvgpu copy » : construit (ASan/UBSan), lance les modes, vérifie la copie de « gsp », recompile
# les assertions de taille contre les en-têtes de nouveau (ref/check2.c) et les drapeaux du canal (ref/check3.c).
set -e
D=$(cd "$(dirname "$0")" && pwd)
S=/home/user/KorinOS/src/svc/nvgpu
cd "$D"
gcc -std=gnu11 -g -O1 -Wall -Wextra -fsanitize=address,undefined -Iinc2 -I$S copy_harness.c -o copyh
for m in "0" "0 ptsys" "10" "11" "12" "13" "10 ptsys" "12 ptsys" "0 chid=9"; do
	set -- $m
	ROOT=$D/root ./copyh ../vbios2.rom copy $m > c_$1_$2.txt 2>&1 || true
	echo "mode $m : $(grep -c 'runtime error\|AddressSanitizer' c_$1_$2.txt) erreur(s) de sanitizer ; $(grep '^---- .*vérif' c_$1_$2.txt)"
done
gcc -std=gnu11 -g -O1 -Wall -Wextra -fsanitize=address,undefined -Iinc2 -I$S gsp_harness.c -o t0 2>/dev/null || true
ROOT=$D/root ./t0 ../vbios2.rom gsp > new_gsp.txt 2>&1
diff -q base_gsp.txt new_gsp.txt && echo "gsp : journal identique à celui d'avant le découpage"
gcc -std=gnu11 -Wall -Iref -fsyntax-only ref/check2.c && echo "check2 : $(grep -c 'NVRM_ASSERT\|_Static_assert' ref/check2.c) assertions vraies contre nouveau"
gcc -std=gnu11 -Iref ref/check3.c -o ref/check3 2>/dev/null && ./ref/check3 | head -3
