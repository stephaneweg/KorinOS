#!/bin/bash
# swarm.sh -- six Korin EDK entre eux, par le serveur d'essai : un qui a le fichier (envoi limité), trois qui le prennent et
# se le repassent, un en Low ID qui partage un autre fichier (rappel par le serveur), un arrêté puis relancé en route.
# swarm.sh DOSSIER ; le pilote est DOSSIER/edkdrv.
HERE=$(cd "$(dirname "$0")" && pwd); python3 "$HERE/loaddr.py"; cd "$1"; D=$PWD/run-swarm; rm -rf "$D"; mkdir -p "$D"/{S,low}/in; cd "$D"
head -c 40000000 /dev/urandom > S/in/gros.bin; (seq 1500000; echo "un Low ID") > low/in/bas.txt
timeout 70 python3 -u "$HERE/server.py" 4661 > server.log 2>&1 & P=$!
L=$(../edkdrv --links 0.0.0.0:1 S/in/gros.bin | sed 's,|sources.*,,'); L2=$(../edkdrv --links 0.0.0.0:1 low/in/bas.txt | sed 's,|sources.*,,')
drv() { KORINEDK_TRACE=1 timeout 65 ../edkdrv "$1" "$2" "$3" "$1" > "$1.log" 2> "$1.trace"; }
(sleep 1; echo "set maxup=4000"; echo "set slots=2"; echo "server 10.77.0.1 4661"; echo connect; sleep 40; echo uploads; echo status; echo quit) | drv S 6001 6002 &
(sleep 1; echo "server 10.77.0.1 4661"; echo connect; sleep 40; echo status; echo quit) | drv low 6011 6012 & 
for i in 1 2 3; do (sleep $((2 + i)); echo "server 10.77.0.1 4661"; echo connect; sleep 1; echo "link $L"; echo "link $L2"; sleep 8; echo files; echo uploads
 echo "waitdone 28"; echo files; echo status; sleep 2; echo quit) | drv c$i 60${i}3 60${i}4 & done
(sleep 3; echo "server 10.77.0.1 4661"; echo connect; sleep 1; echo "link $L"; sleep 6; echo files; echo quit) | drv r 6101 6102
(echo files; echo connect; echo "waitdone 25"; echo files; echo quit) | KORINEDK_TRACE=1 timeout 40 ../edkdrv r 6101 6102 r > r2.log 2> r2.trace
wait $(jobs -p | grep -v $P); kill $P
grep -hE "^(file|up |waitdone|status)" c?.log r.log r2.log S.log; md5sum S/in/* low/in/* c?/in/* r/in/*; grep -hE "abîmée|réparée" *.log
