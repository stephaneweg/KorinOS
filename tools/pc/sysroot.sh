#!/bin/sh
# Arbre système du PC (docs/etude/PC-PILOTES.md, « Démarrage jusqu'au shell »), dans WSL :
#   build/pc/sysroot/   ce qui va à la racine de la partition KORIN OS (/ du PC), à côté de
#                       EFI/ et korin/ (le chargeur, le noyau, l'initrd : tools/pc/build.sh)
#     bin/              les commandes en C (build/bin/x86_64, tools/bin/build_c.sh) ; bash
#                       (build/pc/bash/bash : ARCH=x86_64 sh tools/bash/build.sh), s'il est construit
#     sys/svc/          les services en C (build/svc/x86_64, tools/svc/build_c.sh)
#     sys/              Elegant et la session du bureau en C (build/sys/x86_64, tools/sys/build_c.sh :
#                       elegant, menubar, panel, voronoy, notifyd, clipd, clockd, agenda, stickies)
#     lib/              les kits en C (build/kits/x86_64, tools/kits/build_c.sh), comme /lib du Pi
#     etc/              de skel/sd0/etc ce qui vaut pour le PC, puis skel/pc/etc (init.txt,
#                       mounts.txt, services.txt, system.ini « shell=console », options.txt)
#     res/keyb/, res/   les dispositions de clavier (hidmanager), les fuseaux ; pour le bureau : les
#                       dictionnaires (res/lang, tools/lang/merge.py), les icônes sans application
#                       (res/icons, de tools/icons/rendered), les polices (res/fonts/, de ref/fonts)
#     home/             vide : les dossiers des utilisateurs (HOME:)
# Pas encore d'apps graphiques (/apps) ni de GCC. Installé par tools/pc/korin.ps1 install,
# essayé sous QEMU par tools/pc/mkkorindisk.py --sysroot build/pc/sysroot.
#
#   wsl sh tools/pc/sysroot.sh          (après wsl sh tools/pc/build.sh, qui construit tout)
set -e
cd "$(dirname "$0")/../.."

OUT=build/pc/sysroot
for d in build/bin/x86_64 build/svc/x86_64 build/kits/x86_64; do
	[ -d "$d" ] || { echo "absent : $d (construire d'abord : wsl sh tools/pc/build.sh)"; exit 1; }
done
# Elegant et la session du bureau (programmes de src/sys en C ; PC_QUICK=1 : déjà construits)
[ -n "$PC_QUICK" ] || sh tools/sys/build_c.sh >/dev/null
rm -rf "$OUT"
mkdir -p "$OUT/bin" "$OUT/sys/svc" "$OUT/lib" "$OUT/etc" "$OUT/res/keyb" "$OUT/res/icons" "$OUT/res/lang" 	"$OUT/home"

copy_files() { # copy_files <dossier source> <dossier cible> [motif]
	for f in "$1"/${3:-*}; do
		[ -f "$f" ] || continue
		cp "$f" "$2/"
	done
}
copy_files build/bin/x86_64 "$OUT/bin"
# les commandes d'administration dans sbin/ (docs/etude/MULTI-UTILISATEUR.md §2.9 : lancées par l'uid 0,
# avec sudo ; vfs note, puis refuse, les autres) ; preload, unload (Réglages) et pibuild (les apps de
# l'utilisateur) restent dans bin/
mkdir -p "$OUT/sbin"
for n in $(grep -v '^#' tools/sbin.txt); do
	[ -f "$OUT/bin/$n" ] && mv "$OUT/bin/$n" "$OUT/sbin/$n"
done
copy_files build/svc/x86_64 "$OUT/sys/svc"
# intelgpu aussi dans bin : lancé de là (sans droits), il parle au Terminal (start, status, stop) et y recopie les
# lignes de test et probe ; un programme de /sys lancé par bash passe par init2 et n'écrit qu'au journal
[ -f build/svc/x86_64/intelgpu ] && cp build/svc/x86_64/intelgpu "$OUT/bin/intelgpu"
# nvgpu aussi (la NVIDIA, docs/etude/NVIDIA-T1200.md : « sudo nvgpu probe », « sudo nvgpu start » au Terminal ;
# « nvgpu test » et « nvgpu status » y tournent eux-mêmes, sans droits, en clients du service)
[ -f build/svc/x86_64/nvgpu ] && cp build/svc/x86_64/nvgpu "$OUT/bin/nvgpu"
# iwl (Wi-Fi AX201, lancé à la main : docs/etude/PC-PILOTES.md « Wi-Fi AX201 ») de même, et son micrologiciel
# (firmware/pc/iwlwifi : Intel, redistribuable, LICENCE.iwlwifi_firmware à côté) dans /lib/firmware
[ -f build/svc/x86_64/iwl ] && cp build/svc/x86_64/iwl "$OUT/bin/iwl"
# acpidump (les tables ACPI dans /acpi) et i2chid (le touchpad I2C, lancé à la main) de même :
# docs/etude/TOUCHPAD-PC.md
for n in acpidump i2chid; do
	if [ -f build/svc/x86_64/$n ]; then cp build/svc/x86_64/$n "$OUT/bin/$n"; fi
done
mkdir -p "$OUT/lib/firmware"
copy_files firmware/pc/iwlwifi "$OUT/lib/firmware"
# le micrologiciel Bluetooth Intel (firmware/pc/intel : ibt-19-0-4.sfi, LICENCE.ibt-firmware à côté ;
# tools/bt/ibtfw.sh) dans /lib/firmware/intel : au paquet bluetooth, pas à pc
if [ -d firmware/pc/intel ]; then
	mkdir -p "$OUT/lib/firmware/intel"
	copy_files firmware/pc/intel "$OUT/lib/firmware/intel"
fi
# les micrologiciels de la NVIDIA (firmware/pc/nvidia : NVIDIA, redistribuables, LICENCE.nvidia à côté), avec leurs
# dossiers comme dans linux-firmware : /lib/firmware/nvidia/tu116/acr/bl.bin (nvgpu frts)
mkdir -p "$OUT/lib/firmware/nvidia/tu116/acr"
copy_files firmware/pc/nvidia "$OUT/lib/firmware/nvidia"
copy_files firmware/pc/nvidia/tu116/acr "$OUT/lib/firmware/nvidia/tu116/acr"
[ -d build/sys/x86_64 ] && copy_files build/sys/x86_64 "$OUT/sys" # (Elegant, la session)
copy_files build/kits/x86_64 "$OUT/lib" '*.so'
# bash (GNU bash 5.2.37 : ARCH=x86_64 sh tools/bash/build.sh, docs/BASH.md), s'il est construit : la
# console texte et le Terminal le prennent à la place de sh, comme sur le Pi
[ -f build/pc/bash/bash ] && cp build/pc/bash/bash "$OUT/bin/bash"
# l'hôte Linux (sh tools/linux/build.sh ; paquet linuxhost) et la commande claude (paquet claude-code : le binaire de
# Claude Code n'est jamais ici, le paquet le télécharge chez Anthropic ; docs/etude/LINUX-HOST.md)
if [ -f build/pc/linux/linuxhost ]; then
	${KORIN_TOOLCHAINS:-/opt/toolchains}/x86_64-onyx-elf-14.2/bin/x86_64-onyx-elf-strip -o "$OUT/bin/linuxhost" build/pc/linux/linuxhost
	cp src/sys/linuxhost/xdg-open src/sys/linuxhost/claude "$OUT/bin/"
	mkdir -p "$OUT/devtools/claude-code"
	cp src/sys/linuxhost/README-claude-code.txt "$OUT/devtools/claude-code/README.txt"
	# ce que Claude Code sait de Korin : les consignes « gérées » de la machine (/etc/claude-code/CLAUDE.md, lues à
	# chaque séance) et les compétences de claude-acp (/etc/claude-code/.claude/skills, chargées comme compétences de
	# la machine) ; tools/claude/home.py, comme pour /.claude-acp
	rm -rf "$OUT/etc/claude-code"
	python3 -I tools/claude/home.py "$OUT" etc/claude-code/.claude >/dev/null
	cat src/sys/linuxhost/CLAUDE-korin.md "$OUT/etc/claude-code/.claude/AGENTS.md" >"$OUT/etc/claude-code/CLAUDE.md"
	rm "$OUT/etc/claude-code/.claude/AGENTS.md"
	# le serveur MCP de Korin pour Claude Code (sh tools/mcp/build.sh ; docs/MCP-KORIN.md) : /bin/claude passe
	# /etc/claude-code/mcp.json (pas managed-mcp.json, qui exclurait les serveurs de l'utilisateur et des apps)
	[ ! -f src/sys/mcp/mcp.json ] || cp src/sys/mcp/mcp.json "$OUT/etc/claude-code/mcp.json"
fi
# korin-mcp (le serveur MCP de Korin : sh tools/mcp/build.sh), s'il est construit
[ -f build/pc/mcp/korin-mcp ] && cp build/pc/mcp/korin-mcp "$OUT/bin/korin-mcp"
# les unixtools (BusyBox : sh tools/busybox/build.sh ; paquet unixtools) : /devtools/bin
if [ -x build/pc/busybox/devtools/bin/busybox ]; then
	rm -rf "$OUT/devtools/bin"
	mkdir -p "$OUT/devtools"
	cp -r build/pc/busybox/devtools/bin "$OUT/devtools/bin"
fi
# gltest (Mesa iris et le service intelgpu : tools/mesa/build-iris.sh), s'il est construit
[ -f build/pc/mesa/sdroot/bin/gltest ] && cp build/pc/mesa/sdroot/bin/gltest "$OUT/bin/"
# GlKit du PC (Mesa iris et softpipe en kit partagé : tools/mesa/build-glkit-pc.sh), s'il est construit ; pas dans
# l'initrd (27 Mo) : AppKit le lit dans /lib au premier programme qui s'en sert
[ -f build/pc/mesa/sdroot/lib/glkit.so ] && cp build/pc/mesa/sdroot/lib/glkit.so "$OUT/lib/"
# VkKit du PC (Vulkan : anv en kit partagé, tools/mesa/build-anv.sh puis build-vkkit-pc.sh), s'il est construit ;
# comme GlKit, dans /lib et pas dans l'initrd. vktest (lié au kit) : le paquet vktest (packages-pc.ini)
[ -f build/pc/mesa/sdroot/lib/vkkit.so ] && cp build/pc/mesa/sdroot/lib/vkkit.so "$OUT/lib/"
# le kit de NVK (la NVIDIA, tools/mesa/build-nvk.sh), que le chargeur de vkkit.so lie au process s'il est là
# (docs/etude/VULKAN.md, § 5) : le paquet vkkitnv (packages-pc.ini), pas pc
[ -f build/pc/mesa/sdroot/lib/vkkitnv.so ] && cp build/pc/mesa/sdroot/lib/vkkitnv.so "$OUT/lib/"
[ -f build/pc/mesa/sdroot/bin/vktest ] && cp build/pc/mesa/sdroot/bin/vktest "$OUT/bin/"
# MediaKit du PC (WebM, Matroska, MP4 ; H.264, H.265, VP8, VP9 par FFmpeg et son assembleur x86, sur plusieurs
# cœurs ; AV1 en C : ARCH=x86_64 sh tools/mediakit/build.sh), s'il est
# construit ; dans /lib, lu par AppKit au premier programme qui s'en sert (media, mediaplayer, mediatest)
[ -f build/pc/mediakit/mediakit.so ] && cp build/pc/mediakit/mediakit.so "$OUT/lib/"

# etc : les fichiers communs qui valent pour le PC (pas ceux du Pi : initramfs.txt, preload.txt,
# startup.txt, session : celle du PC est dans skel/pc/etc, pkg dont le dépôt est celui du Pi) ; ceux du
# bureau (thème, panel, accès rapides, associations des fichiers, dock pour ses espaces de travail) ; l'exemple du
# Wi-Fi (wifi.example.txt, à copier en wifi.txt : jamais écrasé par korin.ps1) ; les autorités de https
# (ca-bundle, docs/OPENSSL.md : pkg, pkgman, llm, mail, oauthd... ; il ne venait qu'avec sysroot_git.sh,
# sysroot_webkit.sh ou sysroot_cargo.sh : une clé faite sans eux refusait tout certificat, 23/11/2026)
for n in paths.txt drivers.txt nvme.txt exec.txt termcap bash.bashrc theme.txt panel.ini places.ini fileassoc.ini 	dock.ini wifi.example.txt ca-bundle users.ini elevate.ini; do
	[ -f "skel/sd0/etc/$n" ] && cp "skel/sd0/etc/$n" "$OUT/etc/"
done
# les comptes (users.ini, elevate.ini), le coffre à secrets (keyvault/) et les fournisseurs OAuth (oauth/) : communs
# au Pi et au PC depuis le 08/12/2026 (« les mêmes OS », docs/etude/NOYAU-PI-C.md 7), dans skel/sd0/etc
for d in keyvault oauth; do
	mkdir -p "$OUT/etc/$d" && cp -r "skel/sd0/etc/$d/." "$OUT/etc/$d/"
done
cp -r skel/pc/etc/. "$OUT/etc/" # (init.txt : pour mémoire, init lit celui de l'initrd ; pkg/pkg.ini : le dépôt du PC)
# les identifiants des fournisseurs OAuth (le client Google de Korin) : hors du dépôt, dans ../korin-secrets.ini ou
# KORIN_SECRETS ; les marques @…@ de la copie remplies ici (docs/OAUTH.md)
python3 -I tools/secrets.py "$OUT/etc/oauth/providers.ini"
# la clé publique des paquets (celle du Pi : un seul signataire, docs/PAQUETS.md), pour pkg, pkgd et Logiciels
[ -f skel/sd0/etc/pkg/onyx.pub ] && cp skel/sd0/etc/pkg/onyx.pub "$OUT/etc/pkg/"
copy_files skel/sd0/res/keyb "$OUT/res/keyb"
[ -f skel/sd0/res/tz.txt ] && cp skel/sd0/res/tz.txt "$OUT/res/"
# les motifs du fond d'écran (voronoy, volet Thème : src/sys/common/wallpaper.h)
mkdir -p "$OUT/res/wallpapers" && copy_files skel/sd0/res/wallpapers "$OUT/res/wallpapers" '*.png'
# le bureau : polices, icônes sans application (comme build.ps1 : celles d'une app partent avec elle),
# dictionnaires
# les polices du système : res/fonts (27/11/2026 : plus de fonts/)
mkdir -p "$OUT/res/fonts"
copy_files ref/fonts "$OUT/res/fonts" '*.ttf'
for f in tools/icons/rendered/*.rgba; do
	[ -d "src/apps/$(basename "$f" .rgba)" ] || cp "$f" "$OUT/res/icons/"
done
python3 -I tools/lang/merge.py "$OUT/res/lang" >/dev/null
# la SoundFont General MIDI (GeneralUser GS, 32 Mo, hors de git), comme build.ps1 pour le Pi : sans elle, le synthé
# MIDI d'AudioKit (Arabesque, Cosmo Zoom, play d'un .mid) joue sur sa banque FM, d'un autre timbre (« des ressorts »)
# et parfois une octave plus bas. Prise dans $ONYX_DIR (chemin WSL ou Windows), le clone d'Onyx de
# tools/extra/fetch.sh (build/onyx), un clone voisin (../Onyx), ou la carte du Pi déjà faite.
sfdir=
for d in "${ONYX_DIR:+$(wslpath -u "$ONYX_DIR" 2>/dev/null || echo "$ONYX_DIR")/sdcard/res/soundfonts}" \
	build/onyx/sdcard/res/soundfonts ../Onyx/sdcard/res/soundfonts build/sdroot/res/soundfonts \
	build/sdcard-full/res/soundfonts; do
	[ -n "$d" ] && ls "$d"/*.sf2 >/dev/null 2>&1 && { sfdir=$d; break; }
done
if [ -n "$sfdir" ]; then
	mkdir -p "$OUT/res/soundfonts"
	copy_files "$sfdir" "$OUT/res/soundfonts"
else
	echo "attention : pas de SoundFont (ONYX_DIR, build/onyx, ../Onyx) : la musique des apps sera celle de la banque FM"
fi

n=$(find "$OUT" -type f | wc -l)
k=$(du -sk "$OUT" | cut -f1)
echo "$OUT : $n fichiers, $k Ko"

# les programmes C et C++ sur libposix (essais, OpenSSL, apps : tools/pc/sysroot_apps.sh), avec PC_APPS=1 :
# l arbre passe alors 65 Mo, la partition KORIN OS des disques de mkkorindisk.py
[ -z "${PC_APPS:-}" ] || sh tools/pc/sysroot_apps.sh "$OUT"

# les outils de développement sous /devtools (arbre unique)
sh tools/devtools_move.sh "$OUT"
