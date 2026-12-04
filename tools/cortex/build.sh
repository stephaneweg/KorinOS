#!/bin/bash
# build.sh -- Cortex, le second cerveau des agents (src/apps/cortex ; docs/etude/SECOND-CERVEAU.md,
# docs/DESIGN-CORTEX.md). Étape 0 : cortex-core (l'index SQLite FTS5) et son essai fts5check, pour Korin et pour
# Windows. Dans WSL ou le cloud, depuis la racine, après tools/rust/build.sh pour l'architecture voulue :
#     ARCH=x86_64 bash tools/cortex/build.sh   -> build/pc/rust/tests/fts5check (le PC, testimage.py --pc)
#     bash tools/cortex/build.sh               -> build/rust/tests/fts5check    (le Pi, ARCH=aarch64 par défaut)
#     TEST=1 ...                                  d'abord cargo test sur la machine de construction
#     WIN=1 bash tools/cortex/build.sh         -> build/windows/cortex/fts5check.exe (x86_64-pc-windows-gnu,
#                                                 mingw-w64 ; seulement Windows, rien pour Korin)
# Essai sous QEMU (PC) : un exécutable de HOME:/ est refusé sur le disque d'essai (« sh: erreur 1 ») ; mettre
# fts5check dans build/pc/sysroot/bin (sous le verrou build/pc.lock) le temps de faire l'image, puis l'enlever :
#     python -I tools/rust/testimage.py --pc
#     python -I tools/rust/testimage.py --pc-run "cd HOME:/rust && fts5check ." "fts5check /tmp"
# Les dossiers target sont hors du dépôt : ~/korin-craft/target-cortex* (KORIN_CRAFT).
set -e
cd "$(dirname "$0")/../.."
ROOT=$(pwd)
W=${KORIN_CRAFT:-$HOME/korin-craft}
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
	(cd $S && CARGO_TARGET_DIR=$W/target-cortex-win \
		CC_x86_64_pc_windows_gnu=x86_64-w64-mingw32-gcc AR_x86_64_pc_windows_gnu=x86_64-w64-mingw32-ar \
		CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER=x86_64-w64-mingw32-gcc \
		cargo build --release --target x86_64-pc-windows-gnu --example fts5check)
	D=$ROOT/build/windows/cortex
	mkdir -p "$D"
	cp "$W/target-cortex-win/x86_64-pc-windows-gnu/release/examples/fts5check.exe" "$D/"
	echo "cortex : $D/fts5check.exe ($(stat -c %s "$D/fts5check.exe") octets)"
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
set +e
(cd $S && cargo korin build --release -p cortex-core --example fts5check)
rc=$?
set -e
cp $S/Cargo.lock $S/Cargo.korin.lock
cp "$W/cortex.host.lock" $S/Cargo.lock
[ $rc = 0 ] || exit $rc
mkdir -p "$OUT"
"${TC}strip" -o "$OUT/fts5check" "$CARGO_TARGET_DIR/$T/release/examples/fts5check"
echo "cortex : $OUT/fts5check ($(stat -c %s "$OUT/fts5check") octets)"
