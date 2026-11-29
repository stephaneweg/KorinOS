#!/bin/sh
# mkfloppies.sh -- deux images de disquette de 1,44 Mo pour l'essai du lecteur de disquette de Machines virtuelles :
# le même secteur de démarrage (floppytest.asm, assemblé par fasm : KORIN_FASM de ~/korin-cloud/env.sh) et, au
# secteur 1, un texte différent ; la machine affiche chaque seconde le texte de la disquette qui est dans le lecteur.
#
#   sh tools/vmmanager/mkfloppies.sh DOSSIER     -> DOSSIER/disquette-a.img, DOSSIER/disquette-b.img
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${1:?dossier}
FASM=${KORIN_FASM:-fasm}
mkdir -p "$OUT"
"$FASM" "$HERE/floppytest.asm" "$OUT/boot.bin" >/dev/null
for d in a b; do
	f=$OUT/disquette-$d.img
	dd if=/dev/zero of="$f" bs=1024 count=1440 status=none
	dd if="$OUT/boot.bin" of="$f" conv=notrunc status=none
	if [ $d = a ]; then t="DISQUETTE A : premiere disquette"; else t="DISQUETTE B : la disquette a ete changee"; fi
	printf '%s\0' "$t" | dd of="$f" bs=512 seek=1 conv=notrunc status=none
done
rm -f "$OUT/boot.bin"
ls -l "$OUT"/disquette-?.img
