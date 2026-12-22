#!/bin/sh
# Copie MuseGadget (build/pc/musegadget/root, fait par tools/musegadget/build.sh) dans un arbre de Korin PC :
#   sh tools/musegadget/sysroot.sh [arbre]      (build/pc/sysroot par défaut)
# lib/musegadget/ et bin/musegadget ; btd et btperiph sont déjà au système (tools/pc/sysroot.sh).
set -e
cd "$(dirname "$0")/../.."
R=build/pc/musegadget/root
T=${1:-build/pc/sysroot}
[ -d "$R/lib/musegadget" ] || { echo "absent : $R (tools/musegadget/build.sh)" >&2; exit 1; }
[ -d "$T" ] || { echo "absent : $T" >&2; exit 1; }
mkdir -p "$T/lib" "$T/bin"
rm -rf "$T/lib/musegadget"
cp -r "$R/lib/musegadget" "$T/lib/"
cp "$R/bin/musegadget" "$T/bin/musegadget"
# (sans les __pycache__ des essais de WSL : Python 3.14 de Korin refait les siens)
find "$T/lib/musegadget" -name __pycache__ -type d -prune -exec rm -rf {} +
echo "musegadget -> $T"
