#!/bin/sh
# bot.sh -- Booster & Cie : construit le seul joueur automatique dans build/boostercie/bot.
R=$(cd "$(dirname "$0")/../.." && pwd); A=$R/src/apps/boostercie; O=${1:-$R/build/boostercie}; mkdir -p "$O/b"; P=""
for f in house trade defs tales; do g++ -std=gnu++20 -O2 ${CXXFLAGS:-} -Wall -Wextra -Wno-misleading-indentation -c "$A/$f.cpp" -o "$O/b/$f.o" & P="$P $!"; done
g++ -std=gnu++20 -O1 ${CXXFLAGS:-} -c "$R/tools/boostercie/bot.cpp" -o "$O/b/bot.o" & for p in $P $!; do wait $p || exit 1; done
g++ ${CXXFLAGS:-} "$O"/b/*.o -o "$O/bot"
