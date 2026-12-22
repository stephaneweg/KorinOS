#!/bin/sh
# L'arbre du paquet bluetooth (tools/pkg/packages-pc.ini, [bluetooth]) : build/pc/bluetooth/root, pris dans
# build/pc/sysroot (wsl sh tools/pc/sysroot.sh : btd, btdev, etc/drivers.d/bluetooth.txt, et le micrologiciel
# de firmware/pc/intel s'il a été récupéré par tools/bt/ibtfw.sh) ; à publier par
#   python tools/pkg/pub.py bluetooth --new --tree build/pc/bluetooth/root
set -e
cd "$(dirname "$0")/../.."
S=build/pc/sysroot
T=build/pc/bluetooth/root
rm -rf "$T"
mkdir -p "$T/sys/svc" "$T/bin" "$T/etc/drivers.d"
cp "$S/sys/svc/btd" "$T/sys/svc/btd"
cp "$S/bin/btdev" "$T/bin/btdev"
cp "$S/etc/drivers.d/bluetooth.txt" "$T/etc/drivers.d/bluetooth.txt"
if [ -d "$S/lib/firmware/intel" ]; then
	mkdir -p "$T/lib/firmware/intel"
	cp "$S/lib/firmware/intel/"* "$T/lib/firmware/intel/"
else
	echo "pkgroot : pas de micrologiciel (sh tools/bt/ibtfw.sh ibt-19-0-4, puis tools/pc/sysroot.sh)" >&2
fi
find "$T" -type f | sort
