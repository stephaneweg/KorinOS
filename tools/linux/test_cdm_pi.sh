#!/bin/sh
# test_cdm_pi.sh -- l'essai de bout en bout de l'hôte du module Widevine DANS Korin sur le Pi, sous QEMU raspi4b
# avec le réseau (usb-net), sur le noyau C (tools/pi/kernel_compare.py --c-only, la carte de build.ps1) :
#
#   WIDEVINE_SO=…/libwidevinecdm.so sh tools/linux/test_cdm_pi.sh            (cdmtest : le module appelé directement)
#   WIDEVINE_SO=…/libwidevinecdm.so ESSAI=ipctest sh tools/linux/test_cdm_pi.sh (ipctest : par cdmhost, comme Jet)
#
# Le module est celui de Google pour Linux arm64 (le serveur de composants, arch arm64 ; jamais dans nos paquets) ;
# le début du flux d'essai vient de ARCH=aarch64 sh tools/linux/cdmtest.sh. Avant : ARCH=aarch64 sh
# tools/linux/build.sh. Variables :
#   CA=fichier.pem  des autorités de plus dans /etc/ca-bundle de la carte d'essai (le magasin de l'OpenSSL de Korin) :
#                   un mandataire qui intercepte TLS, comme celui des sessions dans le nuage (/root/.ccr/ca-bundle.crt)
#   ARGS            des options de cdmtest (-f : l'empreinte de chaque image ; -m N : celle des macroblocs de l'image N)
#   ENVV            des variables devant cdmtest (LINUX_TRACE_SYS=/tmp/tr…) ; PRE, POST : des commandes avant, après
# Sortie : build/pi/linux/cdmtest-run/out.txt. Attendu : licence, audio 85bba6b1d46b3472 (comme sous Linux) ; vidéo
# 1b94bc79cd571665 sous QEMU (sous Linux 967a04bdc5ec8b46 : 3 macroblocs de luminance des images 158 à 199 diffèrent,
# docs/etude/WIDEVINE.md « Le Pi »).
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT"
OUT=build/pi/linux
SO=${WIDEVINE_SO:?WIDEVINE_SO=…/libwidevinecdm.so}
[ -f "$OUT/cdmtest" ] || { echo "d'abord : ARCH=aarch64 sh tools/linux/build.sh" >&2; exit 1; }
[ -s "$OUT/media/angel-one-144p.mp4" ] && [ -s "$OUT/media/angel-one-aac.mp4" ] ||
	{ echo "d'abord : ARCH=aarch64 sh tools/linux/cdmtest.sh MODULE (il télécharge le début du flux)" >&2; exit 1; }
B=$OUT/cdmtest-run
rm -rf "$B"
mkdir -p "$B/ov/bin" "$B/ov/widevine" "$B/ov/bt" "$B/ov/etc"
STRIP=${KORIN_TOOLCHAINS:-/opt/toolchains}/aarch64-onyx-elf-14.2/bin/aarch64-onyx-elf-strip
for f in cdmtest cdmhost ipctest; do "$STRIP" -o "$B/ov/bin/$f" "$OUT/$f"; done
cp "$SO" "$B/ov/widevine/libwidevinecdm.so"
cp "$OUT/media/angel-one-144p.mp4" "$B/ov/widevine/video.mp4"
cp "$OUT/media/angel-one-aac.mp4" "$B/ov/widevine/audio.mp4"
if [ -n "${CA:-}" ]; then
	cat skel/sd0/etc/ca-bundle "$CA" >"$B/ov/etc/ca-bundle"
fi
LIC=https://cwip-shaka-proxy.appspot.com/no_auth
cat >"$B/run.sh" <<RUN
cd /widevine
sleep 15
${PRE:-}
echo "=== ${ESSAI:-cdmtest}"
if [ "${ESSAI:-cdmtest}" = ipctest ]; then
	/bin/ipctest /bin/cdmhost /widevine/libwidevinecdm.so /widevine/video.mp4 $LIC /widevine/audio.mp4 --storage /tmp/cdmstore ${ARGS:-}
else
	${ENVV:-} /bin/cdmtest /widevine/libwidevinecdm.so /widevine/video.mp4 $LIC /widevine/audio.mp4 --storage /tmp/cdmstore ${ARGS:-}
fi
echo "code \$?"
${POST:-}
RUN
python3 -I tools/pi/kernel_compare.py --c-only --bin build/pi/tools --overlay "$B/ov" --script "$B/run.sh" \
	--timeout "${TIMEOUT:-1500}" || true
sed -n '/@@BT_DEBUT/,/@@BT_FIN/p' build/pi/cmp/uart_c.log >"$B/out.txt"
grep -E "^===|\[ok\]|ÉCHEC|RÉUSSI|empreinte|HTTP|^code|cdmtest :|ipctest :" "$B/out.txt" || tail -40 build/pi/cmp/uart_c.log
