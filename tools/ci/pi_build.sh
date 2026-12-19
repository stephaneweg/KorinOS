#!/bin/sh
# pi_build.sh : la carte du Pi construite sous Linux, comme la CI (docs/CI.md) : le noyau commun en C
# (tools/pi/kernel.sh), les parties en C de la carte (libposix, kits, services, programmes du système), puis
# build.ps1 par pwsh (l'assembleur, les modules de démarrage, build/sdroot, build/sd.img). Ensuite :
#     python3 -I tools/ci/boot_test.py        (QEMU raspi4b, le noyau build/pi/kernel8.img)
# Avant : tools/cloud/setup.sh (base toolchains qemu pwsh ; X86_TC=0 suffit : le x86-64 des services et des kits
# passe par le gcc de la machine) et . ~/korin-cloud/env.sh. Journaux : build/ci-logs/.
# tools/posix/build.sh réécrit des fichiers de prebuilt/ (essais de dlopen) : git checkout -- prebuilt/ ensuite,
# hors de la CI.
set -e
cd "$(dirname "$0")/../.."

LOGS=build/ci-logs
mkdir -p "$LOGS"
for s in tools/pi/kernel.sh tools/posix/build.sh tools/kits/build_c.sh tools/svc/build_c.sh tools/sys/build_c.sh; do
	t0=$(date +%s)
	log=$LOGS/$(basename "$(dirname "$s")")-$(basename "$s" .sh).log
	if ! sh "$s" >"$log" 2>&1; then
		tail -n 40 "$log"
		echo "échec : $s ($log)"
		exit 1
	fi
	echo "$s : $(( $(date +%s) - t0 )) s"
done
t0=$(date +%s)
if ! pwsh -NoProfile -File build.ps1 >"$LOGS/build.ps1.log" 2>&1; then
	tail -n 40 "$LOGS/build.ps1.log"
	echo "échec : build.ps1 ($LOGS/build.ps1.log)"
	exit 1
fi
echo "build.ps1 : $(( $(date +%s) - t0 )) s"
ls -l build/pi/kernel8.img build/sd.img
