#!/bin/bash
# many.sh N : N lancements de Jet (un seul serveur) sur perf.html ; resultat et nombre de processus reseau morts
cd "$(dirname "$0")"
python3 server.py > server.log 2>&1 & S=$!
for i in $(seq 40); do [ $(grep -c ecoute server.log) -ge 2 ] && break; sleep 1; done
for i in $(seq $1); do
	rm -f results.txt
	env HOME=$PWD/home CURL_CA_BUNDLE=$PWD/bundle.pem ${JET:-/tmp/jet-main} http://127.0.0.1:18080/perf > jet.log 2>&1 & J=$!
	for k in $(seq 20); do grep -q "^FIN" results.txt 2>/dev/null && break; sleep 1; done
	r=$(grep -c "^FIN" results.txt 2>/dev/null); n=-
	echo "$i fini=$r $(grep "grosse\|workers" results.txt | tr "\n" " ") demandes_au_serveur=$(grep -c DEMANDE server.log)"
	[ "$n" != 0 ] && cp jet.log crash_$i.log
	kill $J; sleep 3
done
kill $S
