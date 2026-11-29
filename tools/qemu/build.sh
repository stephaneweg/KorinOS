#!/bin/sh
# build.sh : QEMU 10.2.1 pour Korin PC (x86-64), en construction croisée par x86_64-onyx-elf-14.2 sur la libposix du
# PC (docs/QEMU.md) : qemu-system-x86_64 (TCG) et qemu-img, statiques, dans ~/korin-qemu/out-x86_64/install.
#
#   sh tools/qemu/deps.sh                 (d'abord : glib, pixman, libslirp, zlib…)
#   sh tools/qemu/build.sh                (configure si besoin, puis ninja ; STEP=configure : configure seul)
#   NVMM_DIR=/chemin sh tools/qemu/build.sh
#       l'accélérateur nvmm (target/i386/nvmm) avec la libnvmm de Korin : NVMM_DIR/include/nvmm.h et
#       NVMM_DIR/lib/libnvmm.a ; korin.patch accepte nvmm sur Korin (meson.build), --enable-nvmm le demande.
#       Sans NVMM_DIR : --disable-nvmm, TCG seul.
#
# Ce qui est construit : -accel tcg, les machines x86 (q35, pc), -display korin (fenêtre d'UIKit, ui/korin.c),
# -audiodev korin (AudioKit, audio/korinaudio.c), -netdev user (libslirp), -vnc, le QMP (TCP), les disques
# (qcow2, raw…) et qemu-img. Rien de ce qui ne sert pas sous Korin : --without-default-features (ni gtk, ni sdl, ni
# opengl, ni spice, ni vhost, ni kvm, ni linux-aio, ni io_uring, ni seccomp, ni gio, ni curses, ni TLS…), ni Rust,
# ni greffons, ni modules (tout est lié dans l'exécutable).
set -eu
. "$(dirname "$0")/env.sh"
S=$SRC/qemu-$QEMU_VER
B=$OUT/build
I=$OUT/install
STEP=${STEP:-all}
[ -f "$SPECS" ] || { echo "build.sh : pas de libposix du PC ($SPECS) : ARCH=x86_64 sh tools/posix/build.sh" >&2; exit 1; }
[ -f "$DEPS/lib/libglib-2.0.a" ] && [ -f "$DEPS/lib/libslirp.a" ] && [ -f "$DEPS/lib/libpixman-1.a" ] ||
	{ echo "build.sh : d'abord sh tools/qemu/deps.sh" >&2; exit 1; }

# ---- la source : extraite une fois, tenue sous git (mkpatch.sh), retouchée ----
if [ ! -f "$S/configure" ]; then
	fetch "$QEMU_TAR" "$QEMU_URL" "$QEMU_SHA"
	tar xJf "$DL/$QEMU_TAR" --no-same-owner -C "$SRC"
fi
sh "$QM/mkpatch.sh" apply
for f in korin.c korin-uikit.c korin-uikit.h; do
	cmp -s "$QM/ui/$f" "$S/ui/$f" || cp "$QM/ui/$f" "$S/ui/$f"
done
cmp -s "$QM/audio/korinaudio.c" "$S/audio/korinaudio.c" || cp "$QM/audio/korinaudio.c" "$S/audio/korinaudio.c"

# ---- UIKit et AudioKit depuis le C : relais et en-têtes (comme tools/pc/apps.sh, tools/kits/abi2c.py) ----
KI=$OUT/kits
mkdir -p "$KI/include" "$KI/lib" "$KI/obj"
kit () { # nom, puis les .inc des constantes
	n=$1
	shift
	python3 -I "$ROOT/tools/kits/abi2c.py" "$ROOT/src/kits/$n/$n.abi" "$KI/obj" --arch x86_64 --const "$@" >/dev/null
	${TC}gcc -c "$KI/obj/${n}_abi.S" -o "$KI/obj/${n}_abi.o"
	${TC}gcc -O2 -g0 -specs="$SPECS" -c "$KI/obj/${n}_abi_open.c" -o "$KI/obj/${n}_abi_open.o"
	rm -f "$KI/lib/lib$n.a"
	${TC}ar rcs "$KI/lib/lib$n.a" "$KI/obj/${n}_abi.o" "$KI/obj/${n}_abi_open.o"
	cp "$KI/obj/${n}_abi.h" "$KI/include/"
}
kit uikit "$ROOT/src/inc/armpi.inc" "$ROOT/src/inc/ws_ext.inc" "$ROOT/src/kits/uikit/uikit.inc"
kit audiokit "$ROOT/src/kits/audiokit/audiokit.inc"
cp "$ROOT/src/kits/uikit/include/uikit.h" "$KI/include/"

# ---- les compilateurs : la chaîne et la spec de libposix (configure et meson les essaient tels quels) ----
mkdir -p "$OUT/bin"
for c in gcc g++; do
	printf '#!/bin/sh\nexec %s%s -specs=%s "$@"\n' "$TC" "$c" "$SPECS" > "$OUT/bin/korin-$c"
	chmod +x "$OUT/bin/korin-$c"
done

# l'accélérateur nvmm : seulement avec NVMM_DIR ; ses dossiers à part (build-nvmm, install-nvmm), la construction
# TCG seul reste telle quelle. korin.patch accepte nvmm sur Korin (meson.build : host_os in ['netbsd', 'korin'],
# cc.find_library('nvmm') trouve lib/libnvmm.a par le -L de --extra-ldflags).
NVMM="--disable-nvmm"
NVMM_CF="" NVMM_LF=""
if [ -n "${NVMM_DIR:-}" ]; then
	[ -f "$NVMM_DIR/include/nvmm.h" ] && [ -f "$NVMM_DIR/lib/libnvmm.a" ] ||
		{ echo "build.sh : NVMM_DIR=$NVMM_DIR sans include/nvmm.h ou lib/libnvmm.a" >&2; exit 1; }
	NVMM="--enable-nvmm"
	NVMM_CF="-I$NVMM_DIR/include"
	NVMM_LF="-L$NVMM_DIR/lib"
	B=$OUT/build-nvmm
	I=$OUT/install-nvmm
fi

if [ ! -f "$B/build.ninja" ] || [ "$STEP" = configure ] || [ "${RECONFIGURE:-0}" = 1 ]; then
	rm -rf "$B"
	mkdir -p "$B"
	( cd "$B" && PATH=$TOOL/bin:$PATH PKG_CONFIG=pkg-config PKG_CONFIG_LIBDIR=$DEPS/lib/pkgconfig PKG_CONFIG_PATH= \
	  "$S/configure" --cross-prefix=x86_64-onyx-elf- --cc="$OUT/bin/korin-gcc" --cxx="$OUT/bin/korin-g++" \
		--host-cc=cc --prefix=/apps/qemu --datadir=share --bindir=bin --static --disable-pie \
		--target-list=x86_64-softmmu --without-default-features \
		--enable-tcg --enable-tools --enable-system --enable-pixman --enable-slirp --enable-vnc \
		--audio-drv-list=korin $NVMM --disable-fdt --disable-download --disable-rust --disable-plugins \
		--disable-docs --disable-werror \
		--disable-debug-info --disable-qom-cast-debug \
		--extra-cflags="-I$DEPS/include -I$KI/include $NVMM_CF" \
		--extra-ldflags="-L$DEPS/lib -L$KI/lib $NVMM_LF" >"$OUT/configure.log" 2>&1 ) ||
		{ tail -40 "$OUT/configure.log"; exit 1; }
	grep -n "Audio drivers\|slirp\|VNC support\|pixman\|TCG support\|coroutine backend\|NVMM" "$OUT/configure.log" | head -20
fi
[ "$STEP" = configure ] && exit 0

PATH=$TOOL/bin:$PATH ninja -C "$B" -j"$JOBS" qemu-system-x86_64 qemu-img >"$OUT/build.log" 2>&1 ||
	{ grep -B3 -A15 "error:\|undefined reference" "$OUT/build.log" | head -120; grep -v "^\[" "$OUT/build.log" | tail -5 | cut -c1-300; exit 1; }
rm -rf "$I"
mkdir -p "$I/bin"
cp "$B/qemu-system-x86_64" "$B/qemu-img" "$I/bin/"
ls -l "$I/bin"
echo "build.sh : $I/bin (stage.sh pour le sysroot)"
