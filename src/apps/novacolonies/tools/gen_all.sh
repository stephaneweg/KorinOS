#!/bin/bash
# gen_all.sh -- refait les tables de données (src/data/*_k.h/.cpp et src/core/defs_gen.*) depuis les scripts du jeu
# Godot : à relancer quand le jeu d'origine change.
#   bash tools/gen_all.sh [dossier des scripts du jeu Godot]
set -e
P=$(cd "$(dirname "$0")/.." && pwd)
G=${1:-$HOME/projects/SpaceGame/game/scripts}
cd "$P"
mkdir -p data/defs src/data
python3 -I tools/gd_consts.py "$G/core/defs.gd" data/defs/defs.json
python3 -I tools/gen_consts.py data/defs/defs.json Defs src/core/defs_gen
ALL="Defs::load_consts ();"
INC='#include "core/defs_gen.h"'
for pair in view/models:ModelsK view/base_effects:BaseEffectsK view/fx3d:Fx3DK view/cloud_veil:CloudVeilK view/camera_rig:CameraRigK \
	view/galaxy_view_3d:GalaxyK view/planet_mesh:PlanetMeshK ui/ui:UIK ui/battle_cinematic:BattleK ui/splash_screen:SplashK \
	ui/nova_logo:LogoK ui/tutorial:TutorialK ui/credits_window:CreditsK ui/toasts:ToastsK ui/welcome_window:WelcomeK \
	ui/galaxy_window:GalaxyWinK ui/galaxy_viewport:GalaxyVpK audio/sfx:SfxK; do
	f=${pair%%:*}
	ns=${pair##*:}
	n=$(basename "$f")
	python3 -I tools/gd_consts.py "$G/$f.gd" "data/defs/$n.json" Defs=data/defs/defs.json
	python3 -I tools/gen_consts.py "data/defs/$n.json" "$ns" "src/data/${n}_k"
	ALL="$ALL $ns::load_consts ();"
	INC="$INC
#include \"data/${n}_k.h\""
done
cat > src/data/consts_all.cpp <<EOF
// consts_all.cpp -- généré par tools/gen_all.sh : charge toutes les tables de données.
$INC

void load_all_consts () { $ALL }
EOF
echo "gen_all : fait"
