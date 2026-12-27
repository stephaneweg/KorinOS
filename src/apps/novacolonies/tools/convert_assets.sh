#!/bin/bash
# convert_assets.sh -- prépare les assets du jeu Godot pour le port natif : les FBX CraftPix deviennent des glTF
# (avec leur palette), dans build/assets/craftpix. Le reste (glTF KayKit, OBJ, sons, polices, shaders, .po) est lu tel quel.
#   bash tools/convert_assets.sh [dossier game du jeu Godot]
set -e
P=$(cd "$(dirname "$0")/.." && pwd)
G=${1:-$HOME/projects/SpaceGame/game}
for d in corvettes_frigates destroyers_cruisers; do
	mkdir -p "$P/build/assets/craftpix/$d"
	pal=$(cd "$G/assets/craftpix/$d" && ls T_Spase_*.png | head -1)
	cp "$G/assets/craftpix/$d"/*.png "$P/build/assets/craftpix/$d/"
	for f in "$G/assets/craftpix/$d"/*.fbx; do
		n=$(basename "$f" .fbx)
		out="$P/build/assets/craftpix/$d/$n.gltf"
		[ "$out" -nt "$f" ] && continue
		python3 -I "$P/tools/fbx2gltf.py" "$f" "$out" "$pal"
	done
done
echo "convert_assets : fait"
