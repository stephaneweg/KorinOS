#!/bin/sh
# mkpatch.sh : les retouches de Korin à QEMU (tools/qemu/korin.patch, docs/QEMU.md). La source est tenue sous git
# (commit « pristine » à la première fois) :
#   sh tools/qemu/mkpatch.sh save     git diff de la source -> tools/qemu/korin.patch
#   sh tools/qemu/mkpatch.sh apply    applique la retouche si la source ne l'a pas encore
# Les fichiers propres à Korin (ui/korin.c, ui/korin-uikit.[ch], audio/korinaudio.c) ne sont pas dans la retouche :
# build.sh les recopie de tools/qemu/ui et tools/qemu/audio.
set -e
. "$(dirname "$0")/env.sh"
S=$SRC/qemu-$QEMU_VER
P=$QM/korin.patch
OWN="ui/korin.c ui/korin-uikit.c ui/korin-uikit.h audio/korinaudio.c"
EXCL=""
for f in $OWN; do EXCL="$EXCL :!$f"; done
cd "$S"
if [ ! -d .git ]; then
	git init -q && git add -A && git -c user.name=korin -c user.email=korin@localhost commit -qm pristine
fi
case $1 in
save)
	git add -A -- . $EXCL
	git diff --cached HEAD > "$P.tmp"
	git reset -q
	mv "$P.tmp" "$P"
	echo "$P : $(grep -c '^diff --git' "$P") fichiers" ;;
apply)
	[ -f "$P" ] || exit 0
	if git diff --quiet HEAD -- . $EXCL && [ -z "$(git ls-files -o --exclude-standard -- . $EXCL)" ]; then
		git apply "$P" && echo "QEMU : korin.patch appliquée"
	fi ;;
*)
	echo "mkpatch.sh save | apply" >&2
	exit 1 ;;
esac
