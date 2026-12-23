#!/bin/sh
# Assemble MuseGadget pour Korin PC (docs/MUSEGADGET.md) : le paquet Python musegadget du Muse Gadget SDK
# (linux/src/musegadget, Apache 2.0, Meta Platforms), corrigé pour Korin (tools/musegadget/korin.patch), avec
# les fichiers propres à Korin (src/apps/musegadget), dans build/pc/musegadget/root :
#   lib/musegadget/            le paquet (ble_server_korin.py et korin_trust.py ajoutés)
#   lib/musegadget/LICENSE     la licence du SDK ; NOTICE.korin : ce que Korin a changé
#   bin/musegadget             la commande (#!/bin/python3) ; bin/akpipe : le son de la voix (AudioKit)
#   apps/musegadget.app/       la fenêtre (src/apps/musegadget/main.c, construite par tools/pc/apps.sh)
#   apps/musechat.app/         Muse Chat, la conversation avec l'avatar (src/apps/musechat, docs/MUSECHAT.md)
# tools/pc/sysroot.sh n'en sait rien : tools/musegadget/sysroot.sh <arbre> le copie dans un arbre (essais, paquet).
#
#   MUSE_SDK=/chemin/du/dépôt sh tools/musegadget/build.sh
# Sans MUSE_SDK : un clone de https://github.com/meta/muse-gadget-sdk au commit SDK_COMMIT (un téléchargement :
# à faire seulement avec l'accord de qui construit). Lancé dans WSL (sed, patch).
set -e
cd "$(dirname "$0")/../.."
SDK_COMMIT=dfff3ea5e2b97b493b0b6495cb290dd2221662ed
OUT=${MUSEGADGET_OUT:-build/pc/musegadget}
SDK=${MUSE_SDK:-}
if [ -z "$SDK" ]; then
	SDK=$OUT/sdk
	if [ ! -d "$SDK/.git" ]; then
		git clone --filter=blob:none https://github.com/meta/muse-gadget-sdk "$SDK"
	fi
	git -C "$SDK" checkout -q $SDK_COMMIT
fi
[ -f "$SDK/linux/src/musegadget/pair.py" ] || { echo "MUSE_SDK : pas de linux/src/musegadget dans $SDK" >&2; exit 1; }

R=$OUT/root
rm -rf "$R" "$OUT/src"
mkdir -p "$R/lib" "$R/bin" "$OUT/src"
cp -r "$SDK/linux/src/musegadget" "$OUT/src/"
find "$OUT/src" -name __pycache__ -prune -exec rm -rf {} +
# le dépôt Windows du SDK peut être en CRLF : le correctif est fait sur des fins de ligne LF
find "$OUT/src" -type f \( -name '*.py' -o -name '*.md' -o -name '*.lock' -o -name '*.service' -o -name '*.openrc' \
	-o -name '*.dinit' \) -exec sed -i 's/\r$//' {} +
(cd "$OUT/src" && patch -p1 --quiet --no-backup-if-mismatch) <tools/musegadget/korin.patch
cp src/apps/musegadget/ble_server_korin.py src/apps/musegadget/korin_trust.py src/apps/musegadget/korin_local.py \
	src/apps/musegadget/korin_service.py src/apps/musegadget/korin_ui.py src/apps/musegadget/korin_audio.py \
	src/apps/musegadget/korin_voice.py "$OUT/src/musegadget/"
cp "$SDK/LICENSE" "$OUT/src/musegadget/LICENSE"
cat >"$OUT/src/musegadget/NOTICE.korin" <<EOF
Muse Gadget SDK, linux/src/musegadget, commit $(git -C "$SDK" rev-parse HEAD 2>/dev/null || echo "?")
Copyright (c) Meta Platforms, Inc. and affiliates. Apache License 2.0 (LICENSE).

Modified by Korin OS (2026):
- pair.py: on Korin OS, BleServer comes from ble_server_korin.py (the btd Bluetooth stack, through btdev)
  instead of ble_server.py (BlueZ and D-Bus).
- service.py: runs without its local socket (Korin OS has no named AF_UNIX sockets) and without asyncio
  signal handlers where the platform has none.
- muse_api.py: the VM lookup is tried 3 times (4.5 s each) when no HTTP answer came (a connection reset or a
  stalled TLS handshake).
- cli.py: on Korin OS, "run" builds KorinService (korin_service.py) and send-user-msg uses its local link over
  127.0.0.1 (korin_local.py); "voice-call --live" plays and records through AudioKit (korin_audio.py, /bin/akpipe);
  a hidden "ui" command is the MuseGadget window's helper (korin_ui.py).
- terminal_chat.py: on Korin OS, it reaches the service through korin_local.py.
Added by Korin OS: ble_server_korin.py, korin_trust.py (a copy of the system trust store without the roots
tls.py distrusts, through SSL_CERT_FILE), korin_local.py, korin_service.py, korin_ui.py, korin_audio.py,
korin_voice.py. The launcher is /bin/musegadget; the window is /apps/musegadget.app (C, Korin OS UIKit).
EOF
cp -r "$OUT/src/musegadget" "$R/lib/"
cp src/apps/musegadget/musegadget "$R/bin/musegadget"
chmod 755 "$R/bin/musegadget"
# la fenêtre (tools/pc/apps.sh musegadget) et akpipe, le son pour la voix (tools/bin/build_c.sh akpipe)
# et Muse Chat, la conversation avec l'avatar aux yeux cyan (tools/pc/apps.sh musechat, docs/MUSECHAT.md)
for f in build/pc/apps/sdroot/apps/musegadget.app/main build/pc/apps/sdroot/apps/musechat.app/main build/bin/x86_64/akpipe; do
	[ -f "$f" ] || { echo "musegadget : $f manque (sh tools/pc/apps.sh musegadget musechat ; sh tools/bin/build_c.sh akpipe)" >&2; exit 1; }
done
mkdir -p "$R/apps"
cp -r build/pc/apps/sdroot/apps/musegadget.app build/pc/apps/sdroot/apps/musechat.app "$R/apps/"
cp build/bin/x86_64/akpipe "$R/bin/akpipe"
python3 -m py_compile "$R/bin/musegadget"
find "$R" -name __pycache__ -prune -exec rm -rf {} +
echo "musegadget : $(find "$R" -type f | wc -l) fichiers dans $R"
