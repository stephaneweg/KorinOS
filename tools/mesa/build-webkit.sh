#!/bin/sh
# build-webkit : le WebKit de Jet, avec WebGL, dans sa propre copie et son propre dossier (~/armpi-mesa) : la copie
# de tools/webkit (~/armpi-webkit-build/webkit) et sa construction restent pour wk2test, wctest et Koton.
#     sh tools/mesa/build-webkit.sh           (apres build-angle.sh et build-armgl.sh)
# Korin PC (docs/etude/PC-PILOTES.md, "Jet pour le PC") : ARCH=x86_64 sh tools/mesa/build-webkit.sh, apres
# ARCH=x86_64 sh tools/webkit/build-deps.sh et tools/mesa/build-iris.sh (GlKit du PC) : la copie et l'arbre dans
# ~/korin-webkit-x86_64 (webkit-gl, webcore), avec le JIT de JSC (de base, DFG, FTL). Le Pi aussi (09/12/2026).
set -eu
. "$(dirname "$0")/env.sh"
M=$ARMPI_ROOT/tools/mesa
BASE=$HOME/armpi-webkit-build/webkit
W=$A/src/webkit
WKOUT=$OUT/webcore
JITFLAGS=
if [ "${ARCH:-aarch64}" = x86_64 ]; then
	K=${WK_OUT:-$HOME/korin-webkit-x86_64}
	# (WK_BASE, WK_GL, WK_BUILD : une copie et une construction à part, pour un essai qui ne touche pas
	# celles de Jet ; par exemple EME, docs/etude/WIDEVINE.md)
	BASE=${WK_BASE:-$K/webkit}
	W=${WK_GL:-$K/webkit-gl}
	WKOUT=${WK_BUILD:-$K/webcore}
	[ -f "$BASE/Source/cmake/OptionsOnyx.cmake" ] || ARCH=x86_64 sh "$ARMPI_ROOT/tools/webkit/fetch.sh"
	# (le JIT de WebAssembly aussi depuis le 14/11 : BBQ et OMG ; hCaptcha, sa preuve de travail en WebAssembly)
	JITFLAGS="-DENABLE_JIT=ON -DENABLE_DFG_JIT=ON -DENABLE_FTL_JIT=ON -DENABLE_C_LOOP=OFF -DENABLE_WEBASSEMBLY_BBQJIT=ON -DENABLE_WEBASSEMBLY_OMGJIT=ON"
	# (EME depuis le 20/11, correctifs 0008 et 0009 : Clear Key, Widevine par cdmhost, docs/etude/WIDEVINE.md ; dit
	# ici aussi, car un arbre configuré avant garde ENABLE_ENCRYPTED_MEDIA=OFF dans son cache malgré OptionsOnyx.cmake)
	JITFLAGS="$JITFLAGS -DENABLE_ENCRYPTED_MEDIA=ON"
	# (WOFF2 depuis le 27/11, correctif 0019 : de meme, un arbre configure avant garde USE_WOFF2=OFF dans son cache)
	JITFLAGS="$JITFLAGS -DUSE_WOFF2=ON"
else
	# (le Pi : le JIT de JSC aussi depuis le 09/12/2026, tous les étages, comme le PC ; OptionsOnyx.cmake les coupait
	# (Onyx : pas de mémoire exécutable) ; le noyau C du Pi accepte une page inscriptible et exécutable (W^X en journal)
	# et laisse EL0 vider le cache d'instructions (SCTLR.UCI) ; dit ici car un arbre configuré garde ses options)
	JITFLAGS="-DENABLE_JIT=ON -DENABLE_DFG_JIT=ON -DENABLE_FTL_JIT=ON -DENABLE_C_LOOP=OFF -DENABLE_WEBASSEMBLY_BBQJIT=ON -DENABLE_WEBASSEMBLY_OMGJIT=ON"
fi
if [ ! -f "$W/Source/cmake/OptionsOnyx.cmake" ]; then
	mkdir -p "$W"
	(cd "$BASE" && tar cf - .) | (cd "$W" && tar xf -)
fi
mkdir -p "$W/Source/ThirdParty"
[ -d "$W/Source/ThirdParty/ANGLE/src" ] || cp -a "$A/src/angle-wk/Source/ThirdParty/ANGLE" "$W/Source/ThirdParty/ANGLE"
cp "$M/webkit/PlatformOnyx-ANGLE.cmake" "$W/Source/ThirdParty/ANGLE/PlatformOnyx.cmake"
cmp -s "$M/webkit/GraphicsContextGLOnyx.cpp" "$W/Source/WebCore/platform/graphics/onyx/GraphicsContextGLOnyx.cpp" ||
	cp "$M/webkit/GraphicsContextGLOnyx.cpp" "$W/Source/WebCore/platform/graphics/onyx/"
python3 -I "$M/webkit/enable-webgl.py" "$W"
WEBKIT_DIR="$W" BUILD="$WKOUT" TARGET=${TARGET:-WebKit} KEEP_GOING=1 JOBS=${JOBS:-12} CMAKE_EXTRA="$JITFLAGS ${CMAKE_EXTRA:-}" \
	sh "$ARMPI_ROOT/tools/webkit/build-webcore.sh"
