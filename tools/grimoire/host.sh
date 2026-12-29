#!/bin/sh
# host.sh -- Grimoire sur Linux (banc d'essai) : construit host dans le dossier donné (build/grimoire).
#   sh tools/grimoire/host.sh [dossier] ; puis <dossier>/host 1280 720 src/apps/grimoire/data /tmp/parties games/corbeaux < script
#   (paquets : libgles-dev libegl-dev libegl-mesa0 libssl-dev)
R=$(cd "$(dirname "$0")/../.." && pwd); A=$R/src/apps/grimoire; T=$R/tools/grimoire; O=${1:-$R/build/grimoire}
mkdir -p "$O"; F="-std=gnu++20 -O2 -Wall -Wextra -Wno-misleading-indentation ${CXXFLAGS:-} -I$R/src/apps/koton"; L=""
for f in core net voice mimic world party tools master claudecode gfx ui stage game tests audio; do
	L="$L $O/$f.o"
	if [ ! -e "$O/$f.o" ] || [ -n "$(find "$A" "$A/../korinville" -maxdepth 1 \( -name "$f.cpp" -o -name '*.h' \) -newer "$O/$f.o")" ]; then g++ $F -c "$A/$f.cpp" -o "$O/$f.o" || touch "$O/fail" & fi
done; wait
[ -e "$O/fail" ] && { rm "$O/fail"; exit 1; }
g++ $F "$T/host.cpp" $L -o "$O/host" -lEGL -lGLESv2 -lssl -lcrypto -lpthread ${LDFLAGS:-}
