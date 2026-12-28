#!/bin/sh
# ftlibs.sh -- zlib, libpng et FreeType pour les apps du PC qui les lient (Nova Colonies), contre libposix, en x86-64
# de base : build/pc/ftlibs/{include,lib}. Les ports de tools/webkit visent le processeur de Jet et demandent son
# sysroot ; ici, sans brotli (pas de WOFF 2) ni image PNG dans les polices.
#   sh tools/pc/ftlibs.sh        sources : src/extra, sinon le dépôt d'Onyx (build/onyx, tools/extra/fetch.sh)
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
P=$ROOT/build/pc/ftlibs
TC=${KORIN_TOOLCHAINS:-/opt/toolchains}/x86_64-onyx-elf-14.2/bin/x86_64-onyx-elf-
[ -x "${TC}gcc" ] || TC=x86_64-onyx-elf-
SPECS=${POSIX_SPECS:-$ROOT/build/pc/posix/lib/posix.specs}
[ -f "$SPECS" ] || SPECS=$(find "$ROOT/build" -path '*x86_64*' -name posix.specs | head -1)
E=$ROOT/src/extra
O=$ROOT/build/onyx
if [ ! -d "$E/freetype-2.14.3" ] || [ ! -d "$E/libpng-1.6.44" ] || [ ! -d "$E/zlib-1.3.1" ]; then
	E=$O/third_party
	[ -d "$E/freetype-2.14.3" ] && [ -d "$E/libpng-1.6.44" ] && [ -d "$E/zlib-1.3.1" ] ||
		git -C "$O" sparse-checkout add third_party/freetype-2.14.3 third_party/libpng-1.6.44 third_party/zlib-1.3.1
fi
mkdir -p "$P/obj" "$P/lib" "$P/include"
rm -f "$P"/obj/*.o "$P"/lib/*.a
F="-specs=$SPECS -O2 -g0 -w -ffunction-sections -fdata-sections -DHAVE_UNISTD_H"
Z=$E/zlib-1.3.1
G=$E/libpng-1.6.44
T=$E/freetype-2.14.3
cp "$Z/zlib.h" "$Z/zconf.h" "$G/png.h" "$G/pngconf.h" "$P/include/"
if [ -f "$G/pnglibconf.h" ]; then cp "$G/pnglibconf.h" "$P/include/"; else cp "$G/scripts/pnglibconf.h.prebuilt" "$P/include/pnglibconf.h"; fi
rm -rf "$P/include/freetype2"
mkdir -p "$P/include/freetype2"
cp -r "$T/include/ft2build.h" "$T/include/freetype" "$P/include/freetype2/"
{
	for f in adler32 compress crc32 deflate gzclose gzlib gzread gzwrite infback inffast inflate inftrees trees uncompr zutil; do echo "z_$f $Z/$f.c"; done
	for f in png pngerror pngget pngmem pngpread pngread pngrio pngrtran pngrutil pngset pngtrans pngwio pngwrite pngwtran pngwutil; do echo "png_$f $G/$f.c"; done
	for f in base/ftsystem base/ftinit base/ftdebug base/ftbase base/ftbbox base/ftbitmap base/ftglyph base/ftmm base/ftstroke \
		base/ftsynth autofit/autofit truetype/truetype cff/cff sfnt/sfnt psaux/psaux psnames/psnames pshinter/pshinter \
		smooth/smooth raster/raster svg/svg gzip/ftgzip; do echo "ft_$(basename $f) $T/src/$f.c"; done
} | xargs -P "$(nproc)" -L 1 sh -c '"$0"gcc '"$F -DPNG_INTEL_SSE_OPT=0 -DFT2_BUILD_LIBRARY '-DFT_CONFIG_MODULES_H=<onyx_ftmodule.h>' -DFT_CONFIG_OPTION_SYSTEM_ZLIB -I$P/include -I$T/include -I$ROOT/tools/webkit/ports/freetype"' -c "$2" -o '"$P/obj"'/"$1".o' "$TC"
"${TC}ar" rcs "$P/lib/libz.a" "$P"/obj/z_*.o
"${TC}ar" rcs "$P/lib/libpng16.a" "$P"/obj/png_*.o
"${TC}ar" rcs "$P/lib/libfreetype.a" "$P"/obj/ft_*.o
ls -l "$P/lib" | awk 'NR > 1 { print "ftlibs : " $5 "  " $NF }'
