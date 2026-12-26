#!/bin/sh
# amule.sh -- Korin EDK contre aMule (amuled, amulecmd), sur cette machine seule : le serveur eD2k d'essai (server.py),
# aMule qui partage trois fichiers, Korin EDK qui en partage deux ; Korin EDK télécharge ceux d'aMule
# (hachages par parties, messages, liste des fichiers), aMule trouve les siens. L'autre sens : amule_up.sh.
# (aMule refuse 127.x : une adresse privée est donnée à lo, donc root.)
# amule.sh DOSSIER [pseudo]   (pseudo « low… » : le serveur donne un Low ID à Korin EDK) ; le pilote est DOSSIER/edkdrv.
set -e

HERE=$(cd "$(dirname "$0")" && pwd); python3 "$HERE/loaddr.py"; cd "$1"; NICK=${2:-alice}; export LANG=C.utf8
D=$PWD/run-$NICK; rm -rf "$D"; mkdir -p "$D/A/in" "$D/M/Incoming" "$D/M/Temp"; cd "$D"
head -c 30000000 /dev/urandom > "A/in/Vidéo alice.avi"; yes "bonjour le monde" | head -c 12000000 > A/in/alice.txt
head -c 10500000 /dev/urandom > "M/Incoming/Film mule.avi"; seq 200000 > M/Incoming/mule.txt; head -c 300000 /dev/urandom > M/Incoming/mule-petit.bin
cat > M/amule.conf <<X
[eMule]
Nick=mule
Port=5862
UDPPort=5872
UDPEnable=1
Autoconnect=1
Reconnect=1
ConnectToED2K=1
ConnectToKad=1
FilterLanIPs=0
IncomingDir=$D/M/Incoming
TempDir=$D/M/Temp
SeeShare=0
MaxUpload=20000
MaxDownload=0
SlotAllocation=100
IPFilterClients=0
IPFilterServers=0
[ExternalConnect]
AcceptExternalConnections=1
ECPort=5812
ECPassword=$(printf secret | md5sum | cut -d' ' -f1)
[Obfuscation]
IsClientCryptLayerSupported=${CRYPT:-1}
IsCryptLayerRequested=${CRYPT:-1}
X
timeout 75 python3 -u "$HERE/server.py" 4661 > server.log 2>&1 & S=$!
(sleep 72 | timeout 72 amuled -c "$D/M" -o > mule.log 2>&1) & M=$!
mc() { amulecmd -h 127.0.0.1 -p 5812 -P secret -c "$1" 2>&1 | grep '>' || true; }
../edkdrv --links 10.77.0.1:5862 M/Incoming/* > links.txt
(sleep 2; echo "server 10.77.0.1 4661"; echo "comment 4 Très bien"; sleep 1; echo connect; echo "kad 10.77.0.1 5872"; sleep 5; sed 's/^/link /' links.txt; sleep 5; echo files
 echo "say Bonjour mule"; echo view; echo "waitdone 45"; echo files; echo tabs; echo status; echo uploads; sleep 3; echo uploads; echo status; echo chats; echo log; echo quit) | KORINEDK_TRACE=1 timeout 72 ../edkdrv A 5662 5672 "$NICK" > a.log 2> trace.log & A=$!
sleep 2; mc "add ed2k://|server|10.77.0.1|4661|/" ; sleep 1; mc "connect 10.77.0.1:4661"; sleep 4
(echo "search local alice"; sleep 2; echo results; sleep 1; echo "download 0"; echo "download 1"; sleep 44; echo "show dl"; echo status; echo quit) | amulecmd -h 127.0.0.1 -p 5812 -P secret 2>&1 | grep '>' || true
wait $A || true
pkill -P $M 2>/dev/null || true; kill $S $M 2>/dev/null || true
cat a.log
(cd M/Incoming; md5sum *) > m.md5; (cd A/in; md5sum -c ../../m.md5) && echo "RÉUSSI" || echo "ÉCHEC"
