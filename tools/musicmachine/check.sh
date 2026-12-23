#!/bin/sh
# check.sh -- le banc de MusicMachine sur le PC (check.cpp) : les lecteurs et le dessin, sous AddressSanitizer, sur les
# morceaux de FM Tracker, de Koton et l'exemple de l'app, ou sur les fichiers donnes.
#     sh tools/musicmachine/check.sh [--shot image.ppm instant largeur hauteur] [fichier...]
#     FAST=1 sh tools/musicmachine/check.sh        (optimise, sans les verifications : pour les durees)
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
A=$ROOT/src/apps/musicmachine
B=${TMPDIR:-/tmp}/musicmachine-check
mkdir -p "$B"
F="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined"
[ -z "${FAST:-}" ] || F=-O2
OBJ=""
PIDS=""
for f in "$ROOT/tools/musicmachine/check.cpp" "$A/song.cpp" "$A/scene.cpp" "$A"/koton_model.cpp "$A"/koton_theory.cpp "$A"/koton_gen_*.cpp "$A"/koton_compile.cpp; do
	o=$B/$(basename "$f" .cpp)${FAST:+-fast}.o
	OBJ="$OBJ $o"
	g++ -std=gnu++20 $F -w -I"$ROOT/tools/musicmachine/stub" -I"$ROOT/src/apps/koton" -c "$f" -o "$o" &
	PIDS="$PIDS $!"
done
for p in $PIDS; do wait "$p"; done
g++ $F $OBJ -o "$B/check"
[ $# -gt 0 ] || set -- "$A"/data/*.mid "$ROOT"/src/apps/koton/demos/*.kson "$ROOT"/src/apps/koton/data/demo.kson "$ROOT"/src/apps/fmtracker/songs/*.FMS
"$B/check" "$@"
