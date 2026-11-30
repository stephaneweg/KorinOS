#!/bin/sh
# configure-nvk : Mesa pour Korin PC (x86-64), pilote Vulkan de NVIDIA (NVK) et son compilateur NAK (Rust),
# pour le T1200 du ZBook (Turing, TU117). docs/etude/NVIDIA-T1200.md, etapes 4 et 5. Dossier a part
# (~/armpi-mesa/out-x86_64/build-nvk) : GlKit (build) et anv (build-vk) ne sont pas touches.
# Meme source, memes retouches (korin-pc.patch), meme fichier croise que configure-iris.sh, a lancer d'abord ;
# en plus :
#  - Rust : la chaine korin de tools/rust/build.sh (ARCH=x86_64), et une std construite pour la cible, rangee
#    en sysroot (~/armpi-mesa/out-x86_64/rust-sysroot) : meson appelle rustc lui-meme, sans cargo ;
#  - bindgen >= 0.71.1 (cargo install bindgen-cli --version 0.71.1 --locked), cbindgen (cargo install cbindgen
#    --locked) et le libclang de l'hote ;
#  - libelf : NVK lit les cubins par libelf ; ici une libelf minimale a nous (tools/mesa/nvk/libelf).
#     sh tools/mesa/configure-nvk.sh
set -eu
. "$(dirname "$0")/env.sh"
TC=${KORIN_TOOLCHAINS:-/opt/toolchains}/x86_64-onyx-elf-14.2/bin/x86_64-onyx-elf-
POSIX=$ARMPI_ROOT/build/pc/posix
OUT=$A/out-x86_64
P=$OUT/pc
PATH=$A/clc/bin:$HOME/.cargo/bin:$PATH
[ -f "$OUT/cross.ini" ] && [ -f "$P/libdrm.pc" ] || { echo "d'abord : sh tools/mesa/configure-iris.sh"; exit 1; }
[ -x "$A/clc/bin/mesa_clc" ] || { echo "manque mesa_clc : sh tools/mesa/build-clc.sh"; exit 1; }
RK=${KORIN_RUST:-$HOME/.cache/korin-rust-x86_64}
[ -f "$RK/env.sh" ] || { echo "manque la chaine Rust : ARCH=x86_64 bash tools/rust/build.sh"; exit 1; }
. "$RK/env.sh"
command -v bindgen >/dev/null || { echo "manque bindgen : cargo install bindgen-cli --version 0.71.1 --locked"; exit 1; }
JSON=$ARMPI_ROOT/tools/rust/x86_64-unknown-korin.json
RS=$OUT/rust-sysroot
RT=$OUT/rust-target
# la cible par son nom (RUST_TARGET_PATH) et non par le chemin du .json : meson passe aussi la cible de rustc a
# clang pour bindgen, qui ne lit pas un .json ; et une std construite par chemin ne sert pas a une cible nommee
mkdir -p "$RT"
cp "$JSON" "$RT/"
# la std de la cible, en sysroot : construite une fois par cargo (build-std), ses .rlib rangees
if ! cmp -s "$JSON" "$RS/target.json"; then
	D=$OUT/rust-std
	rm -rf "$D" "$RS"
	mkdir -p "$D/src"
	printf '[package]\nname = "korinstd"\nversion = "0.1.0"\nedition = "2021"\n[lib]\npath = "src/lib.rs"\n' > "$D/Cargo.toml"
	echo 'pub fn n() -> usize { std::env::args().count() }' > "$D/src/lib.rs"
	(cd "$D" && RUSTFLAGS=-Zunstable-options RUST_TARGET_PATH=$RT \
		cargo +korin build --release -Zbuild-std=std,panic_unwind --target x86_64-unknown-korin)
	mkdir -p "$RS/lib/rustlib/x86_64-unknown-korin/lib"
	cp "$D"/target/x86_64-unknown-korin/release/deps/lib*.rlib "$RS/lib/rustlib/x86_64-unknown-korin/lib/"
	rm -f "$RS"/lib/rustlib/x86_64-unknown-korin/lib/libkorinstd-*
	cp "$JSON" "$RS/target.json"
fi
# la libelf minimale, en -fPIC comme le reste du kit
L=$OUT/libelf
rm -rf "$L"
mkdir -p "$L/include"
${TC}gcc -specs="$POSIX/lib/posix.specs" -O2 -fPIC -fvisibility=hidden -Wall \
	-c "$ARMPI_ROOT/tools/mesa/nvk/libelf/libelf.c" -o "$L/libelf.o"
${TC}ar rcs "$L/libelf.a" "$L/libelf.o"
cp "$ARMPI_ROOT/tools/mesa/nvk/libelf/libelf.h" "$L/include/"
printf 'Name: libelf\nDescription: libelf minimale de Korin\nVersion: 0.191\nLibs: %s/libelf.a\nCflags: -I%s/include\n' \
	"$L" "$L" > "$P/libelf.pc"
echo "$L/libelf.a" > "$OUT/libelf.txt"
# le fichier croise de configure-iris.sh, plus rustc pour la cible
RUSTC=$(rustup which --toolchain korin rustc)
# l'editeur de liens de rustc (un nom sans « ld », que rustc prendrait pour ld) : le gcc croise, avec posix.specs une seule fois (meson l'ajoute parfois)
cat > "$OUT/korin-rust-cc" <<LD
#!/bin/sh
case " \$* " in *posix.specs*) exec ${TC}gcc "\$@" ;; esac
exec ${TC}gcc -specs=$POSIX/lib/posix.specs "\$@"
LD
chmod +x "$OUT/korin-rust-cc"
# rustc par un enrobage : la cible nommee, la std ci-dessus
cat > "$OUT/korin-rustc" <<RC
#!/bin/sh
export RUST_TARGET_PATH=$RT RUSTC_BOOTSTRAP=1
exec $RUSTC -Zunstable-options --sysroot $RS "\$@"
RC
chmod +x "$OUT/korin-rustc"
{
	echo '[binaries]'
	echo "rust = ['$OUT/korin-rustc', '--target', 'x86_64-unknown-korin']"
	echo "rust_ld = '$OUT/korin-rust-cc'"
	# bindgen (clang de l'hote) : les en-tetes de la libposix et de newlib, pas ceux de l'hote
	BG="'-nostdlibinc', '-isystem', '$POSIX/include', '-isystem', '${TC%/bin/*}/x86_64-onyx-elf/include'"
	BG="$BG, '-DFD_SETSIZE=1024', '-D__unix__=1', '-D__unix=1', '-D__armpi__=1', '-D_GNU_SOURCE'"
	BG="$BG, '-include', '$ARMPI_ROOT/tools/mesa/libdrm-pc/korin_pre.h'"
	grep -v '^\[binaries\]' "$OUT/cross.ini" | sed "s|^\[properties\]|[properties]\nbindgen_clang_arguments = [$BG]|"
} > "$OUT/cross-nvk.ini"
PATCH=$ARMPI_ROOT/tools/mesa/korin-pc.patch
git -C "$SRC" apply --check -R "$PATCH" 2>/dev/null || git -C "$SRC" apply "$PATCH"
cp "$ARMPI_ROOT/tools/mesa/wsi/wsi_common_korin.c" "$SRC/src/vulkan/wsi/"
# NVK sur Korin : korin-nvk.patch (le backend choisi, l'enumeration sans DRM, l'identite korin_nvk_id) et le
# backend lui-meme (tools/mesa/nvk/nvkmd_korin, et le protocole du service : src/svc/nvgpu/nvgpu_proto.h),
# copies dans la source
NPATCH=$ARMPI_ROOT/tools/mesa/korin-nvk.patch
# (une version plus ancienne de la retouche deja appliquee : src/nouveau remis tel quel d'abord ; seule
# korin-nvk.patch y touche, korin-pc.patch non)
if ! git -C "$SRC" apply --check -R "$NPATCH" 2>/dev/null; then
	git -C "$SRC" apply --check "$NPATCH" 2>/dev/null || git -C "$SRC" checkout -- src/nouveau
	git -C "$SRC" apply "$NPATCH"
fi
mkdir -p "$SRC/src/nouveau/vulkan/nvkmd/korin"
cp "$ARMPI_ROOT"/tools/mesa/nvk/nvkmd_korin/nvkmd_korin.[ch] "$ARMPI_ROOT/src/svc/nvgpu/nvgpu_proto.h" \
	"$SRC/src/nouveau/vulkan/nvkmd/korin/"
if [ -f "$P/zlib.pc" ]; then CACHE="-Dshader-cache=enabled -Dzlib=enabled"; else CACHE="-Dshader-cache=disabled -Dzlib=disabled"; fi
rm -rf "$OUT/build-nvk"
cd "$SRC"
PKG_CONFIG_LIBDIR="$P" meson setup "$OUT/build-nvk" --cross-file "$OUT/cross-nvk.ini" \
	--buildtype=release -Db_ndebug=true --default-library=static \
	-Dplatforms= -Dgallium-drivers= -Dvulkan-drivers=nouveau -Dgallium-va=disabled \
	-Dopengl=false -Dgles1=disabled -Dgles2=disabled -Dglx=disabled -Degl=disabled -Dgbm=disabled \
	-Dllvm=disabled $CACHE -Dzstd=disabled -Dexpat=disabled -Dxmlconfig=disabled \
	-Dvalgrind=disabled -Dlibunwind=disabled -Dlmsensors=disabled -Dbuild-tests=false \
	-Dglvnd=disabled -Dtools= -Dperfetto=false -Dvulkan-layers= \
	-Dmesa-clc=system -Dspirv-tools=disabled "$@"
