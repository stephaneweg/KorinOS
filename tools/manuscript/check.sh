#!/bin/sh
# check.sh -- le banc de Manuscrit sur le PC de construction (sans UIKit) : modele, dossier, import .md/.txt, outils et
# conversation du copilote (contre fake_claude.py). A lancer depuis la racine du depot : sh tools/manuscript/check.sh
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
A=$ROOT/src/apps/manuscript
L=$ROOT/src/lib/copilot
chmod +x "$ROOT/tools/manuscript/fake_claude.py"
O=$ROOT/build/manuscript-check		# (les objets restent : seul ce qui a change est recompile)
mkdir -p "$O"
{
	echo 'F=-std=c++20 -DGIT=\"/usr/bin/git\" -DASKPASS=\"'"$O/check"'\" -g -O0 -MMD -Wall -Wextra -Wno-class-memaccess -fsanitize=address,undefined'" -I$A -I$L -I$ROOT/src/apps/koton"
	echo "$O/check: $O/check.o $O/novel.o $O/import.o $O/origin.o $O/md.o $O/page.o $O/tools.o $O/interview.o $O/git.o $O/claude.o"
	printf '\tg++ $(F) -o $@ $^ -lpthread\n'
	for f in "$ROOT/tools/manuscript/check.cpp" "$A/novel.cpp" "$A/import.cpp" "$A/origin.cpp" "$A/md.cpp" "$A/page.cpp" "$A/tools.cpp" "$A/interview.cpp" "$A/git.cpp" "$L/claude.cpp"; do
		printf '%s/%s.o: %s\n\tg++ $(F) -c -o $@ $<\n' "$O" "$(basename "$f" .cpp)" "$f"
	done
	echo "-include $O/*.d"
} > "$O/make.mk"
make -s -j8 -f "$O/make.mk"
mkdir "$T/w"
CLAUDECODE_CLI=$ROOT/tools/manuscript/fake_claude.py "$O/check" "$T/w"
