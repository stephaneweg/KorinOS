#!/bin/sh
# build.sh -- liblinux et linuxhost pour Korin PC (docs/etude/WIDEVINE.md, jalon 1), dans WSL :
#   build/pc/linux/lxtest.so      le module d'essai, construit POUR LINUX (gcc de WSL, glibc)
#   build/pc/linux/liblinux.a     le chargeur, la glibc de compatibilité, les appels de Linux
#   build/pc/linux/linuxhost      l'hôte (libposix du PC), lxtest.so embarqué (--self-test)
#
#   sh tools/linux/build.sh
#   python3 -I tools/linux/test_pc.py   l'essai sous QEMU (une copie de build/pc/esp, rien n'est écrit ailleurs ;
#                                       le noyau de build/pc/esp doit avoir la capture de syscall : tools/pc/build.sh)
#
# ARCH=aarch64 : le même hôte pour le Pi (programmes de Linux arm64 ; docs/etude/LINUX-HOST.md, « Le Pi ») :
#   build/pi/linux/{lxtest.so,liblinux.a,linuxhost}, le module d'essai fait par aarch64-linux-gnu-gcc
#   (apt install gcc-aarch64-linux-gnu) ; l'hôte garde l'adresse des programmes du Pi (0x40_0000_0000, déjà
#   au-dessus des exécutables de Linux) ; cdmtest, cdmhost et ipctest aussi (le module Widevine de Google pour
#   Linux arm64, OpenSSL du Pi : build/openssl).
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
ARCH=${ARCH:-x86_64}
case $ARCH in
x86_64)
	TOOL=${TOOL:-${KORIN_TOOLCHAINS:-/opt/toolchains}/x86_64-onyx-elf-14.2}
	TC=$TOOL/bin/x86_64-onyx-elf-
	POSIX=$ROOT/build/pc/posix
	OUT=$ROOT/build/pc/linux
	LNXCC=${LNXCC:-gcc}
	;;
aarch64)
	TOOL=${TOOL:-${KORIN_TOOLCHAINS:-/opt/toolchains}/aarch64-onyx-elf-14.2}
	TC=$TOOL/bin/aarch64-onyx-elf-
	POSIX=$ROOT/build/posix
	OUT=$ROOT/build/pi/linux
	LNXCC=${LNXCC:-aarch64-linux-gnu-gcc}
	;;
*) echo "linux : ARCH=x86_64 ou aarch64" >&2; exit 1 ;;
esac
SRC=$ROOT/src/lib/linux
HOST=$ROOT/src/sys/linuxhost
[ -f "$POSIX/lib/posix.specs" ] || { echo "linux : d'abord ARCH=$ARCH sh tools/posix/build.sh" >&2; exit 1; }
mkdir -p "$OUT/obj"

# 1. le module d'essai, pour Linux : les options par défaut de la gcc d'Ubuntu (PIC, canari de pile,
#    _FORTIFY_SOURCE, endbr64), comme un vrai module
$LNXCC -O2 -g0 -shared -fPIC -fstack-protector-all -D_FORTIFY_SOURCE=2 -Wall -Wextra \
	"$HOST/test/lxtest.c" -o "$OUT/lxtest.so"

# 2. liblinux ; les numéros des appels de Korin tirés de src/inc/syscalls.inc (seule source)
mkdir -p "$OUT/gen"
{
	echo "/* Tiré de src/inc/syscalls.inc par tools/linux/build.sh : ne pas modifier. */"
	sed -n 's/^\(SYS_[A-Z0-9_]*\|CAPTURE_[A-Z0-9_]*\)[[:space:]]*=[[:space:]]*\(0x[0-9A-Fa-f]*\|[0-9][0-9]*\).*/#define \1 \2/p' \
		"$ROOT/src/inc/syscalls.inc"
} | tr -d '\r' >"$OUT/gen/korin_sys_nr.h"
CFLAGS="-specs=$POSIX/lib/posix.specs -O2 -g0 -std=gnu11 -Wall -Wextra -Wno-unused-parameter -I$OUT/gen"
for f in elf glibc glibc_thread glibc_misc glibc_libc glibc_sys syscall syscall2 capture exec pager; do
	${TC}gcc $CFLAGS -c "$SRC/$f.c" -o "$OUT/obj/$f.o"
done
${TC}gcc -c "$SRC/exectls.S" -o "$OUT/obj/exectls.o"
rm -f "$OUT/liblinux.a"
${TC}ar rcs "$OUT/liblinux.a" "$OUT/obj/elf.o" "$OUT/obj/glibc.o" "$OUT/obj/glibc_thread.o" "$OUT/obj/glibc_misc.o" "$OUT/obj/glibc_libc.o" "$OUT/obj/glibc_sys.o" \
	"$OUT/obj/syscall.o" "$OUT/obj/syscall2.o" "$OUT/obj/capture.o" "$OUT/obj/exec.o" "$OUT/obj/exectls.o" "$OUT/obj/pager.o"

# 3. linuxhost, lié à 0x4000_0000 (docs/etude/LINUX-HOST.md § 4.1) : sous lui, la zone basse de VM_FIXED où
#    se chargent les exécutables de Linux non PIE (0x200000, 0x400000…) ; plus haut, le modèle « small » de
#    libposix et de newlib n'atteindrait plus ses symboles. Le segment TLS finit par la réserve des
#    exécutables (exectls.S, .lxexe_tls). Une copie de posix.ld et de posix.specs du PC, changées ici.
if [ "$ARCH" = aarch64 ]; then
	# (variante I : la réserve en TÊTE de .tdata, le bloc de l'exécutable commence à TP + 16 ; exectls.S)
	sed -e 's/^\(\t\tHIDDEN(__posix_tdata_start = \.);\)$/\1\n\t\t*(.lxexe_tls)\t\/* la réserve des exécutables de Linux : en tête (variante I) *\//' \
		"$POSIX/lib/posix.ld" >"$OUT/posix-lx.ld"
	grep -q 'lxexe_tls' "$OUT/posix-lx.ld" || { echo "linux : posix-lx.ld, sed raté" >&2; exit 1; }
else
sed -e 's/^\t\. = 0x400000 + SIZEOF_HEADERS;.*$/\t. = 0x40000000 + SIZEOF_HEADERS;\t\/* linuxhost : sous lui, les exécutables de Linux *\//' \
    -e 's/^\(\t\t\*(\.tcommon)\)$/\1\n\t\t*(.lxexe_tls)\t\/* la réserve des exécutables de Linux : en dernier, elle finit à %fs *\//' \
	"$POSIX/lib/posix.ld" >"$OUT/posix-lx.ld"
grep -q '0x40000000 + SIZEOF_HEADERS' "$OUT/posix-lx.ld" && grep -q 'lxexe_tls' "$OUT/posix-lx.ld" ||
	{ echo "linux : posix-lx.ld, sed raté" >&2; exit 1; }
fi
sed -e "s#-T $POSIX/lib/posix.ld#-T $OUT/posix-lx.ld#" "$POSIX/lib/posix.specs" >"$OUT/posix-lx.specs"
grep -q "posix-lx.ld" "$OUT/posix-lx.specs" || { echo "linux : posix-lx.specs, sed raté" >&2; exit 1; }
${TC}gcc $CFLAGS -c "$HOST/main.c" -o "$OUT/obj/main.o"
${TC}gcc -c -DLXTEST_SO="\"$OUT/lxtest.so\"" "$HOST/blob.S" -o "$OUT/obj/blob.o"
LXFLAGS=$(printf %s "$CFLAGS" | sed "s#-specs=$POSIX/lib/posix.specs#-specs=$OUT/posix-lx.specs#")
${TC}gcc $LXFLAGS "$OUT/obj/main.o" "$OUT/obj/blob.o" "$OUT/liblinux.a" -lm -o "$OUT/linuxhost"
ls -l "$OUT/lxtest.so" "$OUT/liblinux.a" "$OUT/linuxhost"
if [ "$ARCH" = aarch64 ]; then
	# la carte du Pi (build.ps1 pose build/pi/apps/sdroot ; paquet linuxhost de tools/pkg/packages.ini)
	mkdir -p "$ROOT/build/pi/apps/sdroot/bin"
	${TC}strip -o "$ROOT/build/pi/apps/sdroot/bin/linuxhost" "$OUT/linuxhost"
	cp "$HOST/xdg-open" "$ROOT/build/pi/apps/sdroot/bin/xdg-open"
fi

# 4. (facultatif) la sonde du module Widevine pour Korin, WIDEVINE_SO=…/libwidevinecdm.so : le module de
#    Google y est EMBARQUÉ (essai sous QEMU, sans vfs) ; build/pc/linux/cdmprobe ne quitte jamais build/
#    (ni dépôt, ni paquet). L'en-tête de l'interface (Chromium, BSD) est téléchargé dans build/pc/linux/cdm.
if [ -n "${WIDEVINE_SO:-}" ]; then
	INC=$OUT/cdm
	mkdir -p "$INC"
	for f in content_decryption_module.h content_decryption_module_export.h; do
		[ -s "$INC/$f" ] || curl -sS -m 60 "https://chromium.googlesource.com/chromium/cdm/+/refs/heads/main/$f?format=TEXT" | base64 -d >"$INC/$f"
	done
	WV=$(cd "$(dirname "$WIDEVINE_SO")" && pwd)/$(basename "$WIDEVINE_SO")
	printf '\t.section .rodata\n\t.balign 4096\n\t.globl wv_so_start\n\t.globl wv_so_end\nwv_so_start:\n\t.incbin "%s"\nwv_so_end:\n\t.section .note.GNU-stack,"",@progbits\n' \
		"$WV" >"$OUT/obj/wvblob.S"
	${TC}gcc -c "$OUT/obj/wvblob.S" -o "$OUT/obj/wvblob.o"
	${TC}g++ -specs=$POSIX/lib/posix.specs -O1 -g0 -std=gnu++17 -Wall -Wno-unused-result -I"$INC" -I"$SRC" \
		"$ROOT/tools/linux/cdmprobe/cdmprobe.cpp" "$OUT/obj/wvblob.o" "$OUT/liblinux.a" -lm -o "$OUT/cdmprobe"
	ls -l "$OUT/cdmprobe"
fi

# 5. cdmtest pour Korin (src/sys/cdmhost : l'hôte du module et l'essai de bout en bout, OpenSSL du PC) :
#    build/pc/linux/cdmtest ; le module et le flux ne sont pas embarqués (lus dans /widevine sous QEMU,
#    tools/linux/test_cdm_pc.sh). L'en-tête de l'interface CDM est téléchargé s'il manque.
TP=$ROOT/build/pc/thirdparty/openssl
[ "$ARCH" = aarch64 ] && TP=$ROOT/build/openssl
INC=$OUT/cdm
if [ -f "$TP/lib/libssl.a" ]; then
	mkdir -p "$INC"
	for f in content_decryption_module.h content_decryption_module_export.h; do
		[ -s "$INC/$f" ] || curl -sS -m 60 "https://chromium.googlesource.com/chromium/cdm/+/refs/heads/main/$f?format=TEXT" | base64 -d >"$INC/$f"
	done
	S=$ROOT/src/sys/cdmhost
	CXF="-specs=$POSIX/lib/posix.specs -O2 -g0 -std=gnu++17 -Wall -Wno-unused-result -I$INC -I$SRC -I$S -I$OUT/gen -I$TP/include"
	${TC}g++ $CXF "$S/cdmtest.cpp" "$S/host.cpp" "$S/cenc.cpp" "$S/net.cpp" "$OUT/liblinux.a" \
		-L"$TP/lib" -lssl -lcrypto -lm -o "$OUT/cdmtest"
	# cdmhost (l'hôte du module pour Jet, docs/etude/WIDEVINE.md § 3.3) et ipctest (son essai par le client)
	${TC}g++ $CXF "$S/cdmhost.cpp" "$S/host.cpp" "$S/module.cpp" "$S/proto.cpp" "$OUT/liblinux.a" -lm -o "$OUT/cdmhost"
	${TC}g++ $CXF "$S/ipctest.cpp" "$S/cdmclient.cpp" "$S/proto.cpp" "$S/cenc.cpp" "$S/net.cpp" \
		-L"$TP/lib" -lssl -lcrypto -lm -o "$OUT/ipctest"
	ls -l "$OUT/cdmtest" "$OUT/cdmhost" "$OUT/ipctest"
else
	echo "linux : cdmtest pas construit (OpenSSL absent : $TP ; PC : tools/pc/thirdparty.sh openssl)"
fi

# 6. le Pi : ce que build.ps1 pose sur la carte (build/pi/linux/sdroot), comme tools/pc/sysroot.sh pour le PC :
#    l'hôte (paquet linuxhost), la commande claude et ce que Claude Code sait de Korin (paquet claude-code ; son
#    binaire n'est jamais ici, le paquet le télécharge chez Anthropic), korin-mcp s'il est construit
#    (ARCH=aarch64 sh tools/mcp/build.sh)
if [ "$ARCH" = aarch64 ]; then
	SD=$OUT/sdroot
	rm -rf "$SD"
	mkdir -p "$SD/bin" "$SD/devtools/claude-code"
	${TC}strip -o "$SD/bin/linuxhost" "$OUT/linuxhost"
	cp "$HOST/xdg-open" "$HOST/claude" "$SD/bin/"
	cp "$HOST/README-claude-code.txt" "$SD/devtools/claude-code/README.txt"
	( cd "$ROOT" && python3 -I tools/claude/home.py "$SD" etc/claude-code/.claude >/dev/null )
	cat "$HOST/CLAUDE-korin.md" "$SD/etc/claude-code/.claude/AGENTS.md" >"$SD/etc/claude-code/CLAUDE.md"
	rm "$SD/etc/claude-code/.claude/AGENTS.md"
	[ ! -f "$ROOT/src/sys/mcp/mcp.json" ] || cp "$ROOT/src/sys/mcp/mcp.json" "$SD/etc/claude-code/mcp.json"
	[ ! -f "$ROOT/build/mcp/aarch64/korin-mcp" ] || cp "$ROOT/build/mcp/aarch64/korin-mcp" "$SD/bin/korin-mcp"
	echo "linux : $SD (bin/linuxhost, bin/claude, etc/claude-code)"
fi
