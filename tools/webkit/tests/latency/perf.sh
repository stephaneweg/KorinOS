#!/bin/bash
# perf.sh [NOM=valeur ...] : Jet (profil a part) sur perf.html
cd "$(dirname "$0")"; rm -f results.txt
python3 server.py > server.log 2>&1 & S=$!
for i in $(seq 90); do [ $(grep -c ecoute server.log) -ge 2 ] && break; sleep 1; done
env HOME=$PWD/home CURL_CA_BUNDLE=$PWD/bundle.pem "$@" /tmp/jet-main http://127.0.0.1:18080/perf > jet.log 2>&1 & J=$!
for i in $(seq 90); do grep -q "^FIN" results.txt 2>/dev/null && break; sleep 1; done
sleep 3; kill $J 2>/dev/null; sleep 2; kill $S 2>/dev/null; cat results.txt; grep -c DEMANDE server.log; grep DEMANDE server.log
