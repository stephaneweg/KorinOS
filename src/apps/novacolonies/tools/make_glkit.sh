#!/bin/bash
# make_glkit.sh -- refait lib/libglkit.a (les relais de GlKit pour le PC) depuis le /lib/glkit.so installé,
# comme tools/mesa/glkit-pc-from-pkg.sh du dépôt KorinOS, mais avec le GCC de Korin.
#   bash tools/make_glkit.sh [dossier du dépôt KorinOS]
set -e
P=$(cd "$(dirname "$0")/.." && pwd)
# le dépôt : celui qui contient ce projet (src/apps/novacolonies), sinon le clone habituel
R=${1:-$( [ -d "$P/../../../tools/mesa/glkit" ] && cd "$P/../../.." && pwd || echo /home/public/KorinOS)}
K=$R/tools/mesa/glkit
W=/tmp/novacolonies-glkit
rm -rf "$W" && mkdir -p "$W/gen"
python3 -I "$K/finish.py" /lib/glkit.so "$W/glkit.so" "$W/gen"
gcc -O2 -g0 -fno-builtin -c "$K/host/glkit_host.c" -o "$W/glkit_host.o"
gcc -O2 -w -fno-builtin -c "$W/gen/glkit_imports.c" -o "$W/glkit_imports.o"
gcc -c "$K/host/glkit_lazy_x86_64.S" -o "$W/glkit_lazy.o"
gcc -c "$W/gen/glkit_stubs.S" -o "$W/glkit_stubs.o"
mkdir -p "$P/lib"
rm -f "$P/lib/libglkit.a"
ar rcsD "$P/lib/libglkit.a" "$W/glkit_stubs.o" "$W/glkit_lazy.o" "$W/glkit_host.o" "$W/glkit_imports.o"
echo "make_glkit : $P/lib/libglkit.a"
