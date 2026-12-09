---
name: armpi-installateur-pi
description: "Installateur Windows de la carte du Pi (08/12) : src/windows/piinstaller, carte FAT32 + ext4, réglages, paquets ; état et pièges"
metadata:
  node_type: memory
  type: project
  modified: 2026-12-09T16:10:00.000Z
---

Demandé par l'utilisateur : un programme Windows qui prépare la carte du Pi (FAT32 de démarrage + ext4 sur le reste),
avec clavier, réseau, comptes, téléchargement des paquets ; disques amovibles seulement ; une carte déjà utilisée
n'est effacée qu'après une double confirmation ; pas d'image brute .img. Étude : `docs/etude/INSTALLATEUR-PI.md`.

- Source : `src/windows/piinstaller` (Rust, egui/eframe 0.37). Deux exe : `KorinPiInstaller.exe` (assistant) et
  `korin-pi-card.exe` (ligne de commande, aussi pour Linux : `--image FICHIER --size 4G --tree build/sdroot`).
  ext4 : `src/lib/ext4` (mkext4, ext4r, ext4w) compilé par build.rs, colle `csrc/k4.c`.
- Construction : `sh tools/piinstaller/build.sh` (mingw-w64 + cible Rust x86_64-pc-windows-gnu) →
  `build/windows/piinstaller/KorinPiInstaller-1.0.0-windows.zip` ; `LINUX=1` aussi korin-pi-card pour Linux.
- Carte : MBR, p1 FAT32 KORINBOOT secteur 8192, 512 Mo (noyau, firmware, modules dont root.mod qui porte init.txt
  `vfs / blk.sd0p2 ext4fs`) ; p2 ext4 « KORIN OS ». Module `ext4fs.mod` (src/svc/modules/ext4fs.asm) au démarrage.
- Réglages : mêmes formats que l'étape 4 d'osinstall (users.ini, elevate.ini, shadow.ini pbkdf2, keyb=, wifi.txt).
  À mettre en commun plus tard dans `src/lib/osconf` (TODO de l'étude).
- Vérifié (08/12) : image 4 Go en 20 s, e2fsck et fsck.fat propres, démarrage sous QEMU (racine ext4, clavier BE,
  session uid 1000, BOOT monté). Assistant vu sous Xvfb. **Pas essayé sous Windows ni sur une vraie carte.**
- Piège : rd() de k4.c doit suivre fs.bs (1024 pendant la lecture du superbloc, puis la taille du volume).
- **Publié le 09/12** : KorinPiInstaller-1.0.0-windows.zip dans la Release « packages » (branche
  release-upload/pi-musescore, workflow « Release upload ») ; pages download.html et fr/telecharger.html (main 3edb9ca0).
- **Essai en mode paquets (09/12)** : `korin-pi-card --image … --size 4G --repo …/packages --pkg python,clock` (dépôt
  local : armpi, pi-firmware, pkgman, python, clock) ; sous QEMU (modules de la ligne initramfs de la FAT, offset
  8192 secteurs, lus par mcopy), / en ext4, session ouverte, bureau. Une carte n'a que les paquets obligatoires et
  choisis.
- **Installateur unique (09/12)**, demandé par l'utilisateur : « un installateur unique, qui demandera si c'est pour
  pc ou pour le pi » ; Pi = comme avant, PC = écrit juste l'image. `KorinInstaller.exe` 1.1.0 (bin renommé, zip
  `KorinInstaller-1.1.0-windows.zip` dans la Release, site PC et Pi ; l'ancien zip 1.0.0 reste dans la Release).
  PC : `src/pckey.rs`, fiche signée `packages/pc/installkey.txt` + `.sig` (écrite par `tools/pc/keyinfo.py ZIP
  --url URL`, clé du dépôt), lue sur stephaneweg.github.io/KorinOS/packages ; disques USB seulement ; 3 étapes
  (télécharger + SHA-256 du zip, écrire l'image du zip, relire). CLI : `korin-pi-card --pc-key [--zip Z]`.
  À refaire à chaque nouvelle clé : publier le zip, puis keyinfo.py, puis commit de la fiche.
  ureq : `RootCerts::PlatformVerifier` (le proxy du cloud et les magasins de Windows). Vérifié : CLI sur image
  identique à la source, fiche altérée refusée, clé trop petite refusée, clé écrite démarre l'installateur sous QEMU ;
  écrans vus sous Xvfb. **Pas essayé sous Windows.**
- **1.1.1 (09/12)** : l'utilisateur sous Windows : « l'app ne détecte pas la carte sd ». Cause : IOCTL_DISK_GET_LENGTH_INFO
  (FILE_READ_ACCESS) sur un handle ouvert avec l'accès 0 → refusé → tout disque écarté. Taille par
  IOCTL_DISK_GET_DRIVE_GEOMETRY_EX (FILE_ANY_ACCESS), sinon handle GENERIC_READ. Liste « Disques vus mais pas
  proposés » (raison) et `korin-pi-card --disks`. Piège : la fenêtre est derrière `--features gui` (un cargo check
  sans elle ne la compile pas). Vérifier les droits d'accès de chaque IOCTL (bits 14-15 du code).
- **1.1.2 (09/12)** : l'utilisateur : « arrivé à l'install proprement dit, il dit que le disque est utilisé alors qu'il
  ne l'est pas, et propose juste le bouton fermer ». FSCTL_LOCK_VOLUME tenté une seule fois : l'Explorateur,
  l'antivirus ou l'indexation qui viennent d'ouvrir la carte le font échouer. Maintenant : 40 essais de 250 ms, démontage
  forcé au 16e puis nouveaux essais (comme Rufus) ; volumes sans lettre aussi (FindFirstVolumeW, au mieux) ; erreurs
  avec le numéro de Windows ; page de fin : Réessayer (même carte, mêmes réglages ; Index est Clone, start() ne le prend
  plus) et « Choisir une autre carte ». Pas essayé sous Windows (pas de Windows dans le nuage).
- **Retour de l'utilisateur (09/12)** : « l'installateur fonctionne. ça boot bien sur le pi », mais Wi-Fi lent,
  « erreur -110 » (E_TIMEDOUT de wl_join : 5 GHz forcé au premier essai, 20 s). Cause probable : pas de country= dans
  wifi.txt (case Pays vide par défaut) → canaux 5 GHz interdits ; « dans onyx ça supportait ». **1.2.0 (09/12)** :
  pays pré-rempli par la région de Windows, « Réseau de ce PC » (profils WLAN, wlan.rs ; demande de l'utilisateur).
  Pilote (7f9ae1eb) : 8 s en 5 GHz forcé puis toutes les bandes aussitôt, [t=N ms] au journal. armpi Pi 2026.11.47
  (seul sys/svc/wifi remplacé, dry-run bon) : publication refusée par le contrôle des permissions, à faire avec
  l'accord de l'utilisateur (`pub.py armpi --pi --tree ARBRE --only sys/svc/wifi`). Le armpi Pi publié (2026.11.46)
  a déjà le noyau C (kernel8.img de 142 792 octets) ; son wifi = l'ancien source à l'octet.
- **09/12, carte de la 1.2.0** : « ça boot plus, le noyau tombe en exception (classe 25) », puis « et après ça boot
  bien » : une seule fois (le premier démarrage ?). Classe 0x25 = faute de données du noyau (traps.c, el1_sync_c).
  Pas de relevé ESR/ELR/FAR. Le noyau publié = build/pi/obj/pi4/kernel.elf à 2 octets près : un ELR s'y retrouve
  (addr2line). Rien de publié n'avait changé ; seul wifi.txt diffère (réseau de Windows, country=).
  Ensuite (l'utilisateur) : « et le wifi arrive plus rapidement » : le pays (country=) suffisait, avec le pilote publié
  (sans le correctif 7f9ae1eb, pas encore publié).

**09/12 (main, pas encore publié en zip)** : les paquets viennent de korin-package (`index-<modèle>.txt`, repli sur
index.txt pour un dépôt local), choix « Raspberry Pi 4 / Pi 5 » sur la page Choix (`Settings.model`, `--model` de
korin-pi-card), `etc/pkg/pkg.ini` écrit (repo, index, clé, check = daily). Page Logiciels refaite : tout
sélectionner / désélectionner, filtre (bouton « Effacer » : le glyphe ✕ manque aux polices d'egui), catégories
repliables avec case à trois états et boutons Tout / Aucun, tailles. Reste : version 1.3.0 dans Cargo.toml,
tools/piinstaller/build.sh, zip dans la Release, pages de téléchargement.
