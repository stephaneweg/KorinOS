#!/bin/sh
# build-vkkit-pc.sh -- VkKit du PC (Korin x86-64, docs/etude/VULKAN.md, etapes 2 et 6) : les pilotes Vulkan de Mesa
# en kits partages, comme GlKit (build-glkit-pc.sh) : le meme chargeur de kit (tools/mesa/glkit/glkit.c), le meme
# script d'edition de liens, le meme finish.py et le meme cote programme, copies ici et renommes.
#   build/pc/mesa/sdroot/lib/vkkit.so    le kit (/lib/vkkit.so du PC) : anv (le GPU Intel), sa WSI de Korin, le faux
#                                        libdrm, et le chargeur de Vulkan (vkkit/vkloader.c : les GPU de tous les
#                                        pilotes, anv dans le kit, NVK dans vkkitnv.so)
#   build/pc/mesa/sdroot/lib/vkkitnv.so  le kit de NVK (la NVIDIA, son backend nvkmd_korin), si build-nvk.sh est passe :
#                                        un pilote seul (vk_icd*), que vkkit.so lie lui-meme au process (pas de relais
#                                        dans libvkkit.a)
#   build/pc/mesa/lib/libvkkit.a         ce que les programmes lient : relais, chargeur du kit, imports (ceux des deux
#                                        kits), et le chargeur Vulkan minimal (vkGetInstanceProcAddr, vkkit_loader.c)
#   build/pc/mesa/include/vulkan/        les en-tetes de Vulkan (ceux de Mesa) et vulkan_korin.h
#   build/pc/mesa/sdroot/bin/vktest      vktest lie au kit (--win : une fenetre ; --all : chaque GPU)
# Appele par build-anv.sh a la fin (et par build-nvk.sh : VKKIT_DRIVER=nvk, le kit de NVK seul), ou seul (dans WSL,
# depuis la racine du depot) :
#     sh tools/mesa/build-vkkit-pc.sh                  # vkkitnv.so (si NVK est construit), vkkit.so, libvkkit.a, vktest
#     VKKIT_DRIVER=nvk sh tools/mesa/build-vkkit-pc.sh # vkkitnv.so seul
set -eu
. "$(dirname "$0")/env.sh"
TC=${KORIN_TOOLCHAINS:-/opt/toolchains}/x86_64-onyx-elf-14.2/bin/x86_64-onyx-elf-
POSIX=$ARMPI_ROOT/build/pc/posix
OUT=$A/out-x86_64
# VKKIT_DRIVER=nvk : le kit de NVK seul ; VKKIT_NO_NVK=1 : vkkit.so sans regarder NVK (libvkkit.a sans ses imports) ;
# VKKIT_TLS : la zone par thread du programme pour les kits (vkkit puis, juste apres, vkkitnv : 1024 en tout)
DRV=${VKKIT_DRIVER:-anv}
TLSA=${VKKIT_TLS:-1024}
M=$ARMPI_ROOT/tools/mesa
G=$M/glkit
PM=$ARMPI_ROOT/build/pc/mesa
PCG=$ARMPI_ROOT/build/pc/gcc
mkdir -p "$PM/lib" "$PM/sdroot/lib" "$PM/sdroot/bin" "$PM/include/vulkan"
CF="-fPIC -fvisibility=hidden -O2 -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -fno-stack-protector"
# ce que chaque kit exporte : l'interface d'un pilote de Vulkan (vk_icd*), le reste par vk_icdGetInstanceProcAddr.
# Dans vkkit.so, ce sont celles du chargeur ; celles d'anv y sont renommees anv_icd* (objcopy, ci-dessous)
EXPORTS="vk_icdGetInstanceProcAddr vk_icdNegotiateLoaderICDInterfaceVersion vk_icdGetPhysicalDeviceProcAddr"

# ren_ar ARCHIVE : une copie de l'archive ou les vk_icd* sont renommes anv_icd* (ses membres qui les nomment), ou
# l'archive elle-meme ; Mesa fait des archives minces (des chemins vers les .o) : une archive mince a nouveau
ren_ar () {
	ra=$1
	if ! ${TC}nm "$ra" 2>/dev/null | grep -q ' vk_icd'; then echo "$ra"; return; fi
	rr=$kk/ren/$(echo "$ra" | sed 's|.*/build-[^/]*/||; s|/|_|g')
	rm -f "$rr"
	if [ "$(head -c 7 "$ra")" = '!<thin>' ]; then
		rm -rf "$rr.d"
		mkdir -p "$rr.d"
		rm_=
		ri=0
		for o in $(${TC}ar t "$ra"); do
			if ${TC}nm "$o" 2>/dev/null | grep -q ' vk_icd'; then
				ri=$((ri + 1))
				${TC}objcopy $RS "$o" "$rr.d/$ri-$(basename "$o")"
				o=$rr.d/$ri-$(basename "$o")
			fi
			rm_="$rm_ $o"
		done
		${TC}ar rcsT "$rr" $rm_
	else
		${TC}objcopy $RS "$ra" "$rr"
	fi
	echo "$rr"
}

# kit_build PILOTE NOM : le kit NOM (vkkit, vkkitnv) du pilote PILOTE (anv, nvk) -> $OUT/NOM/NOM.so, NOM.elf, gen/
kit_build () {
	kd=$1 kn=$2
	kv=$OUT/$kd
	kk=$OUT/$kn
	ku=$(echo "$kn" | tr a-z A-Z)
	kc=$(echo "$kn" | sed 's/^vkkit/VkKit/; s/nv$/Nv/')
	[ -f "$kv/whole.txt" ] || { echo "build-vkkit-pc.sh : d'abord sh tools/mesa/build-$kd.sh" >&2; exit 1; }
	# les objets du pilote lies au kit en plus des archives (anv : le faux libdrm et son identite ; NVK : le libdrm
	# vide et son identite)
	case $kd in
	nvk) kobjs=$(cat "$kv/objs.txt" 2>/dev/null || echo "$kv/korin_nvk_id.o $kv/korin_nodrm.o") ;;
	*) kobjs=$(cat "$kv/objs.txt" 2>/dev/null || echo "$kv/korin_i915.o $kv/korin_vk_id.o") ;;
	esac
	kwhole=$(cat "$kv/whole.txt")
	klibs=$(cat "$kv/libs.txt")
	mkdir -p "$kk/src" "$kk/gen"
	# les sources du kit : celles de GlKit, renommees (le chargeur sans GL : KIT_NO_GLAPI). La zone par thread du
	# programme pour le kit : 1 Ko (anv en demande plus que Mesa GL)
	for f in glkit.c glkit_x86_64.S glkit_x86_64.ld finish.py host/glkit_host.c host/glkit_lazy_x86_64.S; do
		n=$(basename "$f" | sed "s/glkit/$kn/")
		sed -e "s/glkit/$kn/g" -e "s/GLKIT/$ku/g" -e "s/GlKit/$kc/g" "$G/$f" > "$kk/src/$n"
	done
	sed -i "s/^#define ${ku}_TLS_AREA 256\b.*/#define ${ku}_TLS_AREA $TLSA		\/* (anv et NVK : plus que GL) *\//" \
		"$kk/src/${kn}_host.c"
	grep -q "${ku}_TLS_AREA $TLSA" "$kk/src/${kn}_host.c" || { echo "build-vkkit-pc.sh : ${ku}_TLS_AREA pas trouve" >&2; exit 1; }
	kextra=
	if [ "$kn" = vkkit ]; then
		# vkkit.so : le chargeur de Vulkan devant anv. Les vk_icd* d'anv (anv_instance.c, vk_instance.c du runtime)
		# renommes anv_icd* dans des copies des archives qui les nomment ; le chargeur les appelle par ce nom
		mkdir -p "$kk/ren"
		RS="--redefine-sym vk_icdGetInstanceProcAddr=anv_icdGetInstanceProcAddr"
		RS="$RS --redefine-sym vk_icdNegotiateLoaderICDInterfaceVersion=anv_icdNegotiateLoaderICDInterfaceVersion"
		RS="$RS --redefine-sym vk_icdGetPhysicalDeviceProcAddr=anv_icdGetPhysicalDeviceProcAddr"
		nw= nl=
		for a in $kwhole; do nw="$nw $(ren_ar "$a")"; done
		for a in $klibs; do nl="$nl $(ren_ar "$a")"; done
		kwhole=$nw klibs=$nl
		# (le chargeur : vkloader.c et ses tables, produites par gen_loader.py depuis vulkan_core.h)
		python3 -I "$M/vkkit/gen_loader.py" "$SRC/include/vulkan/vulkan_core.h" "$kk/gen/vkloader_gen.h"
		${TC}gcc -specs=$POSIX/lib/posix.specs $CF -Wall -I"$SRC/include" -I"$kk/gen" -c "$M/vkkit/vkloader.c" \
			-o "$kk/vkloader.o"
		kextra=$kk/vkloader.o
	fi
	{ echo "{ global:"; for e in $EXPORTS; do echo "$e;"; done; echo "kit_table;"; echo "local: *; };"; } > "$kk/$kn.ver"
	ku_=
	for e in $EXPORTS; do ku_="$ku_ -u $e"; done
	klink () {	# $1 : taille, $2 : alignement de la zone par thread du kit
		${TC}gcc $CF -DKIT_NO_GLAPI -D${ku}_TLS_SIZE=$1 -D${ku}_TLS_ALIGN=$2 -c "$kk/src/$kn.c" -o "$kk/$kn.o"
		${TC}gcc -c "$kk/src/${kn}_x86_64.S" -o "$kk/${kn}_s.o"
		${TC}ld -shared --gc-sections -z now --hash-style=sysv -z max-page-size=0x1000 -z noexecstack \
			-T "$kk/src/${kn}_x86_64.ld" --version-script="$kk/$kn.ver" -u kit_table $ku_ -o "$kk/$kn.elf" \
			"$kk/${kn}_s.o" "$kk/$kn.o" $kextra $kobjs --whole-archive $kwhole --no-whole-archive \
			--start-group $klibs --end-group 2> "$kk/link.log" \
			|| { grep -v warning "$kk/link.log" | head -20; exit 1; }
		${TC}strip --strip-all -o "$kk/$kn.strip" "$kk/$kn.elf"
		python3 "$kk/src/finish.py" "$kk/$kn.strip" "$kk/$kn.so" "$kk/gen"
	}
	klink "$TLSA" 64		# (premier passage : les besoins par thread ne sont connus qu'apres)
	read kts kta < "$kk/gen/tls.txt"
	[ "$kts" -le "$TLSA" ] || { echo "build-vkkit-pc.sh : $kd veut $kts octets par thread, libvkkit.a en a $TLSA (VKKIT_TLS)" >&2; exit 1; }
	klink "$kts" "$kta"
	cp "$kk/$kn.so" "$PM/sdroot/lib/$kn.so"
}

if [ "$DRV" = nvk ]; then
	kit_build nvk vkkitnv
	ls -l "$PM/sdroot/lib/vkkitnv.so"
	exit 0
fi
[ "$DRV" = anv ] || { echo "build-vkkit-pc.sh : VKKIT_DRIVER=$DRV inconnu (anv, nvk ; lavapipe : build-lvp.sh)" >&2; exit 1; }
# le kit de NVK d'abord (ses imports vont dans libvkkit.a), s'il est construit
NV=
if [ "${VKKIT_NO_NVK:-0}" != 1 ] && [ -f "$OUT/nvk/whole.txt" ]; then
	kit_build nvk vkkitnv
	NV=$OUT/vkkitnv/vkkitnv.strip
fi
kit_build anv vkkit
K=$OUT/vkkit
# libvkkit.a : la zone par thread doit tenir les deux kits, vkkitnv juste apres vkkit (vkkit.c, vkkit_sub_area)
read TS TA < "$K/gen/tls.txt"
if [ -n "$NV" ]; then
	read NTS NTA < "$OUT/vkkitnv/gen/tls.txt"
	NEED=$(( (TS + 63) / 64 * 64 + NTS ))
	[ "$NEED" -le "$TLSA" ] || { echo "build-vkkit-pc.sh : vkkit et vkkitnv veulent $NEED octets par thread, libvkkit.a en a $TLSA (VKKIT_TLS)" >&2; exit 1; }
	# les imports des deux kits (un programme relie a cette libvkkit.a donne aussi ce dont NVK a besoin)
	python3 "$K/src/finish.py" "$K/vkkit.strip" "$K/vkkit.so" "$K/gen" "$NV"
	cmp -s "$K/vkkit.so" "$PM/sdroot/lib/vkkit.so" || { echo "build-vkkit-pc.sh : vkkit.so change par finish.py" >&2; exit 1; }
fi

# libvkkit.a : relais, chargeur du kit, imports, chargeur Vulkan minimal
HF="-specs=$POSIX/lib/posix.specs -O2 -g0 -fno-builtin"
${TC}gcc $HF -c "$K/src/vkkit_host.c" -o "$K/vkkit_host.o"
${TC}gcc $HF -w -c "$K/gen/vkkit_imports.c" -o "$K/vkkit_imports.o"
${TC}gcc -c "$K/src/vkkit_lazy_x86_64.S" -o "$K/vkkit_lazy.o"
${TC}gcc -c "$K/gen/vkkit_stubs.S" -o "$K/vkkit_stubs.o"
${TC}gcc $HF -I"$SRC/include" -c "$M/vkkit/vkkit_loader.c" -o "$K/vkkit_loader.o"
# les trampolines de toutes les fonctions de vulkan_core.h (programmes qui appellent Vulkan en direct : Blender),
# une section par fonction : --gc-sections ne garde que celles qu'un programme appelle
python3 -I "$M/vkkit/gen_protos.py" "$SRC/include/vulkan/vulkan_core.h" "$K/gen/vkkit_protos.c"
${TC}gcc $HF -ffunction-sections -fdata-sections -I"$SRC/include" -c "$K/gen/vkkit_protos.c" -o "$K/vkkit_protos.o"
rm -f "$PM/lib/libvkkit.a"
${TC}ar rcsD "$PM/lib/libvkkit.a" "$K/vkkit_stubs.o" "$K/vkkit_lazy.o" "$K/vkkit_host.o" "$K/vkkit_imports.o" \
	"$K/vkkit_loader.o" "$K/vkkit_protos.o"
# les en-tetes pour les programmes (ceux de Mesa, la meme version que le pilote)
cp "$SRC"/include/vulkan/*.h "$PM/include/vulkan/"
cp -r "$SRC/include/vk_video" "$PM/include/" 2>/dev/null || true
cp "$M/vkkit/include/vulkan/vulkan_korin.h" "$PM/include/vulkan/"
ls -l "$PM/sdroot/lib/vkkit.so" "$PM/lib/libvkkit.a"
[ -z "$NV" ] || ls -l "$PM/sdroot/lib/vkkitnv.so"

# vktest lie au kit (et a UIKit : vktest --win)
${TC}gcc -specs=$POSIX/lib/posix.specs -O2 -DVKTEST_KIT -I"$PM/include" -I"$PCG/include/kits" -I"$M/anv" \
	-I"$ARMPI_ROOT/src/kits/uikit/include" -c "$M/anv/vktest.c" -o "$K/vktest.o"
${TC}g++ -specs=$POSIX/lib/posix.specs -Wl,--gc-sections "$K/vktest.o" "$PM/lib/libvkkit.a" "$PCG/lib/libuikit.a" \
	-o "$K/vktestk"
${TC}strip -o "$PM/sdroot/bin/vktest" "$K/vktestk"
ls -l "$PM/sdroot/bin/vktest"
