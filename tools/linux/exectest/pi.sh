#!/bin/sh
# pi.sh -- l'hôte Linux sur le Pi (docs/etude/LINUX-HOST.md, « Le Pi ») : des programmes de Linux arm64 (gcc
# d'Ubuntu pour aarch64, glibc ; apt install gcc-aarch64-linux-gnu g++-aarch64-linux-gnu) démarrés par linuxhost
# sous QEMU raspi4b, sur le noyau C, par tools/pi/kernel_compare.py --c-only (la carte de build.ps1, le bash de
# build/pi/tools). Avant : ARCH=aarch64 sh tools/linux/build.sh.
#   sh tools/linux/exectest/pi.sh        sortie : build/pi/linux/exectest/out.txt (une ligne RÉUSSI/ÉCHEC par essai)
set -eu
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
S=tools/linux/exectest
B=build/pi/linux/exectest
CC=aarch64-linux-gnu-gcc
rm -rf "$B"
mkdir -p "$B/ov/bin" "$B/ov/home/lx" "$B/ov/bt"
L=$B/ov/home/lx
$CC -O2 "$S/hello.c" -o "$L/hello"
$CC -O2 -no-pie "$S/hello.c" -o "$L/hello-nopie"
$CC -O2 "$S/tlstest.c" -o "$L/tlstest" -lpthread
$CC -O2 -no-pie "$S/tlstest.c" -o "$L/tlstest-nopie" -lpthread
for t in epolltest spawntest sigchldtest pintest bashtooltest; do $CC -O2 "$S/$t.c" -o "$L/$t"; done
$CC -O2 -shared -fPIC "$S/tlsmod.c" -o "$L/tlsdesc.so"			# (TLSDESC : le modèle par défaut d'arm64)
$CC -O2 -shared -fPIC -mtls-dialect=trad "$S/tlsmod.c" -o "$L/tlstrad.so"	# (__tls_get_addr)
aarch64-linux-gnu-g++ -O2 -static-libstdc++ -static-libgcc "$S/cxxtest.cpp" -o "$L/cxxtest" -pthread
cp build/pi/linux/linuxhost "$B/ov/bin/"
# (la sortie des essais directement sur la console, sans fichier dans /tmp)
printf 'echo @@BT_DEBUT\nbash /bt/run.sh < /bt/empty.txt 2>&1\necho @@BT_FIN\n' >"$B/ov/bt/boot.sh"
cat >"$B/run.sh" <<'RUN'
cd /home/lx
t() { echo "=== $*"; "$@"; echo "code $?"; }
t linuxhost --self-test
t linuxhost run /home/lx/hello un deux
t linuxhost run /home/lx/hello-nopie
t linuxhost run /home/lx/tlstest
t linuxhost run /home/lx/tlstest-nopie
t linuxhost /home/lx/tlsdesc.so tls_run
t linuxhost /home/lx/tlstrad.so tls_run
echo "=== epolltest"; (sleep 2; echo un; sleep 2; echo deux) | linuxhost run /home/lx/epolltest; echo "code $?"
t linuxhost run /home/lx/spawntest
t linuxhost run /home/lx/sigchldtest
t linuxhost run /home/lx/pintest
t linuxhost run /home/lx/bashtooltest pipe
t linuxhost run /home/lx/cxxtest
RUN
python3 -I tools/pi/kernel_compare.py --c-only --bin build/pi/tools --overlay "$B/ov" --script "$B/run.sh" --timeout 1200 || true
sed -n '/@@BT_DEBUT/,/@@BT_FIN/p' build/pi/cmp/uart_c.log | grep -E "^===|RÉUSSI|ÉCHEC|^code|absent" >"$B/out.txt"
cat "$B/out.txt"
