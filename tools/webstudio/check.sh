#!/bin/sh
# Le banc du moteur de WebStudio (src/apps/webstudio, ce qui ne touche pas UIKit), sur la machine de travail, avec les
# controles d'adresses et de comportements indefinis :
#     sh tools/webstudio/check.sh
# Il se sert d'un serveur FTP d'essai (tools/webstudio/ftpd.py, Python seul) pour l'envoi et la comparaison,
# de git, et de SQLite (EXTRA=... si elle n'est pas dans src/extra).
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
S=$ROOT/src/apps/webstudio
O=${OUT:-$ROOT/build/webstudio-check}
SQLITE=${EXTRA:-$ROOT/src/extra}/sqlite-3.50.4
[ -f "$SQLITE/sqlite3.c" ] || { echo "SQLite absent : EXTRA=<dossier de sqlite-3.50.4> (src/extra/README.md)" >&2; exit 1; }
mkdir -p "$O"
F="-std=gnu++20 -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-omit-frame-pointer -I$S -I$ROOT/src/lib/dbkit"
F="$F -DGIT='\"/usr/bin/git\"' -DASKPASS='\"/bin/false\"'"
{
	echo "all: $O/sqlite3.o $O/dbkit.o"
	echo "$O/sqlite3.o: $SQLITE/sqlite3.c"
	echo "	gcc -O1 -w -DSQLITE_DQS=0 -DSQLITE_DEFAULT_FOREIGN_KEYS=1 -DSQLITE_ENABLE_COLUMN_METADATA -DSQLITE_OMIT_WAL -DSQLITE_OMIT_LOAD_EXTENSION -c \$< -o \$@"
	echo "$O/dbkit.o: $ROOT/src/lib/dbkit/dbkit.c"
	echo "	gcc -g -O1 -w -I$SQLITE -I$ROOT/src/lib/dbkit -c \$< -o \$@"
	for f in base lex markup code site check complete net ftp sync report repo starter data test test2 test3; do
		src=$S/$f.cpp
		case $f in test*) src=$ROOT/tools/webstudio/$f.cpp ;; esac
		echo "all: $O/$f.o"
		echo "$O/$f.o: $src"
		echo "	g++ $F -MMD -c $src -o \$@"
		echo "-include $O/$f.d"
	done
} > "$O/make.mk"
make -s -j"$(nproc)" -f "$O/make.mk"
g++ $F "$O"/*.o -lssl -lcrypto -lpthread -o "$O/test"
rm -rf "$O/work"
mkdir -p "$O/work"
ROOT=$ROOT "$O/test" "$O/work" "$@"
