#!/bin/sh
# build.sh -- la suite bureautique par la chaine croisee (WSL), pour aller vite : memes sources, memes options que
# pibuild.mk sous ARMPI, hors du depot et du selfhost, comme Koton. -> build/office/sdroot/apps/<nom>.app/{main,app.txt,data},
# que build.ps1 met sur la carte.
#
#   sh tools/office/build.sh [letters sheet slides folio diagram cardfile media circuits basic qbasic qbstudio gpiolab turtle cosmozoom irc mail telegram courier paint pdf photos calendar notes vector pocketqi help imageview screenshot budget]
#   JOBS=8 sh tools/office/build.sh sheet
#
# A lancer depuis la racine du depot, apres tools/gcc/kits.sh (les relais des kits dans build/gcc/sdroot/gcc/lib).
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
TOOL=${TOOL:-${KORIN_TOOLCHAINS:-/opt/toolchains}/aarch64-onyx-elf-14.2}
TC=$TOOL/bin/aarch64-onyx-elf-
GCC=$ROOT/build/gcc/sdroot/gcc
OUT=$ROOT/build/office
JOBS=${JOBS:-8}
# (terminal ... arkanoid : les apps passées de l'assembleur au C, docs/etude/PC-PILOTES.md « Apps asm en C » : leur main
# remplace celui de l'asm sur la carte ; 2048 ... tetris : les apps d'Onyx refaites depuis leur source, « Apps d'Onyx en C/C++ » ; l'asm reste dans src/apps, assemblé par build.ps1, jusqu'à sa validation sur le Pi)
[ $# -gt 0 ] || set -- letters sheet slides folio diagram cardfile media circuits basic qbasic qbstudio gpiolab turtle cosmozoom irc mail telegram courier calendar notes paint pdf photos vector printd archiver iconedit disks pinball critters arabesque pocketqi help imageview screenshot budget 	terminal files welcome editor viewer calculator uidemo builder mediaplayer mixer music piano recorder targets bubbles arkanoid 	2048 clock control fmtracker musicmachine manuscript freecell gamelib invaders mandelbrot pipes same snake solitaire taskman tetris weather asteroids jamendo korinville korinarcade donjonsarl relics undervault morpho drums imgmount
mkdir -p "$OUT"
sed -E "s#/[^ ]*/build/posix#$ROOT/build/posix#g" "$ROOT/build/posix/lib/posix.specs" > "$OUT/posix.specs"

BASEFLAGS="-mcpu=cortex-a72 -specs=$OUT/posix.specs -O2 -g0 -ffunction-sections -fdata-sections -MMD -MP -I. -I$GCC/include/kits -I$ROOT/src/kits/uikit/include"
for app; do
	# (OpenSSL, le seul TLS de l'OS, n'est pas sous /devtools/gcc : ces apps ne se construisent que sur le PC)
	FLAGS=$BASEFLAGS
	SSL=
	case $app in mail|telegram|courier|pocketqi|budget|jamendo|folio)	# (folio : Argon2id et AES-GCM, docs/DESIGN-CARNET.md §14)
		FLAGS="$FLAGS -I$ROOT/build/openssl/include"
		SSL="-L$ROOT/build/openssl/lib -lssl -lcrypto" ;;
	pdf)	# (MuPDF, hors du depot : tools/pdf/build.sh)
		FLAGS="$FLAGS -I$ROOT/build/pdf/include -DHAVE_SIGSETJMP=0"
		SSL="-L$ROOT/build/pdf -lmupdf" ;;
	vector)	# (Skia, HarfBuzz, libxml2 : le sysroot de tools/webkit/build-deps.sh ; les options de Skia viennent de skia.pc)
		SR=${SR:-$HOME/armpi-webkit-build/sysroot}
		FLAGS="$FLAGS -I$SR/include/skia -I$SR/include/harfbuzz -I$SR/include/libxml2 $(PKG_CONFIG_LIBDIR=$SR/lib/pkgconfig pkg-config --cflags-only-other skia)"
		SSL="-L$SR/lib -lskia -lxml2 -lharfbuzz -lfreetype -lpng16 -ljpeg -lwebpmux -lwebpdemux -lwebp -lsharpyuv -lbrotlidec -lz" ;;
	vibe|claude|mai)	# (libacp, le client ACP de Vibe : src/lib/acp, compilée avec l'app ; docs/PYTHON-PORT.md « Étape 9 » ;
		# claude : le même source avec le profil Claude, docs/CLAUDE-ACP.md)
		FLAGS="$FLAGS -I$ROOT/src/lib/acp" ;;
	pinball|arabesque)	# (la physique d'Onyx, le moteur d'Arabesque et son port Windows : memes bits partout)
		FLAGS="$FLAGS -ffp-contract=off" ;;
	terracube)	# (OpenGL ES 3 par GlKit, prebuilt/mesa comme les emulateurs ; json.c de libacp : le MCP ; comme
		# tools/pc/apps.sh)
		FLAGS="$FLAGS -I$ROOT/src/lib/acp -I$ROOT/tools/mesa/armgl -I$ROOT/prebuilt/mesa/include -I$ROOT/src/kits/gpukit/gl"
		SSL="$ROOT/prebuilt/mesa/lib/libglkit.a" ;;
	korinville|korinarcade|donjonsarl|boostercie)	# (docs/KORINVILLE.md, docs/KORINARCADE.md, docs/DONJONSARL.md, docs/BOOSTERCIE.md : OpenGL ES 3 par GlKit, comme TerraCube)
		FLAGS="$FLAGS -I$ROOT/tools/mesa/armgl -I$ROOT/prebuilt/mesa/include"
		SSL="$ROOT/prebuilt/mesa/lib/libglkit.a" ;;
	grimoire)	# (docs/GRIMOIRE.md : le rendu de Korinville, ui/json.hpp de Koton, OpenSSL pour le MJ et la voix ; les jeux de games/ : plus bas)
		FLAGS="$FLAGS -I$ROOT/tools/mesa/armgl -I$ROOT/prebuilt/mesa/include -I$ROOT/build/openssl/include -I$ROOT/src/apps/koton"
		SSL="$ROOT/prebuilt/mesa/lib/libglkit.a -L$ROOT/build/openssl/lib -lssl -lcrypto" ;;
	musicmachine)	# (le moteur de Koton, inclus par ses koton_*.cpp : ui/json.hpp)
		FLAGS="$FLAGS -I$ROOT/src/apps/koton" ;;
	manuscript)	# (src/lib/copilot, compilée avec l'app ; ui/json.hpp de Koton)
		FLAGS="$FLAGS -I$ROOT/src/lib/copilot -I$ROOT/src/apps/koton" ;;
	base)	# (la base de donnees : DBKit avec SQLite, ARCH=aarch64 sh tools/dbkit/build.sh ; comme tools/pc/apps.sh)
		FLAGS="$FLAGS -I$ROOT/src/lib/dbkit -I$ROOT/src/lib/dbforms"
		SSL="$ROOT/build/dbkit/lib/libdbkit.a" ;;
	win16)	# (les programmes de Windows 3.x, docs/etude/WIN16.md : le coeur i486 de MAME, mame/, inclus par cpu.cpp)
		FLAGS="$FLAGS -O3 -w" ;;
	esac
	S=$ROOT/src/apps/$app
	O=$OUT/obj/$app
	A=$OUT/sdroot/apps/$app.app
	[ "$app" != basic ] || A=$OUT/sdroot/bin	# (le runtime de BASIC, pibuild bin : docs/BASIC.md)
	if [ "$app" = printd ]; then	# (le service d'impression : docs/IMPRESSION.md ; pdfwrite.h de Letters, stb_image.h de Paint)
		S=$ROOT/src/sys/printd
		A=$OUT/sdroot/sys
		FLAGS="$FLAGS -I$ROOT/src/apps/letters -I$ROOT/src/apps/paint"
	fi
	mkdir -p "$O" "$A"
	cd "$S"
	: > "$O/make.mk"
	{
		echo 'all:'
		# (data/ : des fichiers poses a cote du programme, jamais compiles)
		# (applet/ : un volet de Reglages, construit a part ; mame/ : inclus par cpu.cpp de win16 ; web/ : servi tel quel)
		{ find . -name '*.c' -o -name '*.cpp' | sed 's#^\./##' | grep -v '^data/' | grep -v '^applet/' | grep -v '^mame/' | grep -v '^web/'
		  case $app in vibe|claude|mai) ls "$ROOT"/src/lib/acp/*.c ;; manuscript) ls "$ROOT"/src/lib/copilot/*.cpp ;; terracube) echo "$ROOT/src/lib/acp/json.c" ;; esac; } | while read -r f; do
			# (une source hors du dossier de l'app : son .o sous son seul nom)
			case $f in /*) o=$O/$(echo "$f" | sed 's#.*/##; s/\.[a-z]*$//').o ;; *) o=$O/$(echo "$f" | sed 's/\.[a-z]*$//').o ;; esac
			echo "all: $o"
			echo "$o: $f"
			echo "	@mkdir -p \$(dir \$@)"
			echo "	@echo $app : $f"
			case $f in
			*.cpp) echo "	${TC}g++ -std=gnu++20 -Wno-write-strings $FLAGS -c $f -o \$@" ;;
			*) echo "	${TC}gcc $FLAGS -c $f -o \$@" ;;
			esac
			echo "-include $(echo "$o" | sed 's/\.o$/.d/')"
		done
	} > "$O/make.mk"
	make -s -j"$JOBS" -f "$O/make.mk"
	LD=${TC}gcc
	[ -z "$(find . -name '*.cpp' | grep -v '^\./data/')" ] || LD=${TC}g++
	# (comme pibuild.mk : tous les relais de kits ; ld ne prend que ce qui est appele)
	LIBS=$(ls "$GCC"/lib/lib*.a | sed 's#.*/lib\(.*\)\.a#-l\1#' | tr '\n' ' ')
	# (Réglages : hôte de dlopen, comme tools/pc/apps.sh ; les volets des paquets, sys/applets/*.so, prennent ses
	# symboles : sans -rdynamic, aucun ne se chargeait sur le Pi, 09/12/2026)
	LINKX=
	[ "$app" != control ] || LINKX=-rdynamic
	$LD -mcpu=cortex-a72 -specs="$OUT/posix.specs" $LINKX -Wl,--gc-sections $(find "$O" -name '*.o') -L"$GCC/lib" $LIBS $SSL -lm -o "$O/main"
	if [ "$app" = basic ]; then
		${TC}strip -o "$A/basic" "$O/main"
		ls -l "$A/basic"
		# (ce que #import lit : /lib/<kit>.bi, docs/BASIC.md)
		L=$OUT/sdroot/lib
		mkdir -p "$L"
		cp "$ROOT"/src/lib/basic/bi/*.bi "$L/"
		for k in audiokit netkit gpukit mediakit archivekit documentkit gpiokit printerkit; do python3 -I "$ROOT/tools/kits/abi2bas.py" "$ROOT/src/kits/$k/$k.abi" "$L"; done
		for k in uikit appkit; do python3 -I "$ROOT/tools/kits/abi2bas.py" "$ROOT/src/kits/$k/$k.abi" "$L" --head "$ROOT/src/lib/basic/bi/$k.head"; done
		continue
	fi
	if [ "$app" = printd ]; then
		${TC}strip -o "$A/printd" "$O/main"
		ls -l "$A/printd"
		continue
	fi
	${TC}strip -o "$A/main" "$O/main"
	cp app.txt "$A/"
	[ ! -f SKILL.md ] || cp SKILL.md "$A/"	# (la compétence des agents : clé skill de app.txt, docs/ABI.md)
	[ ! -d data ] || cp -r data/. "$A/"
	# (les préréglages d'exemple d'Arabesque : HOME:/arabesque, le paquet arabesque-samples)
	[ "$app" != arabesque ] || [ ! -d presets ] || { mkdir -p "$OUT/sdroot/home/public/arabesque"; cp presets/*.arb "$OUT/sdroot/home/public/arabesque/"; }
	# (les rythmes d'exemple de la Boîte à rythmes : /home/public/DrumMachine, le paquet drums-samples)
	[ "$app" != drums ] || { mkdir -p "$OUT/sdroot/home/public/DrumMachine"; cp models/*.drum "$OUT/sdroot/home/public/DrumMachine/"; }
	[ "$app" != grimoire ] || for g in "$ROOT"/games/*/; do mkdir -p "$A/games"; python3 "$ROOT/tools/grimoire/mkgame.py" "$g" "$A/games/$(basename "$g").grim"; done
	ls -l "$A/main"
done
