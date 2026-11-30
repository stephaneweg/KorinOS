#!/bin/sh
# build-nvk : les bibliotheques de NVK (le pilote Vulkan de NVIDIA de Mesa, et NAK, son compilateur en Rust) pour
# Korin PC (configure-nvk.sh), et vktest relie en statique avec NVK et son backend nvkmd_korin :
#   ~/armpi-mesa/out-x86_64/nvk/vktest     (statique, avec symboles)
#   ~/armpi-mesa/out-x86_64/nvk/nvgpufake  (le faux service, tools/nvidia/fake)
#   build/pc/mesa/sdroot/lib/vkkitnv.so     (le kit de NVK : la NVIDIA dans VkKit, build-vkkit-pc.sh)
# vktest : le GPU par le service nvgpu (sudo nvgpu start), ou a blanc (vktest --dry : NVK_KORIN_DRY, un TU117
# decrit, rien d'execute), ou sous le faux service (nvgpufake /bin/vktest). docs/etude/NVIDIA-T1200.md.
#     sh tools/mesa/build-nvk.sh
set -eu
. "$(dirname "$0")/env.sh"
TC=${KORIN_TOOLCHAINS:-/opt/toolchains}/x86_64-onyx-elf-14.2/bin/x86_64-onyx-elf-
POSIX=$ARMPI_ROOT/build/pc/posix
OUT=$A/out-x86_64
B=$OUT/build-nvk
V=$OUT/nvk
M=$ARMPI_ROOT/tools/mesa
[ -f "$B/build.ninja" ] || { echo "d'abord : sh tools/mesa/configure-nvk.sh"; exit 1; }
RK=${KORIN_RUST:-$HOME/.cache/korin-rust-x86_64}
. "$RK/env.sh"
PATH=$A/clc/bin:$A/venv/bin:$HOME/.cargo/bin:$PATH
# le backend, a jour dans la source (configure-nvk.sh l'y a mis)
for f in "$M/nvk/nvkmd_korin/nvkmd_korin.c" "$M/nvk/nvkmd_korin/nvkmd_korin.h" "$ARMPI_ROOT/src/svc/nvgpu/nvgpu_proto.h"; do
	cmp -s "$f" "$SRC/src/nouveau/vulkan/nvkmd/korin/${f##*/}" || cp "$f" "$SRC/src/nouveau/vulkan/nvkmd/korin/"
done
# les archives que meson relie dans libvulkan_nouveau.so, sauf le winsys DRM de nouveau (pas sur Korin)
LIBS_REL="src/nouveau/vulkan/libnvk.a
src/nouveau/compiler/libnak.a src/nouveau/compiler/libnak_rs.a src/compiler/rust/libcompiler_bindings.a
src/compiler/rust/libcompiler_c_helpers.a src/nouveau/headers/libnvidia_headers_c.a
src/nouveau/nil/libnil.a src/nouveau/nil/liblibnil_format_table.a src/nouveau/cubin/libnouveau_cubin.a
src/nouveau/mme/libnouveau_mme.a src/compiler/nir/libnir.a src/compiler/libcompiler.a src/compiler/spirv/libvtn.a
src/vulkan/util/libvulkan_util.a src/util/libmesa_util.a src/util/libmesa_util_clflush.a
src/util/libmesa_util_clflushopt.a src/util/libmesa_util_simd.a src/util/blake3/libblake3.a
src/c11/impl/libmesa_util_c11.a src/util/libxmlconfig.a"
cd "$B"
ninja -j "$JOBS" $LIBS_REL
mkdir -p "$V"
# l'identite de NVK (korin-nvk.patch, nvk_CreateInstance : pas de build-id lisible ici) : le sha1 des archives,
# pour ses UUID et son cache de shaders ; un NVK change donne un autre cache
ID=$(cat $LIBS_REL | sha1sum | cut -c1-40)
printf 'const char korin_nvk_id[] = "%s";\n' "$ID" > "$V/korin_nvk_id.c"
${TC}gcc -O2 -fPIC -c "$V/korin_nvk_id.c" -o "$V/korin_nvk_id.o"
# le libdrm vide (NVK seul ; avec anv, son faux libdrm a la place)
${TC}gcc -specs=$POSIX/lib/posix.specs -O2 -fPIC -Wall -I"$M/libdrm-pc" -I"$SRC/include/drm-uapi" -c "$M/nvk/korin_nodrm.c" -o "$V/korin_nodrm.o"
${TC}gcc -specs=$POSIX/lib/posix.specs -O2 -DVKTEST_STATIC -DVKTEST_NVK -I"$SRC/include" -I"$M/vkkit/include" \
	-I"$M/anv" -c "$M/anv/vktest.c" -o "$V/vktest.o"
# les tables d'entrees de Vulkan citent leurs fonctions par des references faibles, qui ne tirent pas un membre
# d'archive : NVK en entier (avec le runtime de Vulkan qu'il contient, comme link_whole pour libvulkan_nouveau.so)
WA="$B/src/nouveau/vulkan/libnvk.a"
LIBS=""
for a in $LIBS_REL; do
	[ "$a" = src/nouveau/vulkan/libnvk.a ] || LIBS="$LIBS $B/$a"
done
LIBS="$LIBS $(cat "$OUT/libelf.txt")"
[ -f "$OUT/zlib.txt" ] && LIBS="$LIBS $(cat "$OUT/zlib.txt")"
# (pour le kit de NVK, build-vkkit-pc.sh : les archives prises en entier, puis les autres, et nos objets)
echo "$WA" > "$V/whole.txt"
echo "$LIBS" > "$V/libs.txt"
echo "$V/korin_nvk_id.o $V/korin_nodrm.o" > "$V/objs.txt"
if ! ${TC}g++ -specs=$POSIX/lib/posix.specs -Wl,--gc-sections "$V/vktest.o" -Wl,--whole-archive $WA \
	-Wl,--no-whole-archive -Wl,--start-group "$V/korin_nvk_id.o" "$V/korin_nodrm.o" $LIBS -lm -Wl,--end-group \
	-o "$V/vktest" 2> "$V/link.log"; then
	grep -E "undefined reference|multiple definition" "$V/link.log" | sed 's/.*\(undefined reference to\|multiple definition of\)//' |
		sort | uniq -c | sort -rn | head -60
	tail -3 "$V/link.log"
	exit 1
fi
ls -l "$V/vktest"
# le faux service nvgpu (tools/nvidia/fake) : le protocole du service sans le GPU, pour essayer vktest et NVK
# sous QEMU (« nvgpufake /bin/vktest »)
${TC}gcc -specs=$POSIX/lib/posix.specs -O2 -Wall -I"$ARMPI_ROOT/src/svc/nvgpu" \
	"$ARMPI_ROOT/tools/nvidia/fake/nvgpufake.c" -o "$V/nvgpufake" -lpthread
ls -l "$V/nvgpufake"
# le kit de NVK (/lib/vkkitnv.so, que le chargeur de VkKit lie au process) ; et VkKit a nouveau si anv est construit
# (libvkkit.a donne au kit de NVK ce qu'il prend au programme)
if [ -f "$OUT/anv/whole.txt" ]; then sh "$M/build-vkkit-pc.sh"; else VKKIT_DRIVER=nvk sh "$M/build-vkkit-pc.sh"; fi
