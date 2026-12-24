#!/bin/bash
# run.sh [binaire de Jet] [fichier de sortie] : le serveur, Jet sur la page d'essai, jusqu'a la ligne FIN
cd "$(dirname "$0")"
JET=${1:-/apps/jet.app/main}
rm -f results.txt
python3 server.py > server.log 2>&1 &
SRV=$!
for i in $(seq 90); do [ $(grep -c ecoute server.log) -ge 2 ] && break; sleep 1; done
CURL_CA_BUNDLE=$PWD/bundle.pem "$JET" http://127.0.0.1:18080/page > jet.log 2>&1 &
J=$!
for i in $(seq 150); do grep -q "^FIN\|^ERREUR" results.txt 2>/dev/null && break; sleep 1; done
kill $J $SRV 2>/dev/null
cat results.txt
[ -n "$2" ] && cp results.txt "$2"
