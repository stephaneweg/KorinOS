#!/bin/sh
# fetch-gsp : les micrologiciels de GSP-RM 535.113.01 pour le T1200 du ZBook (Turing TU117, docs/etude/NVIDIA-T1200.md,
# étape 2b), pris dans linux-firmware et vérifiés par leur SHA-256, rangés dans un arbre pour le paquet nvidia-gsp :
#   build/nvidia-gsp/lib/firmware/nvidia/tu116/gsp/{booter_load,booter_unload,bootloader,gsp}-535.113.01.bin
# Le TU117 prend ceux du TU116 (WHENCE : tu117 -> tu116 ; bootloader et gsp : tu116 -> tu102). Fichiers non modifiés,
# redistribuables (LICENCE.nvidia, firmware/pc/nvidia). gsp-535.113.01.bin pèse 23,7 Mo : pas dans git, dans le
# paquet nvidia-gsp. Puis : python3 tools/pkg/pub.py nvidia-gsp --new --tree build/nvidia-gsp
#     sh tools/nvidia/fetch-gsp.sh
set -eu
cd "$(dirname "$0")/../.."
URL=https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git/plain/nvidia
OUT=build/nvidia-gsp/lib/firmware/nvidia
D=$OUT/tu116/gsp
mkdir -p "$D"
get() { # get <chemin dans linux-firmware> <nom> <sha256>
	f="$D/$2"
	if [ -f "$f" ] && echo "$3  $f" | sha256sum -c --status; then return; fi
	curl -fsSL -o "$f.part" "$URL/$1"
	if ! echo "$3  $f.part" | sha256sum -c --status; then
		echo "fetch-gsp : $1 : somme SHA-256 inattendue, fichier écarté" >&2
		mv "$f.part" "$f.bad"
		exit 1
	fi
	mv "$f.part" "$f"
}
get tu116/gsp/booter_load-535.113.01.bin booter_load-535.113.01.bin aeca340bbc42f739d34a1c64c91b0176f264df5e1b8ff5a054e91d53d70a5cf8
get tu116/gsp/booter_unload-535.113.01.bin booter_unload-535.113.01.bin 3653ff42f0d64d2918e9f250bf10ee332fc9d8ab775afcfb695566e95c295acf
get tu102/gsp/bootloader-535.113.01.bin bootloader-535.113.01.bin 12e987b636c2f00fa40f42fd95097515c0817b158119c584049a37faf38f8f96
get tu102/gsp/gsp-535.113.01.bin gsp-535.113.01.bin be2c3bb39cee2c4bd6680dce9eb75b26105c576e5aaf2c82f59d11a79f103749
cp firmware/pc/nvidia/LICENCE.nvidia "$D/LICENCE.nvidia"
cat > "$D/SOURCE.txt" <<TXT
Micrologiciels de GSP-RM 535.113.01 (NVIDIA), fichiers binaires non modifiés, pour le service nvgpu de Korin OS
(T1200 du ZBook, Turing TU117 : docs/etude/NVIDIA-T1200.md, étape 2b). Licence : LICENCE.nvidia (redistribuable).
Source : https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git, nvidia/ :
  booter_load-535.113.01.bin    <- tu116/gsp/   sha256 aeca340bbc42f739d34a1c64c91b0176f264df5e1b8ff5a054e91d53d70a5cf8
  booter_unload-535.113.01.bin  <- tu116/gsp/   sha256 3653ff42f0d64d2918e9f250bf10ee332fc9d8ab775afcfb695566e95c295acf
  bootloader-535.113.01.bin     <- tu102/gsp/   sha256 12e987b636c2f00fa40f42fd95097515c0817b158119c584049a37faf38f8f96
  gsp-535.113.01.bin            <- tu102/gsp/   sha256 be2c3bb39cee2c4bd6680dce9eb75b26105c576e5aaf2c82f59d11a79f103749
(tools/nvidia/fetch-gsp.sh)
TXT
ls -l "$D"
