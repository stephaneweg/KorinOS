# Aube : une distribution Linux pour Raspberry Pi 4

Projet **indépendant de Korin OS** : Debian 13 « trixie » arm64, bureau GTK dans l'esprit d'elementary OS
(barre en haut, dock en bas, coins arrondis, police Inter), Chromium, outils de développement.

## Contenu
| Domaine | Choix |
|---|---|
| Base | Debian trixie arm64, noyau `linux-image-arm64` + `raspi-firmware` (démarrage Pi 4 direct, sans U-Boot) |
| Pilotes | KMS `vc4-kms-v3d` (Mesa V3D/Vulkan), Wi-Fi/Bluetooth Broadcom (`firmware-brcm80211`, `bluez-firmware`), Ethernet, son HDMI/jack via PipeWire, USB |
| Systèmes de fichiers | racine **ext4**, démarrage **FAT32** ; en plus exFAT, NTFS |
| Bureau | XFCE (session) + thème GTK3 **Aube** maison (`overlay/usr/share/themes/Aube`), icônes elementary-xfce, dock Plank, LightDM |
| Navigateur | **Chromium** (Google ne publie pas Chrome pour Linux arm64 ; même moteur) |
| Développement | gcc/g++, clang, make/cmake/ninja, gdb, valgrind, git, **Rust** (rustc/cargo), Go, Python 3, Node.js, JDK, libgtk-3-dev, Geany |

## Construire
Sur Debian/Ubuntu (x86_64 ou arm64), en root :

    sudo apt install debootstrap qemu-user-static binfmt-support parted dosfstools e2fsprogs rsync xz-utils
    sudo ./build.sh                       # produit build/aube-pi4.img.xz
    xzcat build/aube-pi4.img.xz | sudo dd of=/dev/sdX bs=4M status=progress conv=fsync

Variables : `HOSTNAME_ USERNAME_ USERPASS_ TIMEZONE_ LOCALE_ KBLAYOUT_ IMG_SIZE` (voir `config/aube.conf`).
Compte par défaut `aube` / `aube` (changement demandé à la première connexion). Au premier démarrage, la
partition racine est agrandie à la taille de la carte.

## Structure
- `build.sh` : image, debootstrap, chroot, compression
- `scripts/chroot-setup.sh` : paquets, locales, utilisateur, services, config.txt
- `config/packages.list` : liste des paquets
- `overlay/` : fichiers copiés tels quels (thème, panneau, dock, LightDM, service de premier démarrage)

## État
Écrit mais **non testé** (pas de matériel ni de build complet dans l'environnement de création) :
attendez-vous à quelques ajustements au premier essai (noms de paquets, réglages du panneau XFCE).
Pour des pilotes « strictement nécessaires », l'étape suivante est un noyau sur mesure (`make bcm2711_defconfig`).
