#!/bin/sh
# hosttest.sh -- les modules de Machines virtuelles (src/apps/vmmanager : vmconfig.c, vmrun.c, qmp.c) essayés sur
# l'hôte Linux, sans Korin : vm.ini et la ligne de commande (vmconfig_test), puis le lancement d'un vrai QEMU de
# l'hôte et le client QMP, et qemu-img (qmptest.c). Rien n'est écrit hors d'un dossier temporaire neuf.
#
#   sh tools/vmmanager/hosttest.sh            (QEMU de l'hôte : qemu-system-x86_64 et qemu-img du PATH)
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
S=$ROOT/src/apps/vmmanager
CC=${CC:-cc}
QEMU=${QEMU:-$(command -v qemu-system-x86_64 || true)}
IMG=${QEMU_IMG:-$(command -v qemu-img || true)}
T=$(mktemp -d "${TMPDIR:-/tmp}/vmmanager-test.XXXXXX")
trap 'rm -rf "$T"' EXIT
$CC -std=gnu11 -Wall -Wextra -O2 -DVMCONFIG_TEST "$S/vmconfig.c" -o "$T/vmconfig_test"
TMPDIR="$T" "$T/vmconfig_test"
if [ -z "$QEMU" ] || [ -z "$IMG" ]; then
	echo "hosttest : pas de QEMU sur l'hôte : l'essai QMP est sauté"
	exit 0
fi
$CC -std=gnu11 -Wall -Wextra -O2 -I"$S" "$ROOT/tools/vmmanager/qmptest.c" "$S/vmconfig.c" "$S/vmrun.c" "$S/qmp.c" "$S/thumb.c" -o "$T/qmptest"
mkdir "$T/vm" "$T/run"
export VMMANAGER_RUN_DIR="$T/run"
"$T/qmptest" "$QEMU" "$IMG" "$T/vm"
# le type Korin OS (UEFI, NVMe, usb-net), si un edk2 est là (KORIN_OVMF_CODE de ~/korin-cloud/env.sh)
if [ -n "${KORIN_OVMF_CODE:-}" ] && [ -f "$(dirname "$KORIN_OVMF_CODE")/edk2-i386-vars.fd" ]; then
	mkdir "$T/vmk"
	"$T/qmptest" "$QEMU" "$IMG" "$T/vmk" "$(dirname "$KORIN_OVMF_CODE")"
fi
# le disque d'une machine Korin OS (korinimage.c) : depuis build/pc/sysroot et build/pc/esp, s'ils sont construits ;
# qcow2 vérifié par qemu-img, la partition par fsck.fat (dosfstools)
if [ -d "$ROOT/build/pc/sysroot/bin" ] && [ -f "$ROOT/build/pc/esp/korin/kernel.elf" ]; then
	$CC -std=gnu11 -Wall -Wextra -Wno-format-truncation -O2 -I"$S" "$ROOT/tools/vmmanager/kimgtest.c" "$S/korinimage.c" \
		"$S/gpt_inc.c" -o "$T/kimgtest"
	"$T/kimgtest" "$ROOT/build/pc/sysroot" "$ROOT/build/pc/esp" "$T/korin.qcow2" qcow2 64 | tail -1
	"$IMG" check "$T/korin.qcow2"
	"$IMG" convert -O raw "$T/korin.qcow2" "$T/korin.raw"
	n=$(($(stat -c %s "$T/korin.raw") / 1048576 - 2))
	dd if="$T/korin.raw" of="$T/part.img" bs=1M skip=1 count=$n status=none
	if command -v fsck.fat >/dev/null; then fsck.fat -n "$T/part.img" | tail -1; fi
fi
