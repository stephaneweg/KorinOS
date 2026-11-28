#!/bin/sh
# deps.sh : les bibliothèques dont QEMU dépend, pour Korin PC (x86-64), en statique, dans
# ~/korin-qemu/out-x86_64/deps (include/, lib/, lib/pkgconfig/), par la chaîne x86_64-onyx-elf-14.2 sur la libposix
# du PC (docs/QEMU.md « Construire ») :
#   zlib 1.3.1, libintl (des relais de gettext écrits ici : Korin n'a pas de catalogues de traduction ; à la place
#   de proxy-libintl, que glib irait chercher sur GitHub), libffi 3.8.0, PCRE2 10.46, glib 2.84.4 (libglib-2.0
#   seule : ni gio, ni gobject, que QEMU ne prend pas avec --disable-gio), pixman 0.46.4, libslirp 4.9.1.
#
#   sh tools/qemu/deps.sh            (toutes ; REBUILD=1 : de zéro)
#   sh tools/qemu/deps.sh glib       (une seule : zlib intl ffi pcre2 glib pixman slirp)
#
# Il faut : la chaîne (tools/pc/toolchain.sh), libposix du PC (ARCH=x86_64 sh tools/posix/build.sh), les
# archives (~/.cache/korin-src : tools/cloud/setup.sh sources ; QEMU, glib, pixman, libslirp et libffi sont
# téléchargées ici si elles manquent), python3, ninja, pkg-config, make.
set -eu
. "$(dirname "$0")/env.sh"
[ -f "$SPECS" ] || { echo "deps.sh : pas de libposix du PC ($SPECS) : ARCH=x86_64 sh tools/posix/build.sh" >&2; exit 1; }
[ -x "${TC}gcc" ] || { echo "deps.sh : pas de chaîne ${TC}gcc (tools/pc/toolchain.sh)" >&2; exit 1; }
[ "${REBUILD:-0}" = 1 ] && rm -rf "$DEPS"
mkdir -p "$DEPS/include" "$DEPS/lib/pkgconfig" "$OUT/obj"
ensure_meson
cross_file
CF="-specs=$SPECS -O2 -g0 -ffunction-sections -fdata-sections -D_GNU_SOURCE"
WHAT=${1:-"zlib intl ffi pcre2 glib pixman slirp"}
# (les configure d'autotools : un hôte qu'ils connaissent ; la spec de libposix fait le reste)
HOST=x86_64-unknown-linux-gnu

pc() { # nom version libs cflags [requires]
	cat > "$DEPS/lib/pkgconfig/$1.pc" <<PC
prefix=$DEPS
includedir=\${prefix}/include
libdir=\${prefix}/lib

Name: $1
Description: $1 (Korin PC, tools/qemu/deps.sh)
Version: $2
Requires: ${5:-}
Libs: -L\${libdir} $3
Cflags: $4
PC
}

has() { case " $WHAT " in *" $1 "*) return 0 ;; esac; return 1; }

# ---- zlib : les .c dans libz.a (comme tools/git/build.sh) ----
if has zlib; then
	fetch "$ZLIB_TAR" "" "$ZLIB_SHA"
	rm -rf "$SRC/zlib-$ZLIB_VER" "$OUT/obj/zlib"
	tar xzf "$DL/$ZLIB_TAR" --no-same-owner -C "$SRC"
	mkdir -p "$OUT/obj/zlib"
	for c in "$SRC/zlib-$ZLIB_VER"/*.c; do
		${TC}gcc $CF -w -DHAVE_UNISTD_H -DHAVE_STDARG_H -c "$c" -o "$OUT/obj/zlib/$(basename "$c" .c).o"
	done
	rm -f "$DEPS/lib/libz.a"
	${TC}ar rcs "$DEPS/lib/libz.a" "$OUT"/obj/zlib/*.o
	cp "$SRC/zlib-$ZLIB_VER/zlib.h" "$SRC/zlib-$ZLIB_VER/zconf.h" "$DEPS/include/"
	pc zlib $ZLIB_VER "-lz" "-I\${includedir}"
	echo "deps : zlib"
fi

# ---- libintl : gettext sans catalogues (le texte d'origine, toujours) ----
if has intl; then
	mkdir -p "$OUT/obj/intl"
	cat > "$DEPS/include/libintl.h" <<'H'
/* libintl.h : gettext pour Korin PC (tools/qemu/deps.sh). Pas de catalogues de traduction : chaque fonction rend
 * le texte qu'on lui donne (msgid, ou msgid_plural selon n). Ce que glib demande (son proxy-libintl fait de même
 * quand il ne trouve pas de vraie libintl). */
#ifndef _KORIN_LIBINTL_H
#define _KORIN_LIBINTL_H
#ifdef __cplusplus
extern "C" {
#endif
char *gettext (const char *msgid);
char *dgettext (const char *domain, const char *msgid);
char *dcgettext (const char *domain, const char *msgid, int category);
char *ngettext (const char *msgid, const char *msgid_plural, unsigned long n);
char *dngettext (const char *domain, const char *msgid, const char *msgid_plural, unsigned long n);
char *dcngettext (const char *domain, const char *msgid, const char *msgid_plural, unsigned long n, int category);
char *textdomain (const char *domain);
char *bindtextdomain (const char *domain, const char *dir);
char *bind_textdomain_codeset (const char *domain, const char *codeset);
#ifdef __cplusplus
}
#endif
#endif
H
	cat > "$OUT/obj/intl/intl.c" <<'C'
#include <libintl.h>
static char cur[64] = "messages";
char *gettext (const char *m) { return (char *) m; }
char *dgettext (const char *d, const char *m) { (void) d; return (char *) m; }
char *dcgettext (const char *d, const char *m, int c) { (void) d; (void) c; return (char *) m; }
char *ngettext (const char *m, const char *p, unsigned long n) { return (char *) (n == 1 ? m : p); }
char *dngettext (const char *d, const char *m, const char *p, unsigned long n) { (void) d; return (char *) (n == 1 ? m : p); }
char *dcngettext (const char *d, const char *m, const char *p, unsigned long n, int c) { (void) d; (void) c; return (char *) (n == 1 ? m : p); }
char *textdomain (const char *d)
{
	if (d && *d) {
		unsigned i = 0;
		for (; d[i] && i < sizeof cur - 1; i++)
			cur[i] = d[i];
		cur[i] = 0;
	}
	return cur;
}
char *bindtextdomain (const char *d, const char *dir) { (void) d; return (char *) (dir ? dir : "/usr/share/locale"); }
char *bind_textdomain_codeset (const char *d, const char *c) { (void) d; return (char *) (c ? c : "UTF-8"); }
C
	${TC}gcc $CF -Wall -I"$DEPS/include" -c "$OUT/obj/intl/intl.c" -o "$OUT/obj/intl/intl.o"
	rm -f "$DEPS/lib/libintl.a"
	${TC}ar rcs "$DEPS/lib/libintl.a" "$OUT/obj/intl/intl.o"
	echo "deps : libintl"
fi

# ---- libffi (autotools, comme tools/python/build.sh) : pour la configuration de glib (gobject, non construit) ----
if has ffi; then
	fetch "$FFI_TAR" "$FFI_URL" "$FFI_SHA"
	rm -rf "$SRC/libffi-$FFI_VER" "$OUT/obj/ffi"
	tar xzf "$DL/$FFI_TAR" --no-same-owner -C "$SRC"
	mkdir -p "$OUT/obj/ffi"
	( cd "$OUT/obj/ffi" && CC="${TC}gcc" CFLAGS="$CF -DFFI_MMAP_EXEC_WRIT=1" AR=${TC}ar RANLIB=${TC}ranlib \
		"$SRC/libffi-$FFI_VER/configure" --host=$HOST --build=x86_64-pc-linux-gnu --prefix="$DEPS" \
		--disable-shared --enable-static --disable-docs --disable-multi-os-directory \
		--disable-exec-static-tramp >configure.log 2>&1 &&
	  make -j"$JOBS" >build.log 2>&1 && make install >install.log 2>&1 ) ||
		{ tail -30 "$OUT/obj/ffi/configure.log" "$OUT/obj/ffi/build.log" 2>/dev/null; exit 1; }
	echo "deps : libffi"
fi

# ---- PCRE2 (autotools) : GRegex de glib ----
if has pcre2; then
	fetch "$PCRE2_TAR" "" "$PCRE2_SHA"
	rm -rf "$SRC/pcre2-$PCRE2_VER" "$OUT/obj/pcre2"
	tar xzf "$DL/$PCRE2_TAR" --no-same-owner -C "$SRC"
	mkdir -p "$OUT/obj/pcre2"
	( cd "$OUT/obj/pcre2" && CC="${TC}gcc" CFLAGS="$CF" AR=${TC}ar RANLIB=${TC}ranlib \
		"$SRC/pcre2-$PCRE2_VER/configure" --host=$HOST --build=x86_64-pc-linux-gnu --prefix="$DEPS" \
		--disable-shared --enable-static --enable-pcre2-8 --disable-pcre2-16 --disable-pcre2-32 \
		--enable-unicode --disable-jit --disable-pcre2grep-libz --disable-pcre2grep-libbz2 \
		--disable-pcre2test-libreadline >configure.log 2>&1 &&
	  make -j"$JOBS" libpcre2-8.la >build.log 2>&1 &&
	  make install-libLTLIBRARIES install-includeHEADERS install-nodist_includeHEADERS install-pkgconfigDATA \
		>install.log 2>&1 ) ||
		{ tail -30 "$OUT/obj/pcre2/configure.log" "$OUT/obj/pcre2/build.log" "$OUT/obj/pcre2/install.log" 2>/dev/null; exit 1; }
	echo "deps : pcre2"
fi

# ---- glib : libglib-2.0.a seule, et ses en-têtes ----
if has glib; then
	fetch "$GLIB_TAR" "$GLIB_URL" "$GLIB_SHA"
	G=$SRC/glib-$GLIB_VER
	rm -rf "$G" "$OUT/obj/glib"
	tar xJf "$DL/$GLIB_TAR" --no-same-owner -C "$SRC"
	# les retouches de Korin (korin.patch, partie glib)
	if [ -f "$QM/glib.patch" ]; then
		( cd "$G" && patch -p1 -s < "$QM/glib.patch" )
	fi
	PKG_CONFIG_LIBDIR=$DEPS/lib/pkgconfig "$MESON" setup "$OUT/obj/glib" "$G" --cross-file "$OUT/cross.ini" \
		--prefix="$DEPS" --libdir=lib --buildtype=release -Db_ndebug=true --default-library=static \
		--wrap-mode=nofallback \
		-Dtests=false -Dinstalled_tests=false -Dnls=disabled -Dlibmount=disabled -Dselinux=disabled \
		-Dxattr=false -Dman-pages=disabled -Ddtrace=disabled -Dsystemtap=disabled -Dsysprof=disabled \
		-Ddocumentation=false -Dintrospection=disabled -Dlibelf=disabled -Dglib_debug=disabled \
		-Dbsymbolic_functions=false -Dforce_posix_threads=true >"$OUT/obj/glib-setup.log" 2>&1 ||
		{ tail -40 "$OUT/obj/glib-setup.log"; exit 1; }
	ninja -C "$OUT/obj/glib" -j"$JOBS" glib/libglib-2.0.a gmodule/libgmodule-2.0.a >"$OUT/obj/glib-build.log" 2>&1 ||
		{ grep -B2 -A12 "error:" "$OUT/obj/glib-build.log" | head -80; exit 1; }
	I=$DEPS/include/glib-2.0
	rm -rf "$I" "$DEPS/lib/glib-2.0"
	mkdir -p "$I/glib/deprecated" "$DEPS/lib/glib-2.0/include"
	cp "$G/glib/glib.h" "$G/glib/glib-unix.h" "$I/"
	cp "$G"/glib/*.h "$I/glib/"
	rm -f "$I/glib/glib.h" "$I/glib/glib-unix.h"
	cp "$G"/glib/deprecated/*.h "$I/glib/deprecated/"
	cp "$OUT/obj/glib/glib/glib-visibility.h" "$OUT/obj/glib/glib/gversionmacros.h" "$I/glib/"
	cp "$OUT/obj/glib/glib/glibconfig.h" "$DEPS/lib/glib-2.0/include/"
	cp "$OUT/obj/glib/glib/libglib-2.0.a" "$DEPS/lib/"
	# (gmodule : QEMU n'a pas de modules, mais include/qemu/transactions.h prend gmodule.h)
	cp "$G/gmodule/gmodule.h" "$I/"
	mkdir -p "$I/gmodule"
	cp "$OUT/obj/glib/gmodule/gmodule-visibility.h" "$I/gmodule/"
	cp "$OUT/obj/glib/gmodule/libgmodule-2.0.a" "$DEPS/lib/"
	pc glib-2.0 $GLIB_VER "-lglib-2.0 -lintl -lpcre2-8" "-I\${includedir}/glib-2.0 -I\${libdir}/glib-2.0/include"
	pc gmodule-no-export-2.0 $GLIB_VER "-lgmodule-2.0" "" glib-2.0
	echo "deps : glib"
fi

# ---- pixman (meson) ----
if has pixman; then
	fetch "$PIXMAN_TAR" "$PIXMAN_URL" "$PIXMAN_SHA"
	rm -rf "$SRC/pixman-$PIXMAN_VER" "$OUT/obj/pixman"
	tar xzf "$DL/$PIXMAN_TAR" --no-same-owner -C "$SRC"
	PKG_CONFIG_LIBDIR=$DEPS/lib/pkgconfig "$MESON" setup "$OUT/obj/pixman" "$SRC/pixman-$PIXMAN_VER" \
		--cross-file "$OUT/cross.ini" --prefix="$DEPS" --libdir=lib --buildtype=release -Db_ndebug=true \
		--default-library=static -Dopenmp=disabled -Dgtk=disabled -Dlibpng=disabled -Dtests=disabled \
		-Ddemos=disabled -Dtimers=false -Dgnuplot=false >"$OUT/obj/pixman-setup.log" 2>&1 ||
		{ tail -40 "$OUT/obj/pixman-setup.log"; exit 1; }
	ninja -C "$OUT/obj/pixman" -j"$JOBS" install >"$OUT/obj/pixman-build.log" 2>&1 ||
		{ grep -B2 -A12 "error" "$OUT/obj/pixman-build.log" | head -60; exit 1; }
	echo "deps : pixman"
fi

# ---- libslirp (meson) : -netdev user ----
if has slirp; then
	fetch "$SLIRP_TAR" "$SLIRP_URL" "$SLIRP_SHA"
	S=$SRC/libslirp-v$SLIRP_VER
	rm -rf "$S" "$OUT/obj/slirp"
	tar xzf "$DL/$SLIRP_TAR" --no-same-owner -C "$SRC"
	# (meson lit la version dans git ou dans .tarball-version : l'archive de GitLab n'a ni l'un ni l'autre)
	[ -f "$S/.tarball-version" ] || echo "$SLIRP_VER" > "$S/.tarball-version"
	if [ -f "$QM/slirp.patch" ]; then
		( cd "$S" && patch -p1 -s < "$QM/slirp.patch" )
	fi
	PKG_CONFIG_LIBDIR=$DEPS/lib/pkgconfig "$MESON" setup "$OUT/obj/slirp" "$S" --cross-file "$OUT/cross.ini" \
		--prefix="$DEPS" --libdir=lib --buildtype=release -Db_ndebug=true --default-library=static \
		>"$OUT/obj/slirp-setup.log" 2>&1 || { tail -40 "$OUT/obj/slirp-setup.log"; exit 1; }
	ninja -C "$OUT/obj/slirp" -j"$JOBS" libslirp.a >"$OUT/obj/slirp-build.log" 2>&1 ||
		{ grep -B2 -A12 "error" "$OUT/obj/slirp-build.log" | head -60; exit 1; }
	mkdir -p "$DEPS/include/slirp"
	cp "$S/src/libslirp.h" "$OUT/obj/slirp/libslirp-version.h" "$DEPS/include/slirp/"
	cp "$OUT/obj/slirp/libslirp.a" "$DEPS/lib/"
	pc slirp $SLIRP_VER "-lslirp" "-I\${includedir}/slirp" glib-2.0
	echo "deps : slirp"
fi
echo "deps.sh : $DEPS"
