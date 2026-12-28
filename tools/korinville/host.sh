#!/bin/sh
# host.sh -- Korinville sur Linux (banc d'essai) : construit host et bot dans le dossier donné (build/korinville).
#   sh tools/korinville/host.sh [dossier] ; puis <dossier>/host 1280 720 src/apps/korinville/data /tmp/saves < script
R=$(cd "$(dirname "$0")/../.." && pwd); A=$R/src/apps/korinville; T=$R/tools/korinville; O=${1:-$R/build/korinville}
mkdir -p "$O"; F="-std=gnu++20 -O2 -Wall -Wextra ${CXXFLAGS:-} -I$A -I$T"
for f in gfx ui life city data game panels; do
	if [ ! -e "$O/$f.o" ] || [ -n "$(find "$A" -maxdepth 1 \( -name "$f.cpp" -o -name '*.h' \) -newer "$O/$f.o")" ]; then g++ $F -c "$A/$f.cpp" -o "$O/$f.o" || touch "$O/fail" & fi
done; wait
[ -e "$O/fail" ] && { rm "$O/fail"; exit 1; }
g++ $F "$T/host.cpp" "$O"/gfx.o "$O"/ui.o "$O"/life.o "$O"/city.o "$O"/data.o "$O"/game.o "$O"/panels.o -o "$O/host" -lEGL -lGLESv2 ${LDFLAGS:-}
