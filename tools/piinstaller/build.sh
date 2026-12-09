#!/bin/bash
# build.sh -- l'installateur de Korin OS pour Windows, la carte du Raspberry Pi ou la clé USB du PC
# (src/windows/piinstaller ; docs/etude/INSTALLATEUR-PI.md). Dans WSL ou le cloud, depuis la racine du dépôt :
#     bash tools/piinstaller/build.sh        -> build/windows/piinstaller/KorinInstaller-<version>-windows.zip
#                                               (KorinInstaller.exe, korin-pi-card.exe, LISEZMOI.txt)
#     LINUX=1 bash tools/piinstaller/build.sh -> aussi korin-pi-card pour Linux (les essais : une image de carte,
#                                               puis QEMU raspi4b ; voir le document)
# Il faut mingw-w64 (apt-get install gcc-mingw-w64-x86-64) et la cible Rust x86_64-pc-windows-gnu. Le dossier target est
# hors du dépôt (~/korin-piinst-target, KORIN_PIINST_TARGET).
set -e
cd "$(dirname "$0")/../.."
ROOT=$(pwd)
S=src/windows/piinstaller
T=${KORIN_PIINST_TARGET:-$HOME/korin-piinst-target}
command -v x86_64-w64-mingw32-gcc >/dev/null ||
	{ echo "piinstaller : x86_64-w64-mingw32-gcc absent (apt-get install gcc-mingw-w64-x86-64)" >&2; exit 1; }
rustup target list --installed | grep -qx x86_64-pc-windows-gnu || rustup target add x86_64-pc-windows-gnu
VER=$(sed -n 's/^version = "\(.*\)"/\1/p' $S/Cargo.toml | head -n 1)
(cd $S && CARGO_TARGET_DIR=$T cargo test --release --lib --quiet)
(cd $S && CARGO_TARGET_DIR=$T cargo build --release --target x86_64-pc-windows-gnu --bin korin-pi-card &&
	CARGO_TARGET_DIR=$T cargo build --release --target x86_64-pc-windows-gnu --features gui --bin KorinInstaller)
if [ -n "${LINUX:-}" ]; then
	(cd $S && CARGO_TARGET_DIR=$T cargo build --release --bin korin-pi-card)
	mkdir -p build/pi/tools-host
	cp "$T/release/korin-pi-card" build/pi/tools-host/
fi
D=build/windows/piinstaller
rm -rf "$D/pkg"
mkdir -p "$D/pkg"
cp "$T/x86_64-pc-windows-gnu/release/KorinInstaller.exe" "$T/x86_64-pc-windows-gnu/release/korin-pi-card.exe" "$D/pkg/"
sed 's/$/\r/' $S/windows/LISEZMOI.txt > "$D/pkg/LISEZMOI.txt"
Z=$ROOT/$D/KorinInstaller-$VER-windows.zip
rm -f "$Z"
(cd "$D/pkg" && python3 -I -c "import sys, zipfile; z = zipfile.ZipFile(sys.argv[1], 'w', zipfile.ZIP_DEFLATED, compresslevel = 9); [z.write(f) for f in sys.argv[2:]]; z.close()" "$Z" KorinInstaller.exe korin-pi-card.exe LISEZMOI.txt)
ls -l "$Z"
