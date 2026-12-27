#!/bin/bash
# sync_game.sh -- refait game/ (les ressources du jeu lues par l'exécutable) depuis le projet Godot
# (~/projects/SpaceGame/game : assets, shaders, traductions, sans les fichiers d'import ni les FBX) et les vaisseaux
# CraftPix convertis en glTF (build/assets, par tools/convert_assets.sh).
set -e
P="$(cd "$(dirname "$0")/.." && pwd)"
SRC="${1:-$HOME/projects/SpaceGame/game}"
[ -d "$SRC/assets" ] || { echo "projet Godot introuvable : $SRC"; exit 1; }
rm -rf "$P/game"
mkdir -p "$P/game"
cd "$SRC"
for d in assets shaders locale; do
	find "$d" -type f ! -name "*.import" ! -name "*.fbx" ! -name "*.FBX" ! -name "*.uid" | while read -r f; do
		mkdir -p "$P/game/$(dirname "$f")"
		cp "$f" "$P/game/$f"
	done
done
cp -r "$P/build/assets/." "$P/game/assets/"
echo "game/ : $(du -sh "$P/game" | cut -f1)"
