#!/bin/sh
# Banc d'essai de la pile Bluetooth (hôte, simulateur, chargeur Intel) sur Linux (WSL), avec ASan et UBSan.
# Usage : sh tools/bt/test.sh   (depuis la racine du dépôt)
set -e
cd "$(dirname "$0")/../.."
OUT=${BT_TEST_OUT:-/tmp/korin-bt-test}
mkdir -p "$OUT"
CFLAGS="-std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc/svc/btd"
for t in tools/bt/test_*.c; do
	n=$(basename "$t" .c)
	case $n in
	test_bthost) src="src/svc/btd/bthost.c src/svc/btd/btsim.c" ;;
	test_btintel) src="src/svc/btd/btintel.c" ;;
	*) src="" ;;
	esac
	gcc $CFLAGS -o "$OUT/$n" "$t" $src
	"$OUT/$n"
done
