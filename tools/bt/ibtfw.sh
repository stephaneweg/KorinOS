#!/bin/sh
# Micrologiciel Bluetooth Intel (AX201 du ZBook : ibt-19-*) depuis linux-firmware, pour btd (docs/BLUETOOTH.md).
# JAMAIS LANCÉ (22/12/2026) : un téléchargement, à faire avec l'accord de qui construit ; la licence de
# redistribution (LICENCE.ibt_firmware de linux-firmware) n'a pas été lue : ne pas mettre ces fichiers dans un
# paquet publié avant de l'avoir lue (le paquet peut aussi les faire télécharger à l'installation : « fetch »,
# docs/PAQUETS.md). Les sommes SHA-256 ne sont pas encore connues : le script les affiche, à vérifier puis à écrire ici.
#
#   sh tools/bt/ibtfw.sh ibt-19-0-4     (le nom que donne « btperiph status » ou le journal de btd)
# Range firmware/pc/intel/<nom>.sfi et .ddc ; à copier dans /lib/firmware/intel/ de Korin.
set -e
cd "$(dirname "$0")/../.."
case "$1" in
ibt-[0-9]*-[0-9]*-[0-9]*) ;;
*) echo "usage : sh tools/bt/ibtfw.sh ibt-19-<rév. matérielle>-<rév. micrologiciel>" >&2; exit 2 ;;
esac
URL=https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git/plain/intel
D=firmware/pc/intel
mkdir -p "$D"
for ext in sfi ddc; do
	F=$D/$1.$ext
	curl -fL --retry 3 -o "$F.part" "$URL/$1.$ext?h=main"
	mv "$F.part" "$F"
	echo "$F : $(wc -c <"$F") octets, sha256 $(sha256sum "$F" | cut -d' ' -f1)"
done
curl -fL --retry 3 -o "$D/LICENCE.ibt_firmware" "https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git/plain/LICENCE.ibt_firmware?h=main"
echo "licence : $D/LICENCE.ibt_firmware (à lire avant toute redistribution)"
