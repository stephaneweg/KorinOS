#!/bin/sh
# test_eme_jet_pi.sh -- Widevine dans Jet sur le Pi, sous QEMU raspi4b avec le réseau (usb-net), sur le noyau C
# (tools/pi/kernel_compare.py --c-only, la carte de build.ps1) ; docs/etude/WIDEVINE.md « Le Pi » :
#
#   WIDEVINE_SO=…/libwidevinecdm.so [JET=…/jet.app] [CA=…pem] sh tools/linux/test_eme_jet_pi.sh
#   KS=update [JET=…] [CA=…] sh tools/linux/test_eme_jet_pi.sh   (cdmupdate télécharge le module chez Google)
#
# Le module de Google pour Linux arm64 (jamais dans nos paquets) va dans /res/widevine de la carte d'essai, comme la
# case des réglages de Jet l'y met ; JET : le Jet du Pi construit par build-jet.sh (cdmhost et cdmupdate dans
# libexec ; ~/armpi-webkit-build/out/jet.app par défaut). La page tools/webkit/tests/eme-widevine.html et le début du
# flux Widevine de Shaka (ARCH=aarch64 sh tools/linux/cdmtest.sh) sont servis sur le port 8642 de la machine :
# http://10.0.2.2:8642/ pour QEMU ; la licence vient du serveur de test de Shaka. La page envoie chaque ligne de son
# journal au serveur de l'essai (GET /result?…) : « EME-WIDEVINE : RÉUSSI » attendu.
# CA=fichier.pem : des autorités de plus dans /etc/ca-bundle (le mandataire TLS des sessions dans le nuage).
# PLAIN=1 : une page simple, sans module (Jet seul, pour séparer un défaut de Jet d'un défaut d'EME).
# Sortie : build/pi/linux/emetest/{page.txt,out.txt} (out.txt : le journal de Jet et sysstat).
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT"
OUT=build/pi/linux
JET=${JET:-$HOME/armpi-webkit-build/out/jet.app}
KS=${KS:-widevine}
[ -f "$JET/main" ] && [ -f "$JET/libexec/cdmhost" ] || { echo "pas de $JET/main ou de libexec/cdmhost (build-jet.sh)" >&2; exit 1; }
[ -s "$OUT/media/angel-one-144p.mp4" ] && [ -s "$OUT/media/angel-one-aac.mp4" ] ||
	{ echo "d'abord : ARCH=aarch64 sh tools/linux/cdmtest.sh MODULE (il télécharge le début du flux)" >&2; exit 1; }
B=$OUT/emetest
rm -rf "$B"
mkdir -p "$B/ov/apps" "$B/ov/etc"
cp -r "$JET" "$B/ov/apps/jet.app"
PRE=
if [ "$KS" = update ]; then
	PRE="/apps/jet.app/libexec/cdmupdate ; cat /res/widevine/version.txt"
elif [ -z "${PLAIN:-}" ]; then
	SO=${WIDEVINE_SO:?WIDEVINE_SO=…/libwidevinecdm.so}
	mkdir -p "$B/ov/res/widevine"
	cp "$SO" "$B/ov/res/widevine/libwidevinecdm.so"
	# (sa version, comme cdmupdate l'écrit : sans elle, la vérification du jour annonce une mise à jour et Jet ouvre
	# une boîte modale qui bloque la page jusqu'à la réponse)
	echo "${WIDEVINE_VERSION:-4.10.3112.0}" >"$B/ov/res/widevine/version.txt"
fi
touch "$B/ov/etc/web-console"
# Jet en app web (--app=emetest, /apps/emetest.app/webapp.txt) : le DRM permis sans la question de Jet (« … veut lire
# des contenus protégés. Permettre ? », une boîte modale que personne ne fermerait ici), comme les apps Netflix, Spotify
mkdir -p "$B/ov/apps/emetest.app"
printf 'title = EME\nurl = http://10.0.2.2:8642/index.html\nsites = 10.0.2.2\n' >"$B/ov/apps/emetest.app/webapp.txt"
# TRACE=1 : le réseau de WebKit dans le journal (/etc/web-trace-net) ; les process de Jet relevés chaque minute
[ -z "${TRACE:-}" ] || touch "$B/ov/etc/web-trace-net"
[ -z "${CA:-}" ] || cat skel/sd0/etc/ca-bundle "$CA" >"$B/ov/etc/ca-bundle"

WWW=$B/www
mkdir -p "$WWW"
if [ -n "${PLAIN:-}" ]; then
	printf '<!doctype html><title>simple</title><p>Page simple</p><script>fetch("result?" + encodeURIComponent("PLAIN : chargée"))</script>\n' >"$WWW/index.html"
else
	cp tools/webkit/tests/eme-widevine.html "$WWW/index.html"
fi
cp "$OUT/media/angel-one-144p.mp4" "$WWW/video.mp4"
cp "$OUT/media/angel-one-aac.mp4" "$WWW/audio.mp4"
python3 -m http.server 8642 --directory "$WWW" >"$B/www.log" 2>&1 &
SRV=$!
trap 'kill $SRV 2>/dev/null || true' EXIT

cat >"$B/run.sh" <<RUN
sleep 20
$PRE
( /apps/jet.app/main --app=emetest http://10.0.2.2:8642/index.html > /tmp/jet.log 2>&1 & ) ; echo Jet lancé
i=0
while [ \$i -lt ${WAIT:-600} ] && ! grep -q "RÉUSSI\|ÉCHEC" /tmp/jet.log; do
	sleep 10; i=\$((i+10))
	[ -z "${TRACE:-}" ] || [ \$((i % 60)) -ne 0 ] || { echo "@ \$i s"; sysstat | grep -E "jet|cdmhost|netd"; }
done
grep agent /tmp/jet.log
grep -c "cdmhost : module" /tmp/jet.log
sysstat
# (chaque process de Jet : ses appels les plus fréquents)
for p in \$(sysstat | grep " jet\$" | while read a b; do echo \$a; done); do sysstat \$p; done
tail -n 80 /tmp/jet.log
RUN
python3 -I tools/pi/kernel_compare.py --c-only --bin build/pi/tools --overlay "$B/ov" --script "$B/run.sh" \
	--timeout "${TIMEOUT:-2400}" >/dev/null 2>&1 || true
sed -n '/@@BT_DEBUT/,/@@BT_FIN/p' build/pi/cmp/uart_c.log >"$B/out.txt"
rm -rf "$B/ov"
python3 -I -c 'import sys, urllib.parse
for l in open(sys.argv[1], encoding="utf-8", errors="replace"):
    if "/result?" in l:
        print(urllib.parse.unquote(l.split("/result?", 1)[1].split(" HTTP/", 1)[0]))' "$B/www.log" | tee "$B/page.txt"
grep -aq "EME-WIDEVINE : RÉUSSI" "$B/page.txt"
