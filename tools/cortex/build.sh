#!/bin/bash
# build.sh -- Cortex, le second cerveau des agents (src/apps/cortex ; docs/etude/SECOND-CERVEAU.md,
# docs/DESIGN-CORTEX.md) : le moteur cortex-core, la commande cortex et l'essai de l'index fts5check, pour Korin et
# pour Windows. Dans WSL ou le cloud, depuis la racine, après tools/rust/build.sh pour l'architecture voulue :
#     ARCH=x86_64 bash tools/cortex/build.sh   -> build/pc/rust/tests/{cortex,fts5check} (le PC, testimage.py --pc)
#                                                 et l'app : build/pc/apps/sdroot/apps/cortex.app (main, app.txt,
#                                                 icon.rgba ; après tools/pc/apps.sh, pour libuikit.a)
#     bash tools/cortex/build.sh               -> build/rust/tests/{cortex,fts5check}    (le Pi, ARCH=aarch64 par défaut),
#                                                 l'app dans build/pi/apps/sdroot (après tools/gcc/kits.sh)
#     TEST=1 ...                                  d'abord cargo test sur la machine de construction
#     WIN=1 bash tools/cortex/build.sh         -> build/windows/cortex/{cortex-cli,cortex-app,fts5check}.exe, et
#                                                 Cortex-<version>-windows.zip (Cortex.exe, bin\cortex.exe, Installer.cmd,
#                                                 install.ps1, LISEZMOI.txt : src/apps/cortex/windows)
#                                                 (x86_64-pc-windows-gnu, mingw-w64 ; seulement Windows, rien pour Korin ;
#                                                 cortex-app : l'app, l'hôte eframe de la fonction desktop)
#     CHECK=1 ...                                 aussi les essais de cortex-core (cargo test --no-run) en programmes :
#                                                 Korin : cortex-unit, cortex-memory à côté de fts5check ; Windows :
#                                                 build/windows/cortex/cortex-etape9-windows.zip (essai.cmd ; essai-claude.cmd :
#                                                 Claude Code et la mémoire, tools/cortex/claudetest.py ; essai-app.cmd :
#                                                 l'app sur la mémoire de démonstration, tools/cortex/demo.py ; essai-seance.cmd : une séance, sessiontest.py)
# Essai sous QEMU (PC) : un exécutable de HOME:/ est refusé sur le disque d'essai (« sh: erreur 1 ») ; mettre
# fts5check dans build/pc/sysroot/bin (sous le verrou build/pc.lock) le temps de faire l'image, puis l'enlever :
#     python -I tools/rust/testimage.py --pc
#     python -I tools/rust/testimage.py --pc-run "cd HOME:/rust && fts5check ." "fts5check /tmp"
#     python -I tools/rust/testimage.py --pc-run "@300 cortex-unit --test-threads 1" "@300 cortex-memory --test-threads 1"
# (les essais git de cortex-memory demandent git dans l'image : tools/git/build.sh puis tools/pc/sysroot_git.sh ; sans
# lui, ils sont sautés ; l'essai de la commande, tests/cli.rs, ne tourne que sur la machine de construction)
# Les dossiers target sont hors du dépôt : ~/korin-craft/target-cortex* (KORIN_CRAFT).
set -e
cd "$(dirname "$0")/../.."
# les programmes d'essai d'une sortie de « cargo test --no-run » : « unit » et le nom de chaque tests/<nom>.rs
tests_of() {
	sed -n 's/.*Executable unittests src\/lib.rs (\(.*\))$/unit \1/p; s/.*Executable tests\/\([a-z_]*\)\.rs (\(.*\))$/\1 \2/p' "$1" |
		sed 's/^unit \(.*cortex_ui-[^/]*\)$/ui \1/; s/^unit \(.*cortex_agents-[^/]*\)$/agents \1/' | grep -v '^selftest \|^cli '
}
ROOT=$(pwd)
W=${KORIN_CRAFT:-$HOME/korin-craft}
mkdir -p "$W"
S=src/apps/cortex
ARCH=${ARCH:-aarch64}

if [ -n "${TEST:-}" ]; then
	(cd $S && CARGO_TARGET_DIR=$W/target-cortex-host cargo test --workspace --quiet)
fi

if [ -n "${WIN:-}" ]; then
	# Windows : la chaîne GNU (mingw-w64) ; la version MSVC se construit sur le PC Windows (cargo build --release)
	command -v x86_64-w64-mingw32-gcc >/dev/null ||
		{ echo "cortex : x86_64-w64-mingw32-gcc absent (apt-get install gcc-mingw-w64-x86-64)" >&2; exit 1; }
	rustup target list --installed | grep -qx x86_64-pc-windows-gnu || rustup target add x86_64-pc-windows-gnu
	# l'icône de Cortex.exe et de sa fenêtre (build.rs : CORTEX_ICON)
	mkdir -p "$W/cortex-icon"
	python3 -E -P tools/cortex/icon.py "$W/cortex-icon/cortex.png" "$W/cortex-icon/cortex.ico"
	(cd $S && export CARGO_TARGET_DIR=$W/target-cortex-win CORTEX_ICON=$W/cortex-icon \
		CC_x86_64_pc_windows_gnu=x86_64-w64-mingw32-gcc AR_x86_64_pc_windows_gnu=x86_64-w64-mingw32-ar \
		CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER=x86_64-w64-mingw32-gcc &&
		cargo build --release --target x86_64-pc-windows-gnu -p cortex-core --example fts5check -p cortex-cli --bin cortex &&
		cargo build --release --target x86_64-pc-windows-gnu -p cortex-app --features desktop)
	D=$ROOT/build/windows/cortex
	mkdir -p "$D"
	cp "$W/target-cortex-win/x86_64-pc-windows-gnu/release/examples/fts5check.exe" "$D/"
	x86_64-w64-mingw32-strip -o "$D/cortex-cli.exe" "$W/target-cortex-win/x86_64-pc-windows-gnu/release/cortex.exe"
	x86_64-w64-mingw32-strip -o "$D/cortex-app.exe" "$W/target-cortex-win/x86_64-pc-windows-gnu/release/cortex-app.exe"
	echo "cortex : $D/cortex-cli.exe ($(stat -c %s "$D/cortex-cli.exe") octets)"
	echo "cortex : $D/cortex-app.exe ($(stat -c %s "$D/cortex-app.exe") octets)"
	echo "cortex : $D/fts5check.exe ($(stat -c %s "$D/fts5check.exe") octets)"
	# le zip de Cortex (étape 9) : un dossier Cortex à extraire ; Installer.cmd (install.ps1) l'installe pour le
	# compte (%LOCALAPPDATA%\Programs\Cortex, menu Démarrer, PATH, Applications installées, Claude Code)
	V=$(sed -n 's/^version = "\(.*\)"$/\1/p' $S/Cargo.toml | head -1)
	R=$D/zip/Cortex
	rm -rf "$D/zip" && mkdir -p "$R/bin"
	cp "$D/cortex-app.exe" "$R/Cortex.exe"
	cp "$D/cortex-cli.exe" "$R/bin/cortex.exe"
	crlf() { sed 's/\r*$/\r/' "$1"; }
	crlf $S/windows/Installer.cmd > "$R/Installer.cmd"
	# (PowerShell 5.1 et le Bloc-notes : de l'UTF-8 avec sa marque, sinon les accents sont lus en ANSI)
	{ printf '\357\273\277'; crlf $S/windows/install.ps1; } > "$R/install.ps1"
	{ printf '\357\273\277'; crlf $S/windows/LISEZMOI.txt | sed "s/@VERSION@/$V/"; } > "$R/LISEZMOI.txt"
	rm -f "$D"/Cortex-*-windows.zip
	(cd "$D/zip" && zip -q -9 -r "$D/Cortex-$V-windows.zip" Cortex)
	echo "cortex : $D/Cortex-$V-windows.zip ($(stat -c %s "$D/Cortex-$V-windows.zip") octets)"
	if [ -n "${CHECK:-}" ]; then
		(cd $S && CARGO_TARGET_DIR=$W/target-cortex-win \
			CC_x86_64_pc_windows_gnu=x86_64-w64-mingw32-gcc AR_x86_64_pc_windows_gnu=x86_64-w64-mingw32-ar \
			CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER=x86_64-w64-mingw32-gcc \
			cargo test --release --target x86_64-pc-windows-gnu --workspace --no-run) 2> "$W/cortex-win-tests.log"
		E=$D/etape9
		rm -rf "$E" && mkdir -p "$E"
		tests_of "$W/cortex-win-tests.log" | while read -r name exe; do
			x86_64-w64-mingw32-strip -o "$E/cortex-$name.exe" "$exe"
		done
		cp "$D/cortex-cli.exe" "$E/cortex.exe"
		printf '@echo off\r\nrem Cortex : les essais du moteur (notes, index, visibilite, ecriture, A relire, git, briefing, import) et de l interface.\r\nrem Les essais git demandent Git for Windows dans le PATH ; sans lui, ils sont sautes.\r\ncd /d "%%~dp0"\r\nfor %%%%t in (cortex-unit cortex-memory cortex-brief cortex-ui cortex-agents) do (\r\n  echo === %%%%t ===\r\n  %%%%t.exe --test-threads 1 --nocapture\r\n  echo.\r\n)\r\necho === cortex-engines (les trois moteurs, de faux agents et un faux point d acces) ===\r\ncortex-engines.exe\r\npause\r\n' > "$E/essai.cmd"
		# Claude Code avec la mémoire (le vrai Claude Code de la machine, un faux modèle : aucune clé, rien ne sort)
		mkdir -p "$E/tools/cortex"
		cp "$ROOT/tools/cortex/claudetest.py" "$ROOT/tools/cortex/fakeclaude.py" "$ROOT/tools/cortex/demo.py" "$ROOT/tools/cortex/sessiontest.py" "$E/tools/cortex/"
		cp "$D/cortex-app.exe" "$E/"
		# l'app (étape 5) sur une mémoire de démonstration, refaite à chaque essai dans %TEMP% (Git for Windows pour
		# l'historique ; sans lui, la note n'a pas d'historique)
		printf '@echo off\r\nrem Cortex : l app sur une memoire de demonstration (les notes des maquettes), refaite dans le dossier temporaire.\r\nrem Python 3 dans le PATH ; Git for Windows pour l historique des notes.\r\ncd /d "%%~dp0"\r\npython -I tools\\cortex\\demo.py "%%TEMP%%\\cortex-demo"\r\nset CORTEX_HOME=%%TEMP%%\\cortex-demo\\home\r\nstart "" cortex-app.exe\r\n' > "$E/essai-app.cmd"
		printf '@echo off\r\nrem Cortex : une seance de Claude Code (celui du PATH) avec la memoire : le briefing par le crochet,\r\nrem une recherche et une proposition par le serveur MCP. Le modele est faux (tools\\cortex\\fakeclaude.py) :\r\nrem aucune cle, aucun compte, rien ne sort ; un ~/.claude d essai dans un dossier temporaire. Python 3 dans le PATH.\r\ncd /d "%%~dp0"\r\npython -I tools\\cortex\\claudetest.py --cortex cortex.exe\r\npause\r\n' > "$E/essai-claude.cmd"
		# une séance de l'app (étape 7) par cortex-app --drive : le vrai Claude Code de la machine, le faux modèle
		printf '@echo off\r\nrem Cortex : une seance de l app (cortex-app --drive : la logique de l interface) avec Claude Code (celui du PATH, s il y est),\r\nrem puis avec l agent integre (compatible OpenAI) : briefing, recherche et proposition par le serveur MCP, puis Clore ;\r\nrem pour Claude Code, une consolidation. Le modele est faux (tools\\cortex\\fakeclaude.py) :\r\nrem aucune cle, aucun compte, rien ne sort ; un ~/.claude d essai dans un dossier temporaire. Python 3 dans le PATH.\r\ncd /d "%%~dp0"\r\npython -I tools\\cortex\\sessiontest.py --app cortex-app.exe --cortex cortex.exe\r\npause\r\n' > "$E/essai-seance.cmd"
		(cd "$D" && rm -rf etape2 etape3 etape5 etape7 etape8 cortex-etape7-windows.zip cortex-etape2-windows.zip cortex-etape3-windows.zip cortex-etape5-windows.zip cortex-etape8-windows.zip cortex-etape9-windows.zip && zip -q -9 -r cortex-etape9-windows.zip etape9)
		echo "cortex : $D/cortex-etape9-windows.zip"
	fi
	exit 0
fi

case $ARCH in
aarch64)
	K=${KORIN_RUST:-$HOME/.cache/korin-rust}
	TC=${KORIN_TOOLCHAINS:-/opt/toolchains}/aarch64-onyx-elf-14.2/bin/aarch64-onyx-elf-
	PLIB=$ROOT/build/posix/lib
	CPU="-mcpu=cortex-a72"
	OUT=$ROOT/build/rust/tests ;;
x86_64)
	K=${KORIN_RUST:-$HOME/.cache/korin-rust-x86_64}
	TC=${KORIN_TOOLCHAINS:-/opt/toolchains}/x86_64-onyx-elf-14.2/bin/x86_64-onyx-elf-
	PLIB=$ROOT/build/pc/posix/lib
	CPU=""
	OUT=$ROOT/build/pc/rust/tests ;;
*)	echo "ARCH : aarch64 ou x86_64" >&2; exit 1 ;;
esac
T=$ARCH-unknown-korin
T_=$(echo "$T" | tr - _)
[ -f "$K/env.sh" ] || { echo "cortex : pas de chaîne Rust dans $K (ARCH=$ARCH bash tools/rust/build.sh)" >&2; exit 1; }
[ -f "$PLIB/posix.specs" ] || { echo "cortex : $PLIB/posix.specs absent (libposix)" >&2; exit 1; }
. "$K/env.sh"
export CARGO_TARGET_DIR=$W/target-cortex-$ARCH

# Le C de SQLite (libsqlite3-sys, bundled) : gcc de la chaîne avec posix.specs, et la configuration de dbkit
# (tools/dbkit/build.sh) : ni WAL (pas de mémoire partagée entre process), ni mmap, ni extensions chargées.
export CC_$T_="${TC}gcc -specs=$PLIB/posix.specs" AR_$T_=${TC}ar CFLAGS_$T_="$CPU -O2 -fno-stack-protector"
export LIBSQLITE3_FLAGS="-USQLITE_ENABLE_LOAD_EXTENSION -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_OMIT_WAL \
-DSQLITE_MAX_MMAP_SIZE=0 -DSQLITE_DEFAULT_MEMSTATUS=0 -DSQLITE_DQS=0 -DSQLITE_ENABLE_MATH_FUNCTIONS"

# Deux verrous : Cargo.lock (l'hôte : cargo test, Windows) et Cargo.korin.lock (Korin : libc patchée par la chaîne
# Rust de Korin). La construction pour Korin prend le second à la place du premier, puis remet le premier.
[ -f $S/Cargo.korin.lock ] || cp $S/Cargo.lock $S/Cargo.korin.lock
cp $S/Cargo.lock "$W/cortex.host.lock"
cp $S/Cargo.korin.lock $S/Cargo.lock
# l'app (egui-korin et libuikit.a) avec le rendu par le CPU corrigé pour Korin
# (tools/craft/patches/hdrshot-egui-backend-0.2.0.patch), comme tools/claudecode/build.sh ; le correctif sert aux deux
# architectures, pour que Cargo.korin.lock ne change pas de l'une à l'autre
C=hdrshot-egui-backend-0.2.0
P=$ROOT/tools/craft/patches/$C.patch
if [ ! -f "$W/vendor/$C/.korin" ] || [ "$P" -nt "$W/vendor/$C/.korin" ]; then
	mkdir -p "$W/vendor"
	rm -rf "$W/vendor/$C"
	curl -sSfL "https://static.crates.io/crates/hdrshot-egui-backend/$C.crate" | tar xz -C "$W/vendor"
	(cd "$W/vendor/$C" && patch -p1 -s --no-backup-if-mismatch < "$P")
	touch "$W/vendor/$C/.korin"
fi
PATCH="patch.crates-io.hdrshot-egui-backend.path='$W/vendor/$C'"
# (les relais de UIKit : build/pc/gcc par tools/pc/apps.sh ; le Pi : build/gcc/sdroot/gcc par tools/gcc/kits.sh, passé
# à egui-korin par KORIN_KITS ; l'app du Pi va dans build/pi/apps/sdroot, que build.ps1 met sur la carte)
if [ $ARCH = x86_64 ]; then KITS=$ROOT/build/pc/gcc; A=$ROOT/build/pc/apps/sdroot
else KITS=$ROOT/build/gcc/sdroot/gcc; A=$ROOT/build/pi/apps/sdroot; export KORIN_KITS=$KITS; fi
[ -f "$KITS/lib/libuikit.a" ] || { echo "cortex : $KITS/lib/libuikit.a absent (PC : sh tools/pc/apps.sh ; Pi : sh tools/gcc/kits.sh)" >&2; exit 1; }
APP="-p cortex-app --bin cortex-app"
set +e
(cd $S && cargo korin build --release -p cortex-core --example fts5check -p cortex-cli --bin cortex $APP --config "$PATCH")
rc=$?
if [ $rc = 0 ] && [ -n "${CHECK:-}" ]; then
	(cd $S && cargo korin test --release --workspace --exclude cortex-app --no-run --config "$PATCH") 2> "$W/cortex-$ARCH-tests.log"
	rc=$?
fi
set -e
cp $S/Cargo.lock $S/Cargo.korin.lock
cp "$W/cortex.host.lock" $S/Cargo.lock
[ $rc = 0 ] || exit $rc
mkdir -p "$OUT"
"${TC}strip" -o "$OUT/fts5check" "$CARGO_TARGET_DIR/$T/release/examples/fts5check"
"${TC}strip" -o "$OUT/cortex" "$CARGO_TARGET_DIR/$T/release/cortex"
echo "cortex : $OUT/cortex ($(stat -c %s "$OUT/cortex") octets)"
echo "cortex : $OUT/fts5check ($(stat -c %s "$OUT/fts5check") octets)"
{
	# le paquet cortex (tools/pkg/packages-pc.ini ; le Pi : [*apps] de packages.ini), dans $A (le PC :
	# tools/pc/sysroot_apps.sh le met dans l'arbre) : l'app (main, app.txt, icon.rgba, SKILL.md : la compétence
	# korin-memory des agents), /bin/cortex (la commande, le serveur MCP), /etc/cortex/mcp.json (que /bin/claude passe
	# à Claude Code)
	D=$A/apps/cortex.app
	mkdir -p "$D" "$A/bin" "$A/etc/cortex"
	"${TC}strip" -o "$D/main" "$CARGO_TARGET_DIR/$T/release/cortex-app"
	cp $S/app.txt $S/SKILL.md "$D/"
	cp "$OUT/cortex" "$A/bin/cortex"
	cp $S/mcp.json "$A/etc/cortex/mcp.json"
	python3 -E -P tools/cortex/icon.py "$W/cortex-icon.png" && python3 -E -P tools/craft/icon_rgba.py "$W/cortex-icon.png" "$D/icon.rgba"
	echo "cortex : $D/main ($(stat -c %s "$D/main") octets)"
}
if [ -n "${CHECK:-}" ]; then
	tests_of "$W/cortex-$ARCH-tests.log" | while read -r name exe; do
		"${TC}strip" -o "$OUT/cortex-$name" "$exe"
		echo "cortex : $OUT/cortex-$name"
	done
fi
