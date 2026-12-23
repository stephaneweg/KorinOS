---
name: armpi-paquets
description: "Gestionnaire de paquets d'ARMPI (1/11/2026) : pkg, pkgd, pkgman, depot onyx-packages/armpi, publish = 0, comment publier"
metadata:
  node_type: memory
  type: project
  originSessionId: 7fc97ae2-2e97-4ea4-870b-1c00d2b2f6f2
  modified: 2026-11-01T23:35:40.851Z
---

**Règle de l'utilisateur (21/11/2026) : avant chaque publication, `git fetch origin main` et regarder ce qui a changé**
(`git log HEAD..origin/main`, l'index `packages/pc/index.txt`) : d'autres sessions publient en parallèle (pc, rust, apps).
Fusionner main d'abord, puis bâtir sur la dernière version publiée. Le niveau d'ABI du système est `etc/pkg/abi` du
paquet pc (la somme des tables des kits de lib/) : `pub.py pc` le refait désormais, comme l'initrd (pc .80 disait 626 avec
des kits à 628 ; korinstudio, abi >= 628, refusait de s'installer ; corrigé par .81). (pour `pc` : vérifier les kits de `lib/` et de
`korin/initrd.tar`, ne rien écraser de ce qu'une autre session a publié) ; pousser sur origin/main juste après.

**Depuis le 09/12/2026 : dépôt korin-package, voir armpi-korin-package.md ; ce qui suit sur packages/ de KorinOS est l'historique.**

Port du gestionnaire d'Onyx : `src/lib/pkg/pkglib.h`, `/bin/pkg`, `src/sys/pkgd`, `src/apps/pkgman`, `tools/pkg/`, doc `docs/PAQUETS.md`. Depot : `https://stephaneweg.github.io/onyx-packages/armpi` (sous-dossier `armpi` de stephaneweg/onyx-packages, clone local `C:\Projects\onyx-packages`), board = armpi. Cle privee : `C:\Projects\onyx_pkg-key.pem.txt` (la meme qu'Onyx, verifie) ; ne jamais l'afficher.

Publier (depuis la racine, apres `tools/gcc/kits.sh`, `tools/office/build.sh`, `tools/pkg/build.sh`, `build.ps1`) :
`ONYX_PACKAGES_DIR=/c/Projects/onyx-packages ONYX_PKG_KEY_FILE=/c/Projects/onyx_pkg-key.pem.txt sh tools/pkg/publish.sh` puis pousser ; commiter `tools/pkg/versions.ini`.

Publie le 2/11/2026 : armpi 2026.11.1, 65 paquets. `pkg upgrade` ne met a jour que `armpi` : les apps de la base sont en « manuel » (disponible, code 1), a mettre a jour une par une ou par Logiciels. Essai reel sous QEMU possible : image d'un ancien sdroot, `check = never`, `pkg update armpi` par telnet (`@420 commande` dans armpi_remote.py), redemarrer ; le reseau de QEMU atteint le depot en ligne.

**Why:** demande de l'utilisateur. `publish = 0` dans packages.ini garde hors du depot public : armpi-src (sources : nom de l'OS et licences pas regles, voir [[armpi-projet]]), koton-samples (ses chansons, copiees de son dossier Music par build.ps1), webkit-tests, system-tests.

**How to apply:** avant tout push, relire le contenu des .opk (`home/`, `etc/`, cles). Sans WSL par Git Bash : `wsl -d` par PowerShell (Git Bash deforme les chemins). pkgd contacte GitHub sous QEMU : `check = never` pour un essai hors ligne. Un correctif de fat32.asm (noms `~n` au-dela de 9) doit etre sur la carte avant la premiere mise a jour systeme : refaire une fois la carte par build.ps1 sd.

Depuis le 4/11 : le dépôt de paquets est packages/ de KorinOS (GitHub Pages, site limité à 1 Go). Gros paquets : `split = MOTIF MO` (parties <nom>-data-N) et `release = 1` (archives dans build/pkg-release, à envoyer dans la Release « packages » de KorinOS ; l'index signé donne leur adresse complète, pkglib la suit, tampons de 2 Ko pour la redirection). SuperTux et SuperTuxKart publiés ainsi (15 archives, 982 Mo) ; gh n'est pas installé : envoi par l'utilisateur. mkimages.py retire de l'image full les paquets HORS_FULL d'après var/pkg/db. build/sdl/sdroot/sdroot était un doublon (supprimé, sa version plus récente remise dans apps/). Construire avec `$env:ONYX_DIR = "C:\Projects\Onyx"`, sinon soundfonts manque et sortirait de l'index.

Publier quelques paquets seulement (4/11) : quand le dossier de travail porte le travail non commité d'une autre session, publish.sh republierait armpi (noyau recompilé), korin-srcs, pi-firmware et sortirait soundfonts. On a alors refait les seules sections voulues de packages/index.txt avec les fonctions de mkrepo.py, en gardant l'abi de l'index publié (le dossier de travail était à 579, le système publié à 570), puis signé et vérifié par checkrepo.py.

Publication partielle (8/11) : scratchpad pub_partial.py (à refaire si besoin) : extrait les archives publiées des paquets
visés, remplace seulement les binaires changés par le build d'un worktree, puis mkrepo.plan/manifest_text/write_opk/sign ;
l'examen sans --write liste ce qui diffère (doit être exactement les fichiers changés ; test.img diffère toujours).
Fermer les ZipFile (Windows refuse de supprimer une archive ouverte). checkrepo : « archive absente » normal pour les
paquets release = 1.

PC (décision du 12/11) : index à part dans packages/pc/ (index.txt, index.sig, board = pc, pkgs/), même clé ; Pi inchangé à la racine ; paquets sans code machine une seule fois dans packages/pkgs/, cités par ../pkgs/ avec arch = any.

Clé dans le cloud (14/11) : l'utilisateur a désigné la variable d'environnement **`OnyxPkgKey`** de l'environnement du
cloud comme la clé à utiliser pour signer les paquets de Korin. C'est la clé PEM elle-même (PKCS#8, P-256) sur une
seule ligne, la même que `onyx_pkg-key.pem.txt` (vérifié : sa clé publique = `skel/sd0/etc/pkg/onyx.pub`).
`publish.sh` la remet en PEM dans un temporaire 600 quand `ONYX_PKG_KEY_FILE` manque. Ne jamais l'afficher : un
diagnostic l'a imprimée une fois dans une session du 14/11 (un `print` de la « première ligne » alors qu'elle n'en a
qu'une) ; ne tester que par des booléens (chargée, correspond à onyx.pub). Publier et pousser seulement sur demande.

**Dépôt du PC publié le 14/11** (docs/PAQUETS.md, « Korin pour PC ») : packages/pc/ (board = pc, 90 paquets, ~60 Mo
sur Pages ; pc 2026.11.1) ; 4 cités du Pi par ../pkgs/ (arch = any : soundfonts, fmtracker-samples, koton-demos,
arabesque-samples) ; 11 archives pc-*.opk dans la Release (jet, python, vibe+2, dotnet+2, avalonia, gcc+1, ~220 Mo).
Outils : ARCH=x86_64 pour mkrepo/checkrepo/publish/build.sh, tools/pkg/packages-pc.ini, versions.ini [pc] ; publier
depuis un worktree de main (KORIN_REPO_DIR), seul packages/pc/ commité. Pi inchangé (comparé octet pour octet).
Essai QEMU : image mkkorindisk --layout zbook --korin-mb 700 --cfg 'default = korin\ntimeout = 0' en NVMe (pas en
SATA : pas de pilote), telnetd + etc/remote.txt dans l'image d'essai seulement, index local re-signé ; add, ../pkgs,
Release, update pc + commit + 2 redémarrages : bons. ZBook : il faut un korin.ps1 install avec le nouvel arbre (bin/pkg,
var/pkg/db, etc/pkg) avant que pkg/Logiciels ne marchent ; ensuite pkg update -a.

**pc 2026.11.3 (14/11, main bd76f66)** : renommer dans Fichiers (F2), publication partielle depuis claude/x86-64-pc :
seuls apps/files.app et res/lang/en.txt (clés ajoutées à la fin) remplacés dans l'archive publiée ; le contenu publié
est d'abord recalculé à l'identique (formule de mkrepo), puis index réécrit pour la seule section [pc], signé par
OnyxPkgKey (remise en PEM comme publish.sh), checkrepo. Le Pi n'est pas publié : son armpi publié a encore files.asm,
le Fichiers en C n'y est pas validé. Piège d'essai : l'étape `type:` de qemu_nvme.py tape déjà Entrée.

**pc 2026.11.4 (15/11, main 3746259)** : noyau avec réveil par IPI (2bd6c3d), publication partielle : seul korin/kernel.elf
remplacé. Pièges : prendre mkrepo.py de la branche (celui de main n'écrit pas la ligne boot du manifeste) ; signer
sans `python -I` (cryptography est dans le site-packages de l'utilisateur) ; packages-pc.ini n'est que sur la branche.

**Volet Logiciels de Réglages (16/11, claude/x86-64-pc e37e5f06)** : la liste de pkgman est dans
src/apps/pkgman/pkgui.cpp, partagée par pkgman.app (gardée, l'utilisateur ne l'a pas fait retirer) et le module
sys/applets/pkg.so (paquet pkgman ; sur le Pi depuis le 09/12/2026 : avant, Réglages du Pi, fait par tools/office/build.sh, n'était pas relié en -rdynamic et aucun volet de sys/applets ne s'y chargeait).
Le module prend la place du volet intégré de même nom (pkgman). Ni l'un ni l'autre n'inclut pkglib.h : le travail
passe par `pkg ui-list` / `pkg ui-job` (format dans src/bin/pkg/main.cpp), OpenSSL reste dans pkg. Essayé sous QEMU
avec un dépôt local signé par une clé d'essai (dossier /repo, pkg.ini repo = /repo, onyx.pub remplacée dans l'image
d'essai seulement) ; QEMU du PC : dans WSL seulement (qemu_nvme.py --esp, OVMF sans shell : pas de --boot-disk).
Piège : Python sous Windows écrit en CRLF, le dépôt est en LF (`* -text`) : newline='' ou sed 's/\r$//'.

**pkgman 1.0.10 et pc 2026.11.13 publiés (16/11, main 20ad884d)** : publication partielle (le volet Logiciels) depuis un
worktree détaché d'origin/main ; pkgman : main, pkg, pkgd, pkg.so ; pc : control.app/main et res/lang/en.txt. Pièges :
le `content` publié de pc suivait l'ordre des fichiers de l'archive (une publication partielle d'avant), pas celui de
mkrepo.plan : vérifier dans l'un ou l'autre ordre ; écrire les .opk hors de /mnt/c puis copier (getsize juste après
os.replace a échoué sur drvfs). La date de [repo] n'a pas été changée (sans effet sur pkg).

**Piège (16/11)** : une publication partielle doit partir de l'archive **publiée la plus récente** (git pull du dépôt de publication juste avant), jamais d'une archive plus ancienne ni de build/pc/sysroot pas à jour : pc 2026.11.16 était reparti de 2026.11.14 et avait perdu ce que 2026.11.15 ajoutait (NetKit 46, oauthd), tout en annonçant abi 611. Refait en 2026.11.17. Plusieurs sessions publient en même temps : refaire fetch avant le push, rejouer par-dessus.

**pc 2026.11.27 (16/11, main 825bd46a)** : Fichiers copie, coupe, colle, dépose (dialogue de progression, Annuler) ; publication partielle depuis le worktree C:\Projects\KorinOS-pub (main) : apps/files.app/{main,help_fr.md,help_en.md} remplacés, 40 clés ajoutées à la fin de res/lang/en.txt (celles de src/apps/files/lang/en.txt absentes de l'archive). Le contenu publié se recalcule dans l'ordre de l'archive. Signé par onyx_pkg-key.pem.txt (python sans -I), checkrepo : seules les archives de la Release absentes.

**pc 2026.11.34 (16/11 soir, main 6ec2bdf8)** : iwl (Wi-Fi HT/VHT, TLC, block ack, 40/80 MHz ; 3400fd94), publication partielle : seuls bin/iwl et sys/svc/iwl remplacés (script repris de pubvk3.py). Piège : une autre session publiait vktest 1.0.3 au même moment dans KorinOS-pub ; mon `git add -A packages/pc` a emporté son vktest-1.0.3.opk (index final cohérent : les deux, signature bonne). Ajouter seulement ses propres fichiers.

**Piège (16/11 soir)** : une publication complète (pc 2026.11.32) a repris un netd sans la fenêtre de 1 Mo (4af9cc68) : la régression a suivi dans pc 33 et 34. Vérifier après une publication complète les binaires changés récemment ; netd : `objdump -d netd | grep -c 0xfffff` (1 Mo) contre `0x3ffff` (256 Ko). Rétabli dans pc 2026.11.35 (netd seul remplacé dans initrd.tar).

**pc 2026.11.37 (16/11 soir, main 2c9f1570)** : iwl ramené à aa3435e1 (revert 104ccad7, demande de l'utilisateur : jusqu'à 9 Mo/s, contre 6,5 avec CAM + pas de balayage connecté + IRQ_WAIT corrigé). Restent connus : balayage pendant la connexion -> FW_ASSERT_LMAC_FATAL une fois ; SYS_IRQ_WAIT(irq, 0) = sans limite dans la boucle de iwl serve (arrêts ~100 ms au banc local tcpbench) ; RTO de netd au banc local. Session « Multi-utilisateur » prévenue de repartir de 2026.11.37.
**pc 2026.11.47 (17/11 soir, main 87bc5f21)** : panel/barre en verre, fonds d'Onyx, volet Démarrage + init2, Fichiers (place des volumes), agenda et stickies en C (calendar, notes 1.0.12). Publication partielle sur pc-2026.11.46 (celle de la session Multi-utilisateur, publiée sans attendre). Construction complète (`tools/pc/build.sh`, `tools/gcc/kits.sh`, `apps.sh`, `PC_APPS=1 sysroot.sh`), puis comparaison avec l'archive publiée. **Pièges d'une reconstruction brute** : `etc/exec.txt` y repasse en aarch64 (le chemin x86_64 vient de sysroot_gcc.sh), `etc/session` perd `/devtools/dotnet/dllpreload boot` (sysroot_dotnet.sh), `res/lang/en.txt` perd des clés ajoutées par d'anciennes publications partielles : fusionner avec le publié. gltest, iwl, oauth, printd et smbfs diffèrent sans changement de source : garder les publiés. bin/gpt (outil de test de disque) jamais publié : retiré. Les apps reconstruites sortent identiques octet pour octet (le build est reproductible).


**pkgman 1.0.14 PC (18/11, KorinOS-pub main)** : Logiciels en cartes par catégorie (claude/x86-64-pc 1b23c1a6) ; publication partielle (scratchpad pubpkgman.py) : seuls pkgman.app/main, sys/applets/pkg.so et les aides remplacés, pkg et pkgd gardés (src/bin/pkg et pkglib.h portaient le travail non commité d'une autre session). Contenu publié recalculé dans l'ordre de l'archive. Les nouveaux textes anglais (src/apps/pkgman/lang/en.txt) ne sont pas dans res/lang/en.txt du paquet pc publié : ils viendront avec le prochain pc. Pi pas publié (dépôt du Pi à abi 597 ; versions.ini dit déjà pkgman 1.0.10).

**pc 2026.11.48 (18/11, KorinOS-pub f5b36e59)** : retenir l'élévation 5 minutes (claude/x86-64-pc 68b304f5) ; publication partielle sur pc-2026.11.47 (scratchpad pubpc48.py, repris de pubpart.py) : sys/svc/authd, bin/sudo, sys/authcard, sys/login remplacés, une clé ajoutée à la fin de res/lang/en.txt. **MediaKit du PC (366de46a) avait monté pc à 2026.11.48 sans être publié** : il n'est pas dans le .48 publié ; versions.ini passe à 2026.11.49 pour lui. checkrepo du PC : `python tools/pkg/checkrepo.py <pub>/packages/pc skel/sd0/etc/pkg/onyx.pub` (python de Windows sans -I, pour cryptography) ; seules les archives de la Release manquent.

**tools/pkg/pub.py (20/11)** : la publication partielle d'un seul paquet en un outil (docs/PAQUETS.md, « Publier un paquet ») :
`python tools/pkg/pub.py NOM [--dry-run] [--pi]`, base = index d'origin/main, archive publiée (pkgs/ ou Release par gh),
content recalculé vérifié, seuls les fichiers changés remplacés, commit par un index git à part. Essayé en --dry-run sur
calendar, pc (rien à publier), claude et python (115 paquets bons). Piège vu : bin/python3 de build/pc/sysroot (19/11 21:34)
diffère du python 1.0.3 publié, plus récent : la date affichée sert à voir un arbre pas à jour.

**Catégorie Musique (24/11)** : demande de l'utilisateur, les apps de musique à part de Multimédia : arabesque, drums,
fmtracker, koton, music, piano, spotify et leurs paquets d'exemples (fmtracker-samples, koton-demos, arabesque-samples,
drums-samples ; soundfonts reste Multimédia, archive partagée avec le Pi). Publiés sur le PC par `pub.py --tree` d'un
arbre fait des seuls app.txt publiés (catégorie changée), pas de build/pc/sysroot (ancien). `pub.py --meta` (nouveau) : une
version sans fichier changé, pour la catégorie ou le titre de packages-pc.ini (l'index prend la catégorie de packages-pc.ini
quand le paquet y a une section, sinon de app.txt). Le Pi : packages.ini changé, rien de publié. Listes de catégories en
dur : installer/main.cpp, pkgman/pkgui.cpp, tools/pc/installkey.ini, skel/sd0/etc/dock.ini (pas encore republiés).

**weather 1.0.1 PC (20/11, main 34ea92e)** : publié depuis le cloud par `pub.py weather --tree build/pc/apps/sdroot
--only apps/weather.app/main` après `setup.sh root`, `base toolchains` (18 min sur 4 cœurs), `ARCH=x86_64
tools/posix/build.sh`, `tools/pc/apps.sh weather`. Dans cet environnement du cloud, la clé est dans **`ONYX_PKG_KEY`**
(PEM) ; depuis le 23/11, pub.py et publish.sh lisent `OnyxPkgKey` ou `ONYX_PKG_KEY` (plus besoin de la passer). Le Pi n'a pas weather
dans son index publié.

**23/11 (soir), publiés depuis le cloud** (pub.py --api, clé ONYX_PKG_KEY) : pc 2026.11.94 (vue d'ensemble, dash,
quickmenu, login façon Fedora, umount, polices Noto, icônes Adwaita ; --add-new), budget 1.0.8, claude-code
2.1.330.10 (--only apps/claudecode.app/ ; chaîne Rust du PC refaite par ARCH=x86_64 SKIP_TESTS=1 tools/rust/build.sh,
quelques minutes). **forge 1.3.11 publié** (essayé sous QEMU : l'équerre, Esquisse/Extrusion/Combiner) : les archives GitHub
(codeload) d'OCCT et de FreeCAD sont refusées par le proxy (403), mais `git clone` des dépôts publics passe (accord
de l'utilisateur) : clone --depth 1 du tag (OCCT V8_0_1 = b8f597c, FreeCAD 1.1.4 = 4fd3bf3, sparse planegcs), arbres
posés dans ~/korin-cao/src aux noms de fetch.sh (git archive ne retombe pas sur le SHA-256 de GitHub), Eigen par
GitLab (SHA bon) ; build-occt.sh 26 min sur 4 cœurs, build-planegcs.sh, apps.sh forge, pub.py forge.

**25/11, publiés depuis le cloud** (pub.py --api --manual-upload, clé ONYX_PKG_KEY) : pc 2026.11.110 (printd dans
etc/session : --only, arbre fait de la session PUBLIÉE plus la ligne, pour garder « dllpreload » de sysroot_dotnet.sh),
freetype-dev 2.14.3-1, gcc 1.0.16 (libposix ; arbre = armpi/ seul + un fichier témoin sous libexec/, sinon le besoin
gcc-data-1 manque et le content ne se recalcule pas), les Qt -dev et musescore (21 archives). Release par la branche de
transit + workflow « Release upload », **lancé par curl** (`POST …/actions/workflows/release-upload.yml/dispatches`,
il faut `-H "Content-Type: application/json"`, sinon 415) : script /tmp pubone.sh (pub.py en fond, attente de « pub:
deposer », branche faite par git hash-object/mktree/commit-tree sans toucher au dossier, push, dispatch). Une archive
de plus de 100 Mo ne passe pas par une branche : split. pub.py lit versions.ini dans HEAD (le commiter avant).
**Workflow « Release prune »** (release-prune.yml, dry_run vrai par défaut, même groupe de concurrence que l'envoi) :
retire les archives qu'aucun index de main ne cite (garde keep = jet-sdk-1.4.8-*.zip et celles de moins de 6 h) ;
lancé à la demande de l'utilisateur le 25/11 : 131 archives retirées (5 Go), il en reste 74 (2,9 Go). Journaux d'un
run : mcp__github__get_job_logs. Changer keep quand le SDK de Jet change de version (jet-sdk-get.sh).

**Piège (28/11/2026)** : publier une app (`[app.x]`) avec un arbre partiel (`--tree` ne contenant que `main`) lui fait
perdre son titre et sa catégorie : mkrepo les lit dans `apps/<x>.app/app.txt` de l'arbre, sinon « Autres » et le nom du
paquet. Jet 1.4.14 à 1.4.21 étaient ainsi en « Autres », titre « jet » ; corrigé par 1.4.22 (`--meta`, app.txt dans
l'arbre). Toujours mettre l'app.txt dans un arbre partiel.
**09/12/2026 (soir), publiés depuis le cloud** : armpi 2026.11.53 (noyaux : trace_here de kheap.c ne suit plus un reste
de pile ; arrêt « classe 25 » dans kfree au démarrage du Pi, une fois sur deux ou trois), jet 1.3.6 du Pi (JIT de JSC),
spotify/netflix/disneyplus/primevideo/tf1plus 1.0.2 du Pi (javascript = complet), pc 2026.11.153 (korin/kernel.elf
de main, ktest 59/0 sous QEMU ; l'ancien noyau publié était bien plus vieux : ce noyau apporte aussi tout ce que main a
gagné depuis, pas encore essayé sur le ZBook).
**22/12/2026, pc 2026.11.159 et musegadget 1.0.0** (accord de l'utilisateur) : `pc` publié par `pub.py pc --tree
build/pc/btpub --add-new --only etc/drivers.txt bin/btperiph sys/svc/btd` (le `drivers.txt` publié plus la ligne
`usb:e0/01/01`, pas celui de l'arbre, qui porte aussi un bloc nvgpu d'une autre session). **Piège** : l'arbre
construit sur ce PC (build/pc/sysroot, build/pc/esp) diffère du `pc` publié sur 209 fichiers (noyau, initrd, tous
les kits ; `lib/mediakit.so` 4,7 Mo contre 7,4 publiés, sans doute amputé) alors que git ne montre presque rien
depuis la .158 : jamais de `publish.sh` ni de `pub.py pc` sans `--only` depuis cet arbre sans comprendre l'écart.
Essai d'un fichier sur le système publié : `tools/musegadget/qemu_test.py --base-opk` (pctest `--base`, `--esp`).
**22/12/2026 (soir), pc 2026.11.160, bluetooth 1.0.0, musegadget 1.0.1** (demande du client : le Bluetooth hors de
`pc`, `btperiph` renommé `btdev`, le micrologiciel) : `pc` par `--only etc/drivers.txt sys/svc/hwmanager --drop
bin/btperiph sys/svc/btd` (drivers.txt = celui de .158) ; `bluetooth` par `--new --tree build/pc/bluetooth/root`
(`tools/bt/pkgroot.sh`) ; `musegadget` par `--force` (ses besoins ont changé). **`/etc/drivers.d/<paquet>.txt`** :
hwmanager les lit après drivers.txt ; un paquet y pose sa ligne de pilote (pas dans le drivers.txt de `pc`). Un
paquet qui reprend des fichiers de `pc` : pkg garde au commit ce qu'un autre paquet installé possède
(`owned_elsewhere`), mais `pkg update -a` n'ajoute pas un paquet neuf : le dire au client (`pkg add`). Essayer
une publication sans pousser : un clone de korin-package dont origin est un dépôt nu local (pub.py refuse si HEAD
≠ origin/main), `KORIN_PKG_REPO_DIR` dessus, `--no-push` ; rejeu d'une mise à jour sous QEMU en plusieurs
démarrages : `tools/bt/update_test.py` (pctest `--persist`, `--remove`).
Décision de l'utilisateur (23/12/2026) : le micrologiciel Intel (`ibt-19-0-4.sfi`) **reste dans le paquet
`bluetooth`** (licence d'Intel : redistribution du binaire non modifié permise, avis joint), pas de téléchargement à
l'installation (« fetch ») comme pour `claude`.
**23/12/2026, bluetooth 1.0.1 puis musegadget 1.0.2** : `pub.py` se lance **sans `-I`** (la signature prend
`cryptography` dans le site-packages de l'utilisateur) ; un paquet hors du système (`--tree build/pc/musegadget/root`)
dont versions.ini a déjà été monté dans un commit : pub.py prend cette version et ne fait pas de commit de plus.
Sur le ZBook (Korin, Wi-Fi de la maison), ~1 négociation TLS sur 4 avec api.muse.ai finit par un RST ou bloque
(`tools/musegadget/net_probe.py`) ; depuis le PC Windows aucune : cause dans Korin (pilote Wi-Fi ou pile TCP) à trouver.
**23/12/2026, musegadget 1.0.3** (korin-package cdbddd4) : journal des écritures BLE (taille, morceau i/n, jamais le
contenu) et des messages en morceaux incomplets, pour l'appairage qui s'arrête après `TX wifi_scan_result` (la
commande `provision_v2` du téléphone n'arrive pas : à éclaircir avec ce journal). Avant `pub.py --tree
build/pc/musegadget/root` : effacer le `__pycache__` qu'y laisse test_wsl.py. `build.sh` sans `MUSE_SDK` clone le SDK
dans `build/pc/musegadget/sdk` (un téléchargement : demander d'abord) ; ce clone, en LF, change la taille de LICENSE.
