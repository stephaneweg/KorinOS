#!/bin/sh
# build.sh : libnvmm pour Korin PC (src/lib/nvmm : la libnvmm de NetBSD sur SYS_HV), en construction croisée par
# x86_64-onyx-elf sur la libposix du PC. Sortie : $OUT (défaut ~/korin-nvmm/out) :
#     include/nvmm.h, include/nvmm_compat.h, include/dev/nvmm/…, include/x86/cpu_extended_state.h, lib/libnvmm.a
# C'est le NVMM_DIR de tools/qemu/build.sh (accélérateur nvmm de QEMU). Voir docs/etude/HYPERVISEUR.md.
#     sh tools/nvmm/build.sh
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
TC=${KORIN_TOOLCHAINS:-/opt/toolchains}/x86_64-onyx-elf-14.2/bin/x86_64-onyx-elf-
POSIX=${POSIX:-$ROOT/build/pc/posix}
POSIX_OBJ=${POSIX_OBJ:-$HOME/.cache/korin-posix-x86_64}
OUT=${OUT:-$HOME/korin-nvmm/out}
[ -f "$POSIX/lib/posix.specs" ] || { echo "manque la libposix du PC : ARCH=x86_64 sh tools/posix/build.sh"; exit 1; }
[ -f "$POSIX_OBJ/armpi_sys.h" ] || { echo "manque $POSIX_OBJ/armpi_sys.h (tools/posix/build.sh)"; exit 1; }
S=$ROOT/src/lib/nvmm
ABI=$ROOT/src/kernel/arch/x86_64/nvmm/abi
mkdir -p "$OUT/obj" "$OUT/lib" "$OUT/include/dev/nvmm/x86" "$OUT/include/x86"
${TC}gcc -specs="$POSIX/lib/posix.specs" -O2 -Wall -Wno-dangling-pointer -D_GNU_SOURCE \
	-include "$S/nvmm_compat.h" -I"$S/include" -I"$S" -I"$ABI" -I"$ROOT/src/lib/posix" -I"$POSIX_OBJ" \
	-c "$S/libnvmm.c" -o "$OUT/obj/libnvmm.o"
rm -f "$OUT/lib/libnvmm.a"
${TC}ar rcs "$OUT/lib/libnvmm.a" "$OUT/obj/libnvmm.o"
cp "$S/nvmm.h" "$S/nvmm_compat.h" "$OUT/include/"
cp "$ABI/dev/nvmm/nvmm.h" "$ABI/dev/nvmm/nvmm_ioctl.h" "$OUT/include/dev/nvmm/"
cp "$ABI/dev/nvmm/x86/nvmm_x86.h" "$OUT/include/dev/nvmm/x86/"
cp "$ABI/x86/cpu_extended_state.h" "$OUT/include/x86/"
echo "libnvmm : $OUT/lib/libnvmm.a"
