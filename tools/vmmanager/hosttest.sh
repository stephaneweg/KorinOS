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
$CC -std=gnu11 -Wall -Wextra -O2 -I"$S" "$ROOT/tools/vmmanager/qmptest.c" "$S/vmconfig.c" "$S/vmrun.c" "$S/qmp.c" -o "$T/qmptest"
mkdir "$T/vm" "$T/run"
export VMMANAGER_RUN_DIR="$T/run"
"$T/qmptest" "$QEMU" "$IMG" "$T/vm"
