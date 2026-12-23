#!/bin/sh
# Le banc du moteur de WebStudio (src/apps/webstudio, ce qui ne touche pas UIKit), sur la machine de travail, avec les
# controles d'adresses et de comportements indefinis :
#     sh tools/webstudio/check.sh
# Il se sert d'un serveur FTP d'essai (tools/webstudio/ftpd.py, Python seul) pour l'envoi et la comparaison.
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
S=$ROOT/src/apps/webstudio
O=${OUT:-$ROOT/build/webstudio-check}
mkdir -p "$O"
F="-std=gnu++20 -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-omit-frame-pointer -I$S"
{
	echo 'all:'
	for f in base lex markup code site check complete $( [ -f "$S/net.cpp" ] && echo net ftp sync report ) test test2; do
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
