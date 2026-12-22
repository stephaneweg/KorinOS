#!/bin/sh
# Micrologiciel Bluetooth Intel (AX201 du ZBook : ibt-19-0-4) depuis linux-firmware, pour btd (docs/BLUETOOTH.md),
# rangé dans firmware/pc/intel/ (dans git, comme firmware/pc/iwlwifi) ; tools/pc/sysroot.sh le copie dans
# /lib/firmware/intel/, que porte le paquet bluetooth (tools/pkg/packages-pc.ini).
# Licence : LICENSES/LICENCE.ibt-firmware de linux-firmware (WHENCE : « Redistributable ») : redistribution en
# binaire, sans modification, avec l'avis de copyright et l'avertissement (LICENCE.ibt-firmware à côté), ni
# rétro-ingénierie ; lue le 22/12/2026.
# git.kernel.org refuse les clients automatiques (403) : la copie officielle de GitLab.
# Seul le .sfi : le .ddc (réglages) est facultatif, btintel garde les réglages par défaut sans lui.
#
#   sh tools/bt/ibtfw.sh ibt-19-0-4     (le nom que donne « btdev status » ou le journal de btd)
set -e
cd "$(dirname "$0")/../.."
case "$1" in
ibt-[0-9]*-[0-9]*-[0-9]*) ;;
*) echo "usage : sh tools/bt/ibtfw.sh ibt-19-<rév. matérielle>-<rév. micrologiciel>" >&2; exit 2 ;;
esac
RAW=https://gitlab.com/kernel-firmware/linux-firmware/-/raw/main
D=firmware/pc/intel
mkdir -p "$D"
get() { # get <chemin dans linux-firmware> <fichier>
	curl -fL --retry 3 -o "$2.part" "$RAW/$1"
	mv "$2.part" "$2"
	echo "$2 : $(wc -c <"$2") octets, sha256 $(sha256sum "$2" | cut -d' ' -f1)"
}
get "intel/$1.sfi" "$D/$1.sfi"
get LICENSES/LICENCE.ibt-firmware "$D/LICENCE.ibt-firmware"
