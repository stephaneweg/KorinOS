# env.sh : versions et dossiers du port de QEMU sur Korin PC (docs/QEMU.md). Tout se construit sous Linux (WSL ou
# une machine du cloud), hors du dépôt, sous ~/korin-qemu. Inclus par deps.sh, build.sh, stage.sh.
#
#   KORIN_QEMU (défaut ~/korin-qemu)    le dossier de travail
#   QEMU_SRC_DIR                         où trouver les archives (défaut ~/.cache/korin-src/qemu, sinon $K/dl)
#   JOBS (défaut : nproc)
QEMU_VER=10.2.1
GLIB_VER=2.84.4
PIXMAN_VER=0.46.4
SLIRP_VER=4.9.1
FFI_VER=3.8.0
PCRE2_VER=10.46
ZLIB_VER=1.3.1
MESON_VER=1.9.0			# (la roue livrée avec QEMU, python/wheels : pas de téléchargement)

# les archives et leur SHA-256 (sources officielles : download.qemu.org, download.gnome.org,
# cairographics.org, gitlab.freedesktop.org/slirp, github.com/libffi, et celles de Debian pour PCRE2 et zlib,
# déjà prises par tools/rg et tools/git)
QEMU_TAR=qemu-$QEMU_VER.tar.xz
QEMU_URL=https://download.qemu.org/$QEMU_TAR
QEMU_SHA=a3717477d8e2c84d630bfffbc20f6cd3293eb45aa1e6dac6d0cc27689991c9e1
GLIB_TAR=glib-$GLIB_VER.tar.xz
GLIB_URL=https://download.gnome.org/sources/glib/${GLIB_VER%.*}/$GLIB_TAR
GLIB_SHA=8a9ea10943c36fc117e253f80c91e477b673525ae45762942858aef57631bb90
PIXMAN_TAR=pixman-$PIXMAN_VER.tar.gz
PIXMAN_URL=https://cairographics.org/releases/$PIXMAN_TAR
PIXMAN_SHA=d09c44ebc3bd5bee7021c79f922fe8fb2fb57f7320f55e97ff9914d2346a591c
SLIRP_TAR=libslirp-$SLIRP_VER.tar.gz
SLIRP_URL=https://gitlab.freedesktop.org/slirp/libslirp/-/archive/v$SLIRP_VER/libslirp-v$SLIRP_VER.tar.gz
SLIRP_SHA=3970542143b7c11e6a09a4d2b50f30a133473c41f15ed0bdcc3b7a1c450d9a5c
FFI_TAR=libffi-$FFI_VER.tar.gz
FFI_URL=https://github.com/libffi/libffi/releases/download/v$FFI_VER/$FFI_TAR
FFI_SHA=7da3e2d9a171eb0a038f592ecad3ff2bb2550f3496d87b3b29ad0cf4430c0db4
PCRE2_TAR=pcre2_$PCRE2_VER.orig.tar.gz
PCRE2_SHA=8d28d7f2c3b970c3a4bf3776bcbb5adfc923183ce74bc8df1ebaad8c1985bd07
ZLIB_TAR=zlib_1.3.dfsg+really$ZLIB_VER.orig.tar.gz
ZLIB_SHA=60dd315c07f616887caa029408308a018ace66e3d142726a97db164b3b8f69fb

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
QM=$ROOT/tools/qemu
K=${KORIN_QEMU:-$HOME/korin-qemu}
DL=$K/dl
SRC=$K/src
OUT=$K/out-x86_64			# deps/ (glib, pixman, slirp… : include, lib, lib/pkgconfig), build/, install/
DEPS=$OUT/deps
TOOL=${KORIN_TOOLCHAINS:-/opt/toolchains}/x86_64-onyx-elf-14.2
TC=$TOOL/bin/x86_64-onyx-elf-
POSIX=${POSIX:-$ROOT/build/pc/posix}
SPECS=$POSIX/lib/posix.specs
JOBS=${JOBS:-$(nproc 2>/dev/null || echo 4)}
VENV=$K/venv
MESON=$VENV/bin/meson
mkdir -p "$DL" "$SRC" "$OUT" "$DEPS"

# fetch ARCHIVE URL [SHA256] : l'archive dans $DL (prise d'abord dans le cache des sources de setup.sh)
fetch() {
	f=$1 u=$2 s=${3:-}
	for d in ${QEMU_SRC_DIR:-} "$HOME/.cache/korin-src/qemu" "$HOME/.cache/korin-src/rg-deps" \
		"$HOME/.cache/korin-src/git-deps" /opt/src/rg-deps /opt/src/git-deps; do
		[ -n "$d" ] && [ -f "$d/$f" ] && { [ -f "$DL/$f" ] || cp "$d/$f" "$DL/$f"; break; }
	done
	if [ ! -f "$DL/$f" ]; then
		[ -n "$u" ] || { echo "fetch : $f introuvable (tools/cloud/setup.sh sources)" >&2; return 1; }
		curl -fsSL -o "$DL/$f.part" "$u" && mv "$DL/$f.part" "$DL/$f"
	fi
	if [ -n "$s" ]; then
		echo "$s  $DL/$f" | sha256sum -c --quiet - || { echo "fetch : $f, SHA-256 faux" >&2; return 1; }
	fi
}

# le meson des dépendances : celui de QEMU (python/wheels), dans un venv à part
ensure_meson() {
	[ -x "$MESON" ] && return 0
	fetch "$QEMU_TAR" "$QEMU_URL"
	python3 -m venv "$VENV"
	tar xJf "$DL/$QEMU_TAR" --no-same-owner -C "$K" "qemu-$QEMU_VER/python/wheels/meson-$MESON_VER-py3-none-any.whl"
	"$VENV/bin/pip" -q install "$K/qemu-$QEMU_VER/python/wheels/meson-$MESON_VER-py3-none-any.whl"
	rm -rf "$K/qemu-$QEMU_VER"
}

# le fichier croisé de meson pour Korin PC : system = 'korin' (ni Linux ni BSD : la couche POSIX de Korin)
cross_file() {
	cat > "$OUT/cross.ini" <<CROSS
[binaries]
c = '${TC}gcc'
cpp = '${TC}g++'
ar = '${TC}ar'
nm = '${TC}nm'
ranlib = '${TC}ranlib'
strip = '${TC}strip'
pkg-config = 'pkg-config'

[built-in options]
c_args = ['-specs=$SPECS', '-D_GNU_SOURCE', '-I$DEPS/include']
cpp_args = ['-specs=$SPECS', '-D_GNU_SOURCE', '-I$DEPS/include']
c_link_args = ['-specs=$SPECS', '-L$DEPS/lib']
cpp_link_args = ['-specs=$SPECS', '-L$DEPS/lib']

[properties]
pkg_config_libdir = '$DEPS/lib/pkgconfig'
needs_exe_wrapper = true

[host_machine]
system = 'korin'
cpu_family = 'x86_64'
cpu = 'x86_64'
endian = 'little'
CROSS
}
