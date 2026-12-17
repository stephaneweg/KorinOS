#!/bin/sh
# Construit le noyau commun en C pour le Raspberry Pi (docs/etude/NOYAU-PI-C.md) :
#   build/pi/kernel8.img        Pi 4 (BCM2711)
#   build/pi/kernel_2712.img    Pi 5 (BCM2712, jamais essayé)
# avec la chaîne aarch64-onyx-elf (C et .S) ; le noyau asm (build.ps1) n'est pas touché.
# KORIN_TEST=1 : build d'essai, avec le moniteur du noyau, et build/pi/initrd.mod : les programmes d'essai
# du PC (src/kernel/arch/pc/initrd/*.c) construits pour AArch64, en module de démarrage
# (tools/pi/qemu_kernel.py --modules build/pi/initrd.mod).
# SCREEN_W / SCREEN_H : taille de l'écran demandée au firmware (1024 x 768 par défaut, celle des essais sous QEMU).
# Sans KORIN_TEST, aussi les noyaux de la carte, à 800 x 600 (comme Onyx sur le PocketTerm) : build/pi/card/,
# que build.ps1 (sd, min) et tools/pkg/publish.sh mettent sur la carte et dans le paquet armpi ; une autre taille
# vient de « ecran=LxH » dans /etc/options.txt (lu à BOOT_READY, le volet Écran de Réglages l'écrit).
set -e
cd "$(dirname "$0")/../.."

OUT=${PI_OUT:-build/pi}
TC=${KORIN_TOOLCHAINS:-/opt/toolchains}/aarch64-onyx-elf-14.2/bin
CC=$TC/aarch64-onyx-elf-gcc
OBJCOPY=$TC/aarch64-onyx-elf-objcopy
SCREEN_W=${SCREEN_W:-1024}
SCREEN_H=${SCREEN_H:-768}

GEN=$OUT/gen/korin
mkdir -p "$GEN"
# numéros des appels système : tirés de src/inc/syscalls.inc (seule source, comme tools/pc/build.sh)
{
	echo "/* Tiré de src/inc/syscalls.inc par tools/pi/kernel.sh : ne pas modifier. */"
	echo "#ifndef KORIN_SYSCALL_NR_H"
	echo "#define KORIN_SYSCALL_NR_H"
	sed -n 's/^\(SYS_[A-Z0-9_]*\)[[:space:]]*=[[:space:]]*\(0x[0-9A-Fa-f]*\).*/#define \1 \2/p' src/inc/syscalls.inc
	echo "#endif"
} >"$GEN/syscall_nr.h"
# la police de la console (src/kernel/font8x16.inc, la même que le Pi asm et le PC)
{
	echo "/* Tiré de src/kernel/font8x16.inc par tools/pi/kernel.sh */"
	echo "	.section .rodata"
	echo "	.global font_glyphs"
	echo "font_glyphs:"
	sed -n 's/^[[:space:]]*db[[:space:]]*\([^;]*\).*/	.byte \1/p' src/kernel/font8x16.inc
} >"$OUT/gen/font.S"

CORE="console lib pmm kheap sched proc thread mm svc hw sys signal ipc image kits boot ws elf initrd syscall sha256"
A64="cpu traps gic vm mmu sigframe fdt"
CFLAGS="-std=gnu11 -O2 -g0 -Wall -Wextra -Werror -ffreestanding -fno-stack-protector -fno-pic -fno-pie
-march=armv8-a -mgeneral-regs-only -mno-outline-atomics -fno-asynchronous-unwind-tables
-fno-tree-loop-distribute-patterns -fno-omit-frame-pointer -Isrc/kernel/include -I$OUT/gen"
if [ -n "$KORIN_TEST" ]; then
	CORE="$CORE monitor"
	CFLAGS="$CFLAGS -DKORIN_MONITOR"
fi

build() { # $1 = pi4 | pi5, $2 = image, $3 = dossier (OUT), $4 = options en plus
	obj=$3/obj/$1
	mkdir -p "$obj"
	flags="$CFLAGS $4"
	[ "$1" = pi5 ] && flags="$flags -DBOARD_PI5"
	objs=""
	for f in $CORE; do
		$CC $flags -c src/kernel/core/$f.c -o "$obj/$f.o"
		objs="$objs $obj/$f.o"
	done
	for f in $A64; do
		$CC $flags -c src/kernel/arch/aarch64/$f.c -o "$obj/a64_$f.o"
		objs="$objs $obj/a64_$f.o"
	done
	for f in entry vectors; do
		$CC -march=armv8-a -c src/kernel/arch/aarch64/$f.S -o "$obj/$f.S.o"
		objs="$objs $obj/$f.S.o"
	done
	$CC -c "$OUT/gen/font.S" -o "$obj/font.o"
	$CC $flags -c src/kernel/arch/pi/pi_main.c -o "$obj/pi_main.o"
	objs="$objs $obj/font.o $obj/pi_main.o"
	$CC -nostdlib -static -Wl,--no-warn-rwx-segments -Wl,-z,max-page-size=4096 -T src/kernel/arch/pi/kernel.ld \
		-o "$obj/kernel.elf" $objs -lgcc
	$OBJCOPY -O binary "$obj/kernel.elf" "$3/$2"
}

build pi4 kernel8.img "$OUT" "-DSCREEN_W=$SCREEN_W -DSCREEN_H=$SCREEN_H"
build pi5 kernel_2712.img "$OUT" "-DSCREEN_W=$SCREEN_W -DSCREEN_H=$SCREEN_H"
ls -l "$OUT/kernel8.img" "$OUT/kernel_2712.img"

if [ -z "$KORIN_TEST" ]; then
	mkdir -p "$OUT/card"
	build pi4 kernel8.img "$OUT/card" "-DSCREEN_W=800 -DSCREEN_H=600"
	build pi5 kernel_2712.img "$OUT/card" "-DSCREEN_W=800 -DSCREEN_H=600"
	ls -l "$OUT/card/kernel8.img" "$OUT/card/kernel_2712.img"
	exit 0
fi
# programmes d'essai en C, sans bibliothèque (svc direct, src/kernel/arch/pc/initrd/lib/sc.h)
TESTS="ktest ptest itest mtest btest wtest stest"
INITRD=$OUT/initrd
rm -rf "$INITRD"
mkdir -p "$INITRD"
UCFLAGS="-std=gnu11 -O2 -ffreestanding -nostdlib -static -fno-pie -no-pie -fno-stack-protector
-fno-asynchronous-unwind-tables -mgeneral-regs-only -mno-outline-atomics -Wall -Wextra -Werror -I$OUT/gen
-Wl,-Ttext-segment=0x400000 -Wl,-e,_start -Wl,-z,max-page-size=4096 -Wl,-z,noexecstack"
$CC $UCFLAGS -fno-tree-loop-distribute-patterns -c src/kernel/arch/pc/initrd/lib/mem.c -o "$OUT/obj/initrd_mem.o"
for n in $TESTS; do
	$CC $UCFLAGS src/kernel/arch/pc/initrd/$n.c "$OUT/obj/initrd_mem.o" -lgcc -o "$INITRD/$n"
done
# ce que le PC a en FASM x86 : hello (premier process du moniteur, MOD_LAUNCH de btest), testkit.so (LIB_OPEN)
$CC $UCFLAGS src/kernel/arch/pi/initrd/hello.c -o "$INITRD/hello"
$CC -nostdlib -static -Wl,-Ttext=0 -Wl,-e,table -Wl,-z,max-page-size=4096 -Wl,-z,noexecstack \
	src/kernel/arch/pi/initrd/testkit.S -o "$INITRD/testkit.so"
tar --format=ustar -C "$INITRD" -cf "$OUT/initrd.tar" $TESTS hello testkit.so
python3 -I tools/pi/mkmod.py initrd.tar "$OUT/initrd.tar" "$OUT/initrd.mod"
ls -l "$OUT/initrd.mod"
