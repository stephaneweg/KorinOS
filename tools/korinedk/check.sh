#!/bin/bash
# check.sh -- les bancs de Korin EDK (docs/KORINEDK.md), dans Korin : le moteur multi-sources et la reprise contre
# trois faux pairs eD2k locaux (test_multi.cpp, 127.0.0.1, sans serveur ni Internet), puis le --selftest de l'app si
# elle est construite. Les fichiers de test vont dans /tmp et sont effaces a la fin.
#
#   bash tools/korinedk/check.sh
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
APP=$HERE/../../src/apps/korinedk
CXX=${CXX:-/devtools/gcc/bin/g++}
OUT=${TMPDIR:-/tmp}/korinedk-check
mkdir -p "$OUT"
echo "== compilation de test_multi"
"$CXX" -std=gnu++20 -O2 -Wall -I"$APP" -I/devtools/gcc/include "$HERE/test_multi.cpp" -lz -o "$OUT/test_multi"
echo "== multi-sources, pause, reprise, partie corrompue, pair qui se deconnecte"
"$OUT/test_multi"
rm -f /tmp/korinedk-multi-src.bin /tmp/korinedk-multi-dl.bin /tmp/korinedk-multi-dl.bin.part /tmp/korinedk-multi-dl.bin.part.met
for bin in /tmp/pibuild/korinedk/main /apps/korinedk.app/main; do
	[ -x "$bin" ] || continue
	echo "== $bin --selftest"
	"$bin" --selftest
	break
done
echo "== bancs de Korin EDK : OK"
