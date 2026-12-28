#!/bin/sh
# host.sh -- Donjon SARL sur Linux (banc d'essai) : construit host et bot dans le dossier donné (build/donjonsarl).
#   sh tools/donjonsarl/host.sh [dossier] ; puis <dossier>/host 1280 720 src/apps/donjonsarl/data /tmp/saves < script
R=$(cd "$(dirname "$0")/../.." && pwd); A=$R/src/apps/donjonsarl; T=$R/tools/donjonsarl; O=${1:-$R/build/donjonsarl}
mkdir -p "$O"; F="-std=gnu++20 -O2 -Wall -Wextra -Wno-misleading-indentation ${CXXFLAGS:-} -I$A -I$T"
for f in gfx ui dungeon scenes defs world game panels audio; do
	if [ ! -e "$O/$f.o" ] || [ -n "$(find "$A" "$A/../korinville" -maxdepth 1 \( -name "$f.cpp" -o -name '*.h' \) -newer "$O/$f.o")" ]; then g++ $F -c "$A/$f.cpp" -o "$O/$f.o" || touch "$O/fail" & fi
done; wait
[ -e "$O/fail" ] && { rm "$O/fail"; exit 1; }
L="$O/gfx.o $O/ui.o $O/dungeon.o $O/scenes.o $O/defs.o $O/world.o $O/game.o $O/panels.o"
g++ $F "$T/host.cpp" $L -o "$O/host" -lEGL -lGLESv2 ${LDFLAGS:-} & g++ $F "$T/bot.cpp" "$O/dungeon.o" "$O/scenes.o" "$O/defs.o" -o "$O/bot" ${LDFLAGS:-} & g++ $F "$T/demo.cpp" "$O/dungeon.o" "$O/scenes.o" "$O/defs.o" -o "$O/demo" ${LDFLAGS:-} & g++ $F "$T/crew.cpp" "$O/dungeon.o" "$O/scenes.o" "$O/defs.o" -o "$O/crew" ${LDFLAGS:-} & wait
