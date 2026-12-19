#!/bin/sh
# Banc de la pile TCP de netd sur l'hôte (sim.c) : construit, puis lance une série de mesures.
#   sh tools/nettest/tcpsim/run.sh            la série (envoi et réception, avec et sans SACK du pair)
#   sh tools/nettest/tcpsim/run.sh up 7.4 20 100 0.1   une seule mesure (arguments de sim)
set -e
cd "$(dirname "$0")/../../.."
O=${TCPSIM_OUT:-build/tcpsim}
mkdir -p "$O/gen"
{
	echo "#ifndef KORIN_SYS_NR_H"
	echo "#define KORIN_SYS_NR_H"
	sed -n 's/^\(SYS_[A-Z0-9_]*\)[[:space:]]*=[[:space:]]*\(0x[0-9A-Fa-f]*\).*/#define \1 \2/p' src/inc/syscalls.inc
	echo "#endif"
} >"$O/gen/korin_sys_nr.h"
# korin_kit.h sans l'appel système en assembleur (sim.c le remplace)
python3 - "$O/gen/korin_kit.h" <<'EOF'
import sys
s = open('src/kits/common/korin_kit.h').read()
a = s.index('#if defined(__aarch64__)')
e = '#error "architecture non prise en charge"\n#endif'
b = s.index(e) + len(e)
open(sys.argv[1], 'w').write(s[:a] + 'long korin_sys6(long n, long a, long b, long c, long d, long e, long f);\n' + s[b:])
EOF
gcc -O2 -g -Wall -Wextra -Wno-unused-parameter -fwrapv -fno-strict-aliasing -I"$O/gen" -Isrc/lib/korinrt \
	-Isrc/svc/netd -static -o "$O/sim" tools/nettest/tcpsim/sim.c src/svc/netd/stack.c
if [ $# -gt 0 ]; then
	exec "$O/sim" "$@"
fi
for sack in "" nosack; do
	"$O/sim" up 7.4 20 50 0 30 $sack
	"$O/sim" up 7.4 20 300 0 30 $sack
	"$O/sim" up 7.4 30 100 0.5 30 $sack
	"$O/sim" up 50 10 100 1 30 $sack
	"$O/sim" down 200 20 200 0 20 $sack
	"$O/sim" down 200 20 100 0.05 20 $sack
	"$O/sim" down 200 20 400 0.5 20 $sack
done
