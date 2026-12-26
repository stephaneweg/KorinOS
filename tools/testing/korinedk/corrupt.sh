#!/bin/bash
# corrupt.sh -- deux sources, dont une au disque abîmé (300 octets changés après l'empreinte) : la partie fausse doit être
# vue, reprise, et le fichier fini identique. corrupt.sh DOSSIER ; le pilote est DOSSIER/edkdrv.
HERE=$(cd "$(dirname "$0")" && pwd); python3 "$HERE/loaddr.py"; cd "$1"; D=$PWD/run-corrupt; rm -rf "$D"; mkdir -p "$D"/{bad,good}/in; cd "$D"
head -c 25000000 /dev/urandom > good/in/f.bin; cp good/in/f.bin bad/in/
timeout 50 python3 -u "$HERE/server.py" 4691 > server.log 2>&1 & P=$!
L=$(../edkdrv --links 0.0.0.0:1 good/in/f.bin | sed 's,|sources.*,,')
drv() { timeout 48 ../edkdrv "$1" "$2" "$3" "$1" > "$1.log" 2>&1; }
(sleep 1; echo "server 10.77.0.1 4691"; echo connect; sleep 38; echo quit) | drv bad 6201 6202 &
(sleep 14; echo "set maxup=2000"; echo "server 10.77.0.1 4691"; echo connect; sleep 25; echo quit) | drv good 6211 6212 &
sleep 3; printf 'abime%.0s' $(seq 60) | dd of=bad/in/f.bin bs=1 seek=12000000 conv=notrunc 2> /dev/null
(sleep 1; echo "server 10.77.0.1 4691"; echo connect; sleep 1; echo "link $L"; sleep 6; echo files; sleep 5; echo "link $L|/|sources,10.77.0.1:6211|/"; echo "waitdone 22"; echo files; echo log; echo quit) | drv c 6221 6222
wait $(jobs -p | grep -v $P); kill $P; grep -E "^file|bîm|répar|Term" c.log | sort | uniq -c; cmp good/in/f.bin c/in/f.bin && echo RÉUSSI || echo ÉCHEC
