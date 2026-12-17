#!/bin/sh
# tools/pkg/publish.sh -- publier tous les paquets d'un systeme (docs/PAQUETS.md) dans le depot des paquets,
# stephaneweg/korin-package (depuis le 09/12/2026). Depuis build/sdroot/ tel que build.ps1 l'a construit (le Pi) :
#
#   1. la cle privee : $ONYX_PKG_KEY_FILE (un chemin ; jamais dans un depot, jamais dans le chat), sinon $OnyxPkgKey ou
#      $ONYX_PKG_KEY (la cle PEM elle-meme, agents du cloud : selon l'environnement, l'une ou l'autre ; une ligne acceptee : remise en PEM dans un fichier temporaire 600, efface a la fin),
#      sinon rien n'est publie ;
#   2. le clone de korin-package : $KORIN_PKG_REPO_DIR, sinon ../korin-package (a cote de KorinOS) ; clone s'il manque,
#      mis a jour (main d'origin, en avance rapide seulement) ;
#   3. build/pkgboot : ce qui va a la racine de la carte (noyaux 800x600 comme `build.ps1 sd`, modules, firmware) ;
#   4. tools/pkg/mkrepo.py --pkgrepo --bump --db : les paquets dont les fichiers ont change prennent une nouvelle version
#      (tools/pkg/versions.ini), leurs archives dans pi/ (pi/pi4/, pi/pi5/ : « model = » de packages.ini),
#      index-pi4.txt et index-pi5.txt signes, build/sdroot/var/pkg/db ;
#   5. tools/pkg/checkrepo.py sur chaque index : la signature verifiee avec la cle des cartes (etc/pkg/onyx.pub) : une
#      mauvaise cle s'arrete ici (toutes les cartes refuseraient l'index), puis chaque archive ;
#   6. un commit dans korin-package (les index, leurs .sig, pi/ ou pc/), un autre dans KorinOS (tools/pkg/versions.ini) ;
#   7. pousses seulement avec --push (korin-package puis KorinOS, sur main).
#   Les paquets release = 1 (build/pkg-release) vont, avec --push, dans la Release « packages » de KorinOS (gh) ; un
#   paquet deja dans la Release et inchange y reste cite, sans etre refait.
#
#   ONYX_PKG_KEY_FILE=/chemin/cle.pem sh tools/pkg/publish.sh [--push]
#
# Rien n'a change : rien n'est publie. MKREPO_EXTRA=--keep-unbuilt : les paquets publies mais pas construits ici
# (WebKit, .NET, bureautique...) gardent leur entree.
#
# Le PC (ARCH=x86_64 ou BOARD=pc ; docs/PAQUETS.md, « Le PC ») : depuis build/pc/sysroot (tools/pc/sysroot*.sh), le
# demarrage de build/pc/esp (korin.efi, noyau, initrd), dans pc/ et index-pc.txt (board = pc) ; les paquets de meme
# contenu que ceux du Pi (index-pi4.txt) sont cites (pi/..., arch = any), les gros vont dans la Release sous le nom
# pc-<nom>-<version>.opk. Les index du Pi ne sont pas touches.
#
#   ARCH=x86_64 ONYX_PKG_KEY_FILE=/chemin/cle.pem sh tools/pkg/publish.sh [--push]
#
# Un seul paquet, depuis son archive publiee : tools/pkg/pub.py (le chemin ordinaire).
set -e
cd "$(dirname "$0")/../.."
PUSH=0
while [ $# -gt 0 ]; do
	case "$1" in
	--push) PUSH=1 ;;
	*) echo "usage : publish.sh [--push]" >&2; exit 1 ;;
	esac
	shift
done
PKG=${KORIN_PKG_REPO_DIR:-../korin-package}
PY=python3; command -v python3 >/dev/null 2>&1 && python3 -c "import cryptography" 2>/dev/null || PY=python
PC=0; { [ "${ARCH:-}" = x86_64 ] || [ "${BOARD:-}" = pc ]; } && PC=1
export ARCH BOARD
SD=build/sdroot; REL=build/pkg-release; SYS=armpi; IDX="index-pi4.txt index-pi5.txt"; QUOI="index-pi4.txt index-pi4.sig index-pi5.txt index-pi5.sig pi"
[ $PC = 0 ] || { SD=build/pc/sysroot; REL=build/pkg-release-pc; SYS=pc; IDX=index-pc.txt; QUOI="index-pc.txt index-pc.sig pc"; }
[ -d $SD/sys ] || { echo "publish : pas de $SD construit (build.ps1 ; PC : tools/pc/sysroot*.sh)" >&2; exit 1; }
[ -f $SD/etc/pkg/onyx.pub ] || { echo "publish : pas de cle publique des cartes ($SD/etc/pkg/onyx.pub)" >&2; exit 2; }

# ---- la cle ----
[ -n "$OnyxPkgKey" ] || OnyxPkgKey=${ONYX_PKG_KEY:-}
export OnyxPkgKey
if { [ -z "$ONYX_PKG_KEY_FILE" ] || [ ! -f "$ONYX_PKG_KEY_FILE" ]; } && [ -n "$OnyxPkgKey" ]; then
	ONYX_PKG_KEY_FILE=$(mktemp); chmod 600 "$ONYX_PKG_KEY_FILE"; trap 'rm -f "$ONYX_PKG_KEY_FILE"' EXIT
	# (la variable peut tenir sur une ligne : on refait l'en-tete, le base64 en lignes de 64, la fin ; rien n'est affiche)
	$PY -I -c 'import os,re,textwrap,sys
m = re.search (r"-+BEGIN ([A-Z ]+?)-+\s*(.*?)\s*-+END", os.environ["OnyxPkgKey"], re.S)
if not m: sys.exit ("publish : OnyxPkgKey n est pas une cle PEM")
h, b = m.group (1), re.sub (r"\s", "", m.group (2))
open (sys.argv[1], "w").write ("-----BEGIN %s-----\n%s\n-----END %s-----\n" % (h, "\n".join (textwrap.wrap (b, 64)), h))' "$ONYX_PKG_KEY_FILE"
fi
if [ -z "$ONYX_PKG_KEY_FILE" ] || [ ! -f "$ONYX_PKG_KEY_FILE" ]; then
	echo "publish : pas de cle de signature (ONYX_PKG_KEY_FILE, OnyxPkgKey ou ONYX_PKG_KEY) : rien n'est publie" >&2
	exit 2
fi

# ---- le depot des paquets : korin-package ----
if [ ! -e "$PKG/.git" ]; then git clone -q https://github.com/stephaneweg/korin-package "$PKG"; fi
git -C "$PKG" config core.autocrlf false		# (Windows : l'index signe ne doit pas changer d'un octet)
git -C "$PKG" fetch -q origin
git -C "$PKG" checkout -q main 2>/dev/null || git -C "$PKG" checkout -q -b main origin/main
git -C "$PKG" merge -q --ff-only origin/main || { echo "publish : $PKG a diverge d'origin/main : a regler d'abord" >&2; exit 1; }
[ -z "$(git -C "$PKG" status --porcelain)" ] || { echo "publish : $PKG a des changements non commites : a regler d'abord" >&2; exit 1; }

# ---- ce que lit le firmware : noyaux 800x600 (comme build.ps1 sd), modules, firmware, config.txt ----
# (PC : le chargeur, le noyau et l'initrd de build/pc/esp, aux places de korin.ps1 install ; jamais boot.cfg)
if [ $PC = 1 ]; then
BOOT=build/pkgboot-pc
rm -rf "$BOOT"; mkdir -p "$BOOT/EFI/Korin" "$BOOT/korin"
cp build/pc/esp/EFI/BOOT/BOOTX64.EFI "$BOOT/EFI/Korin/korin.efi"
cp build/pc/esp/korin/kernel.elf build/pc/esp/korin/initrd.tar "$BOOT/korin/"
else
BOOT=build/pkgboot
rm -rf "$BOOT"; mkdir -p "$BOOT"
# le noyau commun en C, à 800 x 600 (build/pi/card, comme build.ps1 sd ; docs/etude/NOYAU-PI-C.md : le noyau asm
# sera retiré) ; une autre taille vient de « ecran= » dans /etc/options.txt
sh tools/pi/kernel.sh >/dev/null
cp build/pi/card/kernel8.img build/pi/card/kernel_2712.img "$BOOT/"
cp build/modules/*.mod "$BOOT/"
cp firmware/start4.elf firmware/fixup4.dat firmware/*.dtb boot/config.txt "$BOOT/"
mkdir -p "$BOOT/overlays"; cp firmware/overlays/* "$BOOT/overlays/"	# Pi 5 (firmware de l'EEPROM)
fi

# ---- les paquets ----
$PY tools/pkg/mkrepo.py --boot "$BOOT" --pkgrepo "$PKG" --key "$ONYX_PKG_KEY_FILE" --db --bump ${MKREPO_EXTRA:-}

# ---- la signature avec la cle des cartes, puis l'essai des archives (chaque index) ----
for i in $IDX; do $PY tools/pkg/checkrepo.py "$PKG" $SD/etc/pkg/onyx.pub $i --release-absent-ok; done

# ---- les gros paquets (release = 1) : dans la Release « packages », avant l'index qui les nomme ----
if [ $PUSH = 1 ] && ls "$REL"/*.opk >/dev/null 2>&1; then
	gh release view packages -R stephaneweg/KorinOS >/dev/null 2>&1 || 		gh release create packages -R stephaneweg/KorinOS --title "Paquets" --notes "Les gros paquets de Korin OS (packages.ini : release = 1), nommés par les index signés de stephaneweg/korin-package." >/dev/null
	# (nom et empreinte : une archive refaite sans changer de version garde son nom ; une autre empreinte la remplace,
	#  sinon l'index signe nomme un fichier que pkg refuse : « archive differente de l'index »)
	DEJA=$(gh release view packages -R stephaneweg/KorinOS --json assets -q '.assets[] | .name + " " + (.digest // "")')
	for f in "$REL"/*.opk; do
		n=$(basename "$f")
		d=$(echo "$DEJA" | grep "^$n " | cut -d' ' -f2)
		if [ -z "$d" ] && ! echo "$DEJA" | grep -q "^$n "; then
			gh release upload packages -R stephaneweg/KorinOS "$f"
		elif [ "$d" != "sha256:$(sha256sum "$f" | cut -c1-64)" ]; then
			gh release upload packages -R stephaneweg/KorinOS "$f" --clobber
		fi
	done
	echo "publish : gros paquets dans la Release packages"
fi

# ---- la sortie : un commit dans korin-package, un autre dans KorinOS (versions.ini) ----
HEAD=$(git rev-parse --short HEAD)
ME=$(git config user.name || echo Korin); MAIL=$(git config user.email || echo korin@localhost)
FIRST=$(echo $IDX | cut -d' ' -f1)
if [ -n "$(git -C "$PKG" status --porcelain -- $QUOI)" ]; then
	V=$(grep -A2 "^\[$SYS\]" "$PKG/$FIRST" | sed -n 's/^version = //p')
	T="Paquets"; [ $PC = 0 ] || T="Paquets PC"
	(cd "$PKG" && git add -A -- $QUOI &&
	 git -c user.name="$ME" -c user.email="$MAIL" commit -q -m "$T : $SYS $V ($(grep -c '^file = ' $FIRST) paquets), depuis KorinOS $HEAD" -- $QUOI)
	KP=$(git -C "$PKG" rev-parse --short HEAD)
	if [ -n "$(git status --porcelain -- tools/pkg/versions.ini)" ]; then
		git -c user.name="$ME" -c user.email="$MAIL" commit -q -m "Paquets : versions de $SYS $V (korin-package $KP)" -- tools/pkg/versions.ini
	fi
	if [ $PUSH = 1 ]; then
		git -C "$PKG" push -q origin HEAD:main && echo "publish : pousse sur stephaneweg/korin-package ($KP)"
		git push -q origin HEAD:main && echo "publish : versions.ini pousse sur stephaneweg/KorinOS" ||
			echo "publish : versions.ini commite mais PAS pousse (main a avance ? git fetch, fusion, git push origin HEAD:main)" >&2
	else echo "publish : commite dans $PKG et ici, PAS pousse (--push pour pousser)"; fi
else
	echo "publish : rien n'a change dans le depot des paquets"
fi
