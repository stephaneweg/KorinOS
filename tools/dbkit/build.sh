#!/bin/sh
# DBKit (docs/etude/BASE-DE-DONNEES.md §2, src/lib/dbkit) : la bibliothèque statique des bases de données des
# programmes POSIX de Korin (libposix), le pilote SQLite (src/extra/sqlite-3.50.4) dedans, l'interpréteur sqlite3
# et l'essai dbtest. Dans WSL, depuis la racine du dépôt, après la libposix de la machine (tools/posix/build.sh) :
#
#   sh tools/dbkit/build.sh                 Korin PC (x86-64) : build/pc/dbkit
#   ARCH=aarch64 sh tools/dbkit/build.sh    le Pi : build/dbkit (pas encore essayé)
#
# Sorties : lib/libdbkit.a, include/dbkit.h (aussi copiés dans le sysroot de libposix, pour que les apps les
# lient : -ldbkit), bin/sqlite3, bin/dbtest. Rien n'est commité.
#
# SQLite est compilé avec les réglages de Korin (§2.2, §3.3) : threads, clés étrangères par défaut, guillemets
# doubles = noms, origine des colonnes, FTS5, fonctions mathématiques ; SANS WAL ni fichiers projetés en mémoire
# (le partage des pages d'un fichier entre process n'est pas prouvé sous Korin) ni extensions chargées. Ses verrous
# sont ceux de POSIX, que libposix passe à vfs (V_LOCK, étape 0).
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
ARCH=${ARCH:-x86_64}
EXTRA=${EXTRA:-$(echo "${ROOT%%/.claude/worktrees/*}")/src/extra}
SQLITE=$EXTRA/sqlite-3.50.4
SRC=$ROOT/src/lib/dbkit
if [ "$ARCH" = x86_64 ]; then
	TC=${TC:-${KORIN_TOOLCHAINS:-/opt/toolchains}/x86_64-onyx-elf-14.2/bin/x86_64-onyx-elf-}
	SYSROOT=${SYSROOT:-$ROOT/build/pc/posix}
	OUT=${OUT:-$ROOT/build/pc/dbkit}
	MCPU=""
else
	TC=${TC:-${KORIN_TOOLCHAINS:-/opt/toolchains}/aarch64-onyx-elf-14.2/bin/aarch64-onyx-elf-}
	SYSROOT=${SYSROOT:-$ROOT/build/posix}
	OUT=${OUT:-$ROOT/build/dbkit}
	MCPU="-mcpu=cortex-a72"
fi
SPECS=$SYSROOT/lib/posix.specs
[ -f "$SPECS" ] || { echo "dbkit : libposix absente ($SPECS) : ARCH=$ARCH sh tools/posix/build.sh" >&2; exit 1; }
[ -f "$SQLITE/sqlite3.c" ] || { echo "dbkit : $SQLITE absent (src/extra/README.md)" >&2; exit 1; }
CC="${TC}gcc -specs=$SPECS"
mkdir -p "$OUT/obj" "$OUT/lib" "$OUT/include" "$OUT/bin"

SQLDEF="-DSQLITE_THREADSAFE=1 -DSQLITE_DEFAULT_FOREIGN_KEYS=1 -DSQLITE_DQS=0 -DSQLITE_ENABLE_COLUMN_METADATA \
 -DSQLITE_ENABLE_FTS5 -DSQLITE_ENABLE_MATH_FUNCTIONS -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_OMIT_WAL \
 -DSQLITE_MAX_MMAP_SIZE=0 -DSQLITE_DEFAULT_MEMSTATUS=0 -DHAVE_USLEEP=1"
CF="$MCPU -O2 -g0 -fno-stack-protector -ffunction-sections -fdata-sections"

$CC $CF $SQLDEF -w -c "$SQLITE/sqlite3.c" -o "$OUT/obj/sqlite3.o"
$CC $CF -Wall -Wextra -Werror -I"$SQLITE" -I"$SRC" -c "$SRC/dbkit.c" -o "$OUT/obj/dbkit.o"
rm -f "$OUT/lib/libdbkit.a"
${TC}ar rcs "$OUT/lib/libdbkit.a" "$OUT/obj/dbkit.o" "$OUT/obj/sqlite3.o"
cp "$SRC/dbkit.h" "$OUT/include/"
cp "$OUT/lib/libdbkit.a" "$SYSROOT/lib/"
cp "$SRC/dbkit.h" "$SYSROOT/include/"

# l'interpréteur sqlite3 (shell.c de SQLite), lié au même SQLite ; sans readline ni system()
$CC $CF $SQLDEF -w -I"$SQLITE" -DSQLITE_NOHAVE_SYSTEM -c "$SQLITE/shell.c" -o "$OUT/obj/shell.o"
$CC $CF -Wl,--gc-sections "$OUT/obj/shell.o" "$OUT/obj/sqlite3.o" -o "$OUT/bin/sqlite3" -lm
# l'essai
$CC $CF -Wall -Wextra -I"$SRC" "$SRC/test/dbtest.c" -o "$OUT/bin/dbtest" -L"$OUT/lib" -ldbkit -lm
${TC}strip "$OUT/bin/sqlite3" "$OUT/bin/dbtest"
ls -l "$OUT/lib/libdbkit.a" "$OUT/bin/sqlite3" "$OUT/bin/dbtest" | awk '{print $5, $NF}'
