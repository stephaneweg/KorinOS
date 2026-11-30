#!/bin/sh
# llamacpp/build-cross.sh : llama.cpp pour Korin PC, construit en croise DANS WSL (chaine x86_64-onyx-elf), avec le
# backend Vulkan de ggml sur VkKit (la NVIDIA par NVK, l'Intel par anv) : tools/llamacpp/README.md, « Vulkan ».
# A lancer depuis la racine du depot, dans WSL, apres tools/mesa/build-nvk.sh (libvkkit.a qui connait les deux kits) :
#     sh tools/llamacpp/build-cross.sh
# Produit l'arbre du paquet llamacpp :
#   build/pc/llamacpp/tree/bin/llama-server       le serveur (API compatible OpenAI)
#   build/pc/llamacpp/tree/bin/llama-cli          le chat au terminal
#   build/pc/llamacpp/tree/bin/llama-bench        les mesures (lecture du prompt, generation)
#   build/pc/llamacpp/tree/bin/test-backend-ops   compare chaque operation du GPU a celle du processeur
#   build/pc/llamacpp/tree/bin/llama-run          le lanceur : llama-run MODELE.gguf (tools/llamacpp/llama-run)
# puis : python3 tools/pkg/pub.py llamacpp --tree build/pc/llamacpp/tree
#
# Il faut sur la machine de construction : la chaine croisee (/opt/toolchains), cmake, ninja, gcc de l'hote (pour
# vulkan-shaders-gen, que llama.cpp construit et lance pendant sa construction), glslc (apt : glslc), git.
# Les sources : llama.cpp au commit LLAMA_COMMIT avec 0001-ggml-gros-blocs-par-mmap.patch, Vulkan-Headers a la
# version des en-tetes de Mesa (VK_HEADER_VERSION de libvkkit.a) et SPIRV-Headers, dans W (~/korin-llamacpp).
# GGML_VULKAN=0 : sans Vulkan (le processeur seul, comme build.sh dans Korin).
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
HERE=$ROOT/tools/llamacpp
LLAMA_REPO=${LLAMA_REPO:-https://github.com/ggml-org/llama.cpp}
LLAMA_COMMIT=${LLAMA_COMMIT:-af5c583}          # 23/11/2026 (README.md)
VKH_REPO=https://github.com/KhronosGroup/Vulkan-Headers
SPVH_REPO=https://github.com/KhronosGroup/SPIRV-Headers
SPVH_TAG=${SPVH_TAG:-vulkan-sdk-1.4.350.0}
W=${KORIN_LLAMA:-$HOME/korin-llamacpp}
OUT=$ROOT/build/pc/llamacpp
POSIX=${POSIX:-$ROOT/build/pc/posix}
PM=$ROOT/build/pc/mesa
VULKAN=${GGML_VULKAN:-1}
n=$(nproc 2>/dev/null || echo 4)
[ "$n" -le 8 ] || n=8
JOBS=${JOBS:-$n}
say () { echo "llamacpp : $*"; }

[ -f "$POSIX/lib/posix.specs" ] || { echo "llamacpp : pas de $POSIX/lib/posix.specs (tools/pc/build.sh)" >&2; exit 1; }
if [ "$VULKAN" = 1 ]; then
	[ -f "$PM/lib/libvkkit.a" ] || { echo "llamacpp : pas de libvkkit.a (sh tools/mesa/build-nvk.sh)" >&2; exit 1; }
	command -v glslc >/dev/null || { echo "llamacpp : pas de glslc (sudo apt install glslc)" >&2; exit 1; }
fi
mkdir -p "$W"
D=$W/deps

# les sources de llama.cpp
S=$W/llama.cpp
if [ ! -d "$S/.git" ]; then
	say "recuperation de $LLAMA_REPO"
	git clone -q --filter=blob:none --no-checkout "$LLAMA_REPO" "$S"
fi
git -C "$S" cat-file -e "$LLAMA_COMMIT^{commit}" 2>/dev/null || git -C "$S" fetch -q origin
say "commit $LLAMA_COMMIT"
git -C "$S" checkout -q -f "$LLAMA_COMMIT"
git -C "$S" apply "$HERE/0001-ggml-gros-blocs-par-mmap.patch"

VKOPT="-DGGML_VULKAN=OFF"
if [ "$VULKAN" = 1 ]; then
	# Vulkan-Headers (vulkan.hpp, que ggml-vulkan prend) a la version des en-tetes du pilote (ceux de Mesa)
	VKV=$(sed -n 's/^#define VK_HEADER_VERSION \([0-9]*\).*/\1/p' "$PM/include/vulkan/vulkan_core.h")
	VKH=$W/Vulkan-Headers-$VKV
	if [ ! -f "$D/.vkh-$VKV" ]; then
		say "Vulkan-Headers v1.4.$VKV"
		rm -rf "$VKH"
		git clone -q --depth 1 --branch "v1.4.$VKV" "$VKH_REPO" "$VKH"
		cmake -S "$VKH" -B "$W/obj-vkh" -DCMAKE_INSTALL_PREFIX="$D" -DVULKAN_HEADERS_ENABLE_MODULE=OFF >/dev/null
		cmake --install "$W/obj-vkh" >/dev/null
		touch "$D/.vkh-$VKV"
	fi
	# SPIRV-Headers (en-tetes seulement, pour find_package de ggml-vulkan)
	if [ ! -f "$D/.spvh" ]; then
		say "SPIRV-Headers $SPVH_TAG"
		rm -rf "$W/SPIRV-Headers"
		git clone -q --depth 1 --branch "$SPVH_TAG" "$SPVH_REPO" "$W/SPIRV-Headers"
		cmake -S "$W/SPIRV-Headers" -B "$W/obj-spvh" -DCMAKE_INSTALL_PREFIX="$D" -DSPIRV_HEADERS_ENABLE_TESTS=OFF >/dev/null
		cmake --install "$W/obj-spvh" >/dev/null
		touch "$D/.spvh"
	fi
	# vulkan_korin.h (surfaces de Korin) n'est pas utile ici ; le reste vient de Vulkan-Headers. Le programme lie
	# libvkkit.a (vkGetInstanceProcAddr : ggml-vulkan prend tout par le chargeur dynamique de vulkan.hpp).
	VKOPT="-DGGML_VULKAN=ON -DVulkan_INCLUDE_DIR=$D/include -DVulkan_LIBRARY=$PM/lib/libvkkit.a
-DVulkan_GLSLC_EXECUTABLE=$(command -v glslc) -DSPIRV-Headers_DIR=$D/share/cmake/SPIRV-Headers"
fi

B=$W/build
[ "$VULKAN" = 1 ] || B=$W/build-cpu
say "configuration (cmake)"
KORIN_POSIX=$POSIX KORIN_LLAMA_DEPS=$D cmake -S "$S" -B "$B" -G Ninja \
	-DCMAKE_TOOLCHAIN_FILE="$HERE/korin-cross.cmake" \
	-DCMAKE_BUILD_TYPE=Release \
	-DBUILD_SHARED_LIBS=OFF -DGGML_STATIC=ON -DGGML_BACKEND_DL=OFF \
	-DGGML_NATIVE=OFF -DGGML_CPU_ALL_VARIANTS=OFF \
	-DGGML_AVX=ON -DGGML_AVX2=ON -DGGML_FMA=ON -DGGML_F16C=ON -DGGML_BMI2=ON \
	-DGGML_OPENMP=OFF -DGGML_LTO=OFF -DGGML_CCACHE=OFF \
	-DLLAMA_OPENSSL=OFF -DLLAMA_SUBPROCESS=OFF \
	-DLLAMA_BUILD_TESTS=ON -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_BUILD_APP=OFF \
	-DLLAMA_BUILD_UI=OFF -DLLAMA_USE_PREBUILT_UI=OFF -DLLAMA_BUILD_MTMD=OFF \
	-DLLAMA_BUILD_SERVER=ON -DLLAMA_BUILD_TOOLS=ON $VKOPT >"$W/cmake.log" 2>&1 || {
	tail -40 "$W/cmake.log" >&2; exit 1; }

say "construction (ninja -j $JOBS)"
ninja -C "$B" -j "$JOBS" llama-server llama-cli llama-bench test-backend-ops

say "arbre du paquet : $OUT/tree"
rm -rf "$OUT/tree"
mkdir -p "$OUT/tree/bin"
for p in llama-server llama-cli llama-bench test-backend-ops; do
	${KORIN_TOOLCHAINS:-/opt/toolchains}/x86_64-onyx-elf-14.2/bin/x86_64-onyx-elf-strip -o "$OUT/tree/bin/$p" "$B/bin/$p"
	chmod 755 "$OUT/tree/bin/$p"
done
# llama-run : le lanceur (le modele en parametre, la NVIDIA si son service tourne)
cp "$HERE/llama-run" "$OUT/tree/bin/llama-run"
chmod 755 "$OUT/tree/bin/llama-run"
git -C "$S" rev-parse HEAD >"$OUT/commit.txt"
ls -l "$OUT/tree/bin"
say "fait"
