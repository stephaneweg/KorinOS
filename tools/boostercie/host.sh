#!/bin/sh
# host.sh -- Booster & Cie sur Linux (banc d'essai) : construit host, bot et demo dans le dossier donné (build/boostercie).
#   sh tools/boostercie/host.sh [dossier] ; puis <dossier>/host 1280 720 src/apps/boostercie/data /tmp/saves < script
R=$(cd "$(dirname "$0")/../.." && pwd); A=$R/src/apps/boostercie; T=$R/tools/boostercie; O=${1:-$R/build/boostercie}
mkdir -p "$O"; F="-std=gnu++20 -O2 -Wall -Wextra -Wno-misleading-indentation ${CXXFLAGS:-} -I$A -I$T"
for f in gfx ui house trade defs tales world game panels audio; do
	if [ ! -e "$O/$f.o" ] || [ -n "$(find "$A" "$A/../korinville" -maxdepth 1 \( -name "$f.cpp" -o -name '*.h' \) -newer "$O/$f.o")" ]; then g++ $F -c "$A/$f.cpp" -o "$O/$f.o" || touch "$O/fail" & fi
done; wait
[ -e "$O/fail" ] && { rm "$O/fail"; exit 1; }
S="$O/house.o $O/trade.o $O/defs.o $O/tales.o"
L="$O/gfx.o $O/ui.o $S $O/world.o $O/game.o $O/panels.o"
g++ $F "$T/host.cpp" $L -o "$O/host" -lEGL -lGLESv2 ${LDFLAGS:-} & g++ $F "$T/bot.cpp" $S -o "$O/bot" ${LDFLAGS:-} & g++ $F "$T/demo.cpp" $S -o "$O/demo" ${LDFLAGS:-} & wait
