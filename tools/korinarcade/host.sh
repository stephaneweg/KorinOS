#!/bin/sh
# host.sh -- Korin Arcade sur Linux (banc d'essai) : construit host et bot dans le dossier donné (build/korinarcade).
#   sh tools/korinarcade/host.sh [dossier] ; puis <dossier>/host 1280 720 src/apps/korinarcade/data /tmp/saves < script
R=$(cd "$(dirname "$0")/../.." && pwd); A=$R/src/apps/korinarcade; T=$R/tools/korinarcade; O=${1:-$R/build/korinarcade}
mkdir -p "$O"; F="-std=gnu++20 -O2 -Wall -Wextra -Wno-misleading-indentation ${CXXFLAGS:-} -I$A -I$T"
for f in gfx ui hall econ defs world game panels audio; do
	if [ ! -e "$O/$f.o" ] || [ -n "$(find "$A" "$A/../korinville" -maxdepth 1 \( -name "$f.cpp" -o -name '*.h' \) -newer "$O/$f.o")" ]; then g++ $F -c "$A/$f.cpp" -o "$O/$f.o" || touch "$O/fail" & fi
done; wait
[ -e "$O/fail" ] && { rm "$O/fail"; exit 1; }
L="$O/gfx.o $O/ui.o $O/hall.o $O/econ.o $O/defs.o $O/world.o $O/game.o $O/panels.o"
g++ $F "$T/host.cpp" $L -o "$O/host" -lEGL -lGLESv2 ${LDFLAGS:-} & g++ $F "$T/bot.cpp" "$O/hall.o" "$O/econ.o" "$O/defs.o" -o "$O/bot" ${LDFLAGS:-} & wait
