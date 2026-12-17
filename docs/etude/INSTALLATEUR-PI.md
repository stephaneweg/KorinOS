# L'installateur de la carte du Raspberry Pi (Windows)

Demande de l'utilisateur (08/12/2026), réponses reprises de `NOYAU-PI-C.md` :

- un programme pour Windows, à la façon de Raspberry Pi Imager ;
- il crée les partitions : FAT32 pour le démarrage, ext4 sur tout le reste de la carte (pas d'agrandissement au
  premier démarrage) ;
- il règle ce que Setup règle : clavier, réseau, utilisateurs ;
- il télécharge les paquets choisis et les installe sur la carte ;
- pas d'image brute (`.img`) : la carte n'est faite que par lui ;
- seulement des disques amovibles ; une carte déjà utilisée n'est effacée qu'après une double confirmation, qui montre
  son modèle, sa taille et ce qu'elle contient.

## 1. La carte

| Partition | Taille | Système de fichiers | Contenu |
|---|---|---|---|
| 1 (MBR 0x0C, active) | 512 Mo, à 4 Mo | FAT32, `KORINBOOT` | firmware (`start4.elf`, `fixup4.dat`, `*.dtb`, `overlays/`), `kernel8.img`, `kernel_2712.img`, les modules (`*.mod`), `config.txt`, `root.mod` |
| 2 (MBR 0x83) | le reste, en Mio entiers | ext4, `KORIN OS` | tout le reste : `/` |

- La table est un MBR : le firmware du Pi 4 ne lit que lui.
- Le FAT32 est fait d'un coup en mémoire (`fat32.rs`) : clusters de 4 Kio, noms longs (VFAT), fichiers rangés à la
  suite. Seule la partie occupée est écrite.
- Le volume ext4 est formaté par `mkext4` et rempli par `ext4w`. C'est la bibliothèque de `src/lib/ext4`, celle du
  service ext4fs et de l'installateur du PC, compilée pour Windows par mingw-w64 et appelée par `csrc/k4.c`.
- Les blocs passent par un cache d'écriture (`dev.rs`). Les blocs changés sont écrits dans l'ordre, par suites
  contiguës de 4 Mio au plus : une carte SD écrit mal 4 Kio par 4 Kio.

### Ce qui fait de / une racine ext4

| Fichier | Partition | Ce qui change |
|---|---|---|
| `etc/init.txt` | ext4 | « `vfs / blk.sd0p2 ext4fs` » au lieu de `blk.sd0p1 fatfs` |
| `root.mod` | FAT32 | cet `init.txt`, dans un module de démarrage (nom `init.txt`, comme `tools/pi/mkmod.py`) |
| `config.txt` | FAT32 | `initramfs init.mod,root.mod,appkit.mod,sd.mod,vfs.mod,ext4fs.mod,fatfs.mod 0x02000000` |
| `ext4fs.mod` | FAT32 | le service ext4fs en module de démarrage (nouveau : `src/svc/modules/ext4fs.asm`, dans le paquet armpi) |
| `etc/mounts.txt` | ext4 | plus de `/media/sd1` (la partition 2 est `/`) ; `BOOT = blk.sd0p1, fatfs, /, ondemand` (comme le PC) |
| `etc/initramfs.txt` | ext4 | `/sys/svc/ext4fs` en plus (mkinitramfs refait alors les mêmes modules) |

`root.mod` n'appartient à aucun paquet. Une mise à jour d'armpi réécrit `list.mod` (l'`init.txt` d'une carte
FAT32), mais `config.txt` ne le charge plus. `config.txt`, `etc/init.txt`, `etc/mounts.txt` et `etc/initramfs.txt`
sont des fichiers `config =` du paquet : pkg garde ceux qu'on a changés.

## 2. Les réglages

Ils ont les mêmes fichiers et les mêmes formats que l'étape 4 d'osinstall (« Régler l'ordinateur ») :

- `etc/users.ini` : `system` (uid 0) et le compte (uid 1000, `home = /home/<nom>`, groupe `admin` ou `users`) ;
- `etc/elevate.ini` ;
- `etc/shadow.ini` : les empreintes `pbkdf2-sha256$600000$<sel>$<empreinte>`, comme authd ;
- `etc/system.ini` : complété par `autologin`, `hostname` et `lang` ;
- `etc/options.txt` : `keyb`, un des claviers de `/res/keyb` du Pi : BE, BE-COMMA, FR, US ;
- `etc/wifi.txt` : `ssid`, `key`, `country` ;
- `/home/<nom>` et ses dossiers : Documents, Images, Musique, Vidéos, Téléchargements.

Il n'y a pas de première étape au démarrage. La configuration devait d'abord être appliquée au premier démarrage par
osinstall, mais `init2` relance un programme de `services.txt` qui finit en erreur, et rien n'y attend la fin d'un
programme avant `/sys/login`. Les fichiers sont donc écrits sur la carte directement.

**À faire** : passer ces formats dans une petite bibliothèque C commune (`src/lib/osconf`), pour osinstall et pour
l'installateur, afin qu'il n'y en ait qu'une implémentation.

## 3. Les paquets

- L'index du dépôt du Pi (`https://stephaneweg.github.io/korin-package`, `index-pi4.txt` ou `index-pi5.txt` selon le modèle choisi, `board = armpi`) est vérifié avec la clé
  des cartes (`skel/sd0/etc/pkg/onyx.pub`, ECDSA P-256 sur SHA-256), comme pkg.
- Les paquets installés sont :
  - les obligatoires (`required = 1` : armpi, pi-firmware) ;
  - ceux qu'on a cochés ;
  - leurs besoins (`needs`).
- Les archives sont toutes téléchargées et vérifiées (SHA-256 de l'index) **avant** de toucher à la carte. Elles sont
  gardées dans `%TEMP%\korin-pi-installer`, ce qui évite de les retélécharger.
- Les fichiers d'un paquet que son manifeste range dans `boot =` vont dans la partition FAT32. Les autres vont dans
  ext4.
- La fiche `var/pkg/db/<nom>.ini` de chaque paquet est écrite comme `mkrepo.py --db` : le manifeste et le SHA-256 de
  chaque fichier. pkg la lit ensuite comme celle d'un paquet installé par lui.
- Un paquet de la Release (`release = 1`) est téléchargé à son adresse complète.

## 4. Windows

- Les disques proposés sont `\\.\PhysicalDriveN` sur un bus USB, SD ou MMC, ou marqués amovibles. Le disque qui porte
  le volume de Windows (`%SystemDrive%`) est toujours écarté.
- Pour chaque disque, l'installateur lit :
  - le modèle (`IOCTL_STORAGE_QUERY_PROPERTY`) ;
  - la taille ;
  - les partitions (`IOCTL_DISK_GET_DRIVE_LAYOUT_EX`) ;
  - les volumes et leurs lettres (`IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS`, `GetVolumeInformationW`).
- Pendant l'écriture, chaque volume de la carte est verrouillé et démonté (`FSCTL_LOCK_VOLUME`,
  `FSCTL_DISMOUNT_VOLUME`). À la fin, `IOCTL_DISK_UPDATE_PROPERTIES` fait relire la nouvelle table à Windows.
- Écrire un disque entier demande l'administrateur. L'app se relance par `ShellExecuteW("runas")` si elle ne l'est
  pas.
- Une carte qui a des partitions ou des volumes demande deux cases : « Oui, effacer cette carte » puis « Je confirme
  encore ». Elle montre ses volumes (lettre, nom, système de fichiers).

## 5. Le programme

Les sources sont dans `src/windows/piinstaller`, en Rust :

| Fichier | Rôle |
|---|---|
| `card.rs` | le déroulé |
| `fat32.rs` | la table MBR et la partition FAT32 |
| `ext4.rs`, `csrc/k4.c` | ext4 |
| `pkg.rs` | l'index, la signature, les archives, les fiches |
| `settings.rs` | les réglages et les fichiers de la racine ext4 |
| `disk.rs` | les disques de Windows |
| `pckey.rs` | la clé d'installation du PC : fiche signée, téléchargement, écriture, relecture |
| `main.rs` | l'app egui |
| `bin/korin-pi-card.rs` | la même chose en ligne de commande |

Depuis la version 1.1 (09/12/2026), c'est l'installateur unique, `KorinInstaller.exe`. Sa première page demande
PC ou Raspberry Pi.

Pour le PC, une seule page choisit la clé USB (disques USB seulement, assez grands), puis vient la confirmation.
L'app lit la fiche `packages/pc/installkey.txt`, signée dans `installkey.sig` avec la clé de l'index ; c'est
`tools/pc/keyinfo.py ZIP --url URL` qui l'écrit à partir du zip publié. L'écriture a trois étapes :
télécharger le zip et vérifier sa taille et son SHA-256 ; écrire l'image qu'il contient ; la relire.
`korin-pi-card --pc-key --disk N --yes` fait de même en ligne de commande.

Pour le Pi, l'app a cinq pages :

1. l'accueil, qui lit et vérifie le dépôt ;
2. la carte ;
3. les réglages ;
4. les logiciels, par catégorie, avec la place prise ;
5. la confirmation.

Viennent ensuite l'écriture, dans un thread, avec ses cinq étapes et son journal, puis la fin.

Avant d'écrire, `disk::open_removable` verrouille et démonte chaque volume du disque : Windows refuse d'écrire
sur le disque entier là où un volume est monté. Depuis la 1.1.2, le verrou est réessayé quelques secondes,
car l'Explorateur, l'antivirus ou l'indexation ouvrent souvent la carte juste après son insertion. S'il échoue
encore, le volume est démonté de force, comme le fait Rufus, puis le verrou est retenté. Les volumes sans lettre
sont verrouillés aussi. En cas d'échec, la page de fin propose « Réessayer » (même carte, mêmes réglages) et
« Choisir une autre carte ».

Le Wi-Fi (1.2.0) : « Réseau de ce PC » liste les profils WLAN de Windows (`wlan.rs` : `WlanGetProfile` avec
`WLAN_PROFILE_GET_PLAINTEXT_KEY`, la clé en clair grâce aux droits d'administrateur) ; en choisir un remplit le nom
et la clé. WPA3 seul et l'entreprise (802.1X) sont grisés : le pilote du Pi fait WPA2 personnel. Le pays du Wi-Fi
vient de la région de Windows (`GetUserDefaultGeoName`) : sans `country=` dans `/etc/wifi.txt`, la puce garde son
réglage « monde », où la plupart des canaux 5 GHz sont interdits ou en écoute seule.

```bash
bash tools/piinstaller/build.sh
```

Il produit `build/windows/piinstaller/KorinInstaller-<version>-windows.zip` :

- `KorinInstaller.exe` (jusqu'à la 1.0 : `KorinPiInstaller.exe`) ;
- `korin-pi-card.exe` ;
- `LISEZMOI.txt`.

Il faut mingw-w64 et la cible Rust `x86_64-pc-windows-gnu`.

## 6. Essais

Sous Linux, la même commande fait une image. Avec `--tree build/sdroot --boot build/pkgboot`, elle prend une carte
construite (`build.ps1`, puis le dossier de démarrage de l'étape 3 de `publish.sh`) :

```bash
LINUX=1 bash tools/piinstaller/build.sh
```

```bash
build/pi/tools-host/korin-pi-card --image build/pi/instest/card.img --size 4G --tree build/sdroot --boot build/pkgboot --user steph --fullname Essai --password essai123 --keyb BE
```

Le 08/12/2026, une carte de 4 Go a été faite ainsi en 20 s :

- `e2fsck -fn` et `fsck.fat -n` sont propres ;
- sous QEMU raspi4b (noyau C, modules de la ligne `initramfs`, l'image en carte SD), / est monté en ext4
  (`vfs : montage / -> 0`) ;
- les services démarrent, le clavier BE est appliqué et la session de l'uid 1000 s'ouvre seule ;
- pkg monte `/boot` à la demande (`montage BOOT -> 0`).

Sur Linux, l'app se voit sous Xvfb. Les variables d'essai sont :

- `KORIN_PI_REPO` : un dossier, `packages/` d'un clone ;
- `KORIN_PI_PAGE` : `card`, `settings`, `software` ou `confirm` ;
- `KORIN_PI_IMAGE` : l'image écrite à la place d'un disque.

Ce qui n'est pas encore essayé :

- l'écriture d'une vraie carte sous Windows (lecteur de cartes, verrouillage des volumes) ;
- le premier démarrage sur un vrai Pi ;
- le téléchargement du dépôt en ligne (les essais lisent un dossier).
