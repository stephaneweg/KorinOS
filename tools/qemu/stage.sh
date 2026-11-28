#!/bin/sh
# stage.sh : QEMU construit (build.sh) rangé comme dans Korin PC (docs/QEMU.md), dans build/pc/qemu/sdroot :
#   apps/qemu/bin/qemu-system-x86_64, apps/qemu/bin/qemu-img      dépouillés (strip) ; /apps/qemu/bin est dans
#                                                                 /etc/exec.txt (skel/sd0/etc/exec.txt)
#   apps/qemu/share/qemu/                                         les firmwares de pc-bios utiles à x86 :
#       SeaBIOS (bios-256k.bin, bios.bin), les BIOS VGA, kvmvapic, linuxboot, multiboot, pvh, les ROM de
#       démarrage réseau (efi-*.rom : e1000, e1000e, virtio, rtl8139), l'UEFI (edk2-x86_64-code.fd et le modèle
#       des variables edk2-i386-vars.fd, décompressés), les descripteurs de firmware, keymaps/ (-k de VNC)
#   apps/qemu/README.txt, apps/qemu/LICENSE                       (GPL-2.0 : la source est celle de download.qemu.org
#                                                                 plus tools/qemu/korin.patch et ses fichiers)
# puis, si l'arbre est donné (ou si build/pc/sysroot existe et SYSROOT=1) : la même chose dedans.
#
#   sh tools/qemu/stage.sh                        -> build/pc/qemu/sdroot
#   sh tools/qemu/stage.sh build/pc/sysroot       et dans cet arbre (pour mkkorindisk.py)
set -eu
. "$(dirname "$0")/env.sh"
S=$SRC/qemu-$QEMU_VER
# la construction avec nvmm (NVMM_DIR=… build.sh) si elle existe : sans l'option hv du noyau, -accel nvmm échoue
# proprement et -accel tcg prend le relais ; QEMU_INSTALL pour en choisir une autre
I=${QEMU_INSTALL:-$OUT/install-nvmm}
[ -x "$I/bin/qemu-system-x86_64" ] || I=$OUT/install
[ -x "$I/bin/qemu-system-x86_64" ] || { echo "stage.sh : pas de $I/bin/qemu-system-x86_64 (sh tools/qemu/build.sh)" >&2; exit 1; }
T=$ROOT/build/pc/qemu/sdroot
A=$T/apps/qemu
rm -rf "$T"
mkdir -p "$A/bin" "$A/share/qemu/keymaps" "$A/share/qemu/firmware"
for p in qemu-system-x86_64 qemu-img; do
	${TC}strip --strip-all -o "$A/bin/$p" "$I/bin/$p"
	chmod +x "$A/bin/$p"
done
B=$S/pc-bios
D=$A/share/qemu
for f in bios-256k.bin bios.bin bios-microvm.bin vgabios.bin vgabios-stdvga.bin vgabios-cirrus.bin \
	vgabios-vmware.bin vgabios-qxl.bin vgabios-virtio.bin vgabios-bochs-display.bin vgabios-ramfb.bin \
	vgabios-ati.bin kvmvapic.bin linuxboot.bin linuxboot_dma.bin multiboot.bin multiboot_dma.bin pvh.bin \
	efi-e1000.rom efi-e1000e.rom efi-virtio.rom efi-rtl8139.rom edk2-licenses.txt; do
	cp "$B/$f" "$D/"
done
# l'UEFI : décompressé (QEMU ne lit pas le .bz2) ; les variables : un modèle à copier pour chaque machine
bzip2 -dc "$B/edk2-x86_64-code.fd.bz2" > "$D/edk2-x86_64-code.fd"
bzip2 -dc "$B/edk2-i386-vars.fd.bz2" > "$D/edk2-i386-vars.fd"
# (les descripteurs, comme meson les installe : @DATADIR@ = le dossier des firmwares)
for j in 60-edk2-x86_64.json; do
	sed "s|@DATADIR@|/apps/qemu/share/qemu|g" "$B/descriptors/$j" > "$D/firmware/$j"
done
for k in "$B"/keymaps/*; do
	[ "${k##*/}" = meson.build ] || cp "$k" "$D/keymaps/"
done
cp "$S/COPYING" "$A/LICENSE"
cat > "$A/README.txt" <<TXT
QEMU $QEMU_VER pour Korin PC (x86-64) : qemu-system-x86_64 (TCG) et qemu-img.
Construit par tools/qemu (dépôt de Korin OS : deps.sh, build.sh, stage.sh), la source de download.qemu.org avec
tools/qemu/korin.patch, ui/korin.c, ui/korin-uikit.[ch] (-display korin) et audio/korinaudio.c (-audiodev korin).
Licence : GPL-2.0 (LICENSE). Mode d'emploi, écarts et essais : docs/QEMU.md du dépôt.
TXT
echo "stage.sh : $(find "$A" -type f | wc -l) fichiers, $(du -sh "$A" | cut -f1) dans $A"

# l'arbre système (mkkorindisk.py) : apps/qemu remplacé, /apps/qemu/bin dans etc/exec.txt
TREE=${1:-}
if [ -n "$TREE" ]; then
	[ -d "$TREE/apps" ] || { echo "stage.sh : $TREE n'est pas un arbre système (pas de apps/)" >&2; exit 1; }
	rm -rf "$TREE/apps/qemu"
	cp -r "$A" "$TREE/apps/qemu"
	if [ -f "$TREE/etc/exec.txt" ] && ! grep -qx '/apps/qemu/bin' "$TREE/etc/exec.txt"; then
		printf '/apps/qemu/bin\n' >> "$TREE/etc/exec.txt"
	fi
	echo "stage.sh : posé dans $TREE/apps/qemu"
fi
