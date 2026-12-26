#!/bin/sh
# amule_up.sh -- aMule télécharge chez Korin EDK, par des liens ed2k avec source ; l'un et l'autre dans Kad (aMule ne demande
# rien tant qu'il n'est connecté nulle part). amule_up.sh DOSSIER ; le pilote est DOSSIER/edkdrv. CRYPT=0 : sans obfuscation.
# Envoi limité à 900 Ko/s : à plein débit sur la boucle locale (plusieurs Mo/s), aMule 2.3.3 cesse souvent de lire sa
# connexion pour de bon (les octets reçus restent dans son tampon TCP) ; 4 passes sur 4 réussies ainsi, le 26/12/2026.
HERE=$(cd "$(dirname "$0")" && pwd); python3 "$HERE/loaddr.py"; cd "$1"; export LANG=C.utf8
D=$PWD/run-up; rm -rf "$D"; mkdir -p "$D/A/in" "$D/M/Temp" "$D/M/Incoming"; cd "$D"
cat > M/amule.conf <<X
[eMule]
Nick=mule
Port=5862
UDPPort=5872
UDPEnable=1
Autoconnect=1
ConnectToED2K=0
ConnectToKad=1
FilterLanIPs=0
MaxUpload=20000
MaxDownload=0
IncomingDir=$D/M/Incoming
TempDir=$D/M/Temp
[ExternalConnect]
AcceptExternalConnections=1
ECPort=5812
ECPassword=$(printf secret | md5sum | cut -d' ' -f1)
[Obfuscation]
IsClientCryptLayerSupported=${CRYPT:-1}
IsCryptLayerRequested=${CRYPT:-1}
X
# (deux parties exactes ; avec une seule, 9 728 000 octets, aMule compare la mauvaise empreinte et ne finit jamais)
head -c 10000000 /dev/urandom > A/in/alice.avi; seq 900000 > A/in/alice.txt; head -c 19456000 /dev/urandom > A/in/exact.bin
../edkdrv --links 10.77.0.1:5662 A/in/* > links.txt
(sleep 75 | timeout 75 amuled -c "$D/M" -o > mule.log 2>&1) & M=$!
(sleep 1; echo "set maxup=900"; sleep 2; echo "kad 10.77.0.1 5872"; n=0
 while [ $n -lt 62 ] && [ "$(ls M/Incoming | wc -l)" -lt 3 ]; do sleep 1; n=$((n+1)); done
 sleep 2; echo "secondes $n" > seconds.txt; echo uploads; echo status; echo quit) | KORINEDK_TRACE=1 timeout 75 ../edkdrv A 5662 5672 alice > a.log 2> trace.log & A=$!
sleep 4; (sed 's/^/add /' links.txt; sleep 1; echo quit) | amulecmd -h 127.0.0.1 -p 5812 -P secret 2>&1 | grep '>'
wait $A; pkill -P $M; cat a.log seconds.txt; (cd A/in; md5sum *) > a.md5; (cd M/Incoming; md5sum -c ../../a.md5) && echo RÉUSSI || echo ÉCHEC
