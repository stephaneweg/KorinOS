#!/bin/bash
# install.sh -- assemble l'app Korin de Nova Colonies dans build/novacolonies.app : exécutable, manifeste, icône et
# game/ (les ressources du jeu, voir tools/sync_game.sh). Avec --install, copie ensuite le dossier dans /apps
# (dossier du système : seulement avec l'accord de l'utilisateur).
set -e
P="$(cd "$(dirname "$0")/.." && pwd)"
APP="$P/build/novacolonies.app"
[ -x "$P/build/main" ] || { echo "build/main absent : python3 -I tools/build.py"; exit 1; }
[ -d "$P/game/assets" ] || { echo "game/ absent : tools/sync_game.sh"; exit 1; }
rm -rf "$APP"
mkdir -p "$APP"
cp "$P/build/main" "$APP/main"
chmod +x "$APP/main"
cp "$P/app.txt" "$P/README.md" "$APP/"
[ -x /tmp/icon_rgba ] || g++ -O2 "$P/tools/icon_rgba.cpp" -I/devtools/gcc/include -L/devtools/gcc/lib -lpng16 -lz -o /tmp/icon_rgba
/tmp/icon_rgba "$P/game/assets/splash/icon.png" "$APP/icon.rgba"
cp -r "$P/game" "$APP/game"
echo "Assemblée : $APP ($(du -sh "$APP" | cut -f1))"
if [ "$1" = "--install" ]; then
	rm -rf /apps/novacolonies.app
	cp -r "$APP" /apps/novacolonies.app
	chmod +x /apps/novacolonies.app/main
	echo "Installe : /apps/novacolonies.app/main"
fi
