#!/bin/bash
cd "$(dirname "$0")"; rm -f results.txt
python3 server.py > server.log 2>&1 & S=$!
for i in $(seq 90); do [ $(grep -c ecoute server.log) -ge 2 ] && break; sleep 1; done
CURL_CA_BUNDLE=$PWD/bundle.pem ${1:-/tmp/jet-main} http://127.0.0.1:18080/feat > jet.log 2>&1 & J=$!
for i in $(seq 150); do grep -q "^FIN" results.txt 2>/dev/null && break; sleep 1; done
kill $J $S 2>/dev/null; cat results.txt
