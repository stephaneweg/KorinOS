# Machines virtuelles

**Machines virtuelles** crée et conduit des machines virtuelles x86-64 : un autre système (Linux, Windows, DOS, BSD…) qui tourne dans une fenêtre de Korin OS, sur un PC virtuel fait par **QEMU**. La fenêtre ressemble à celle du Gestionnaire Hyper-V de Windows. Elle s'ouvre par le menu Korin OS, catégorie **Système**.

QEMU vient du paquet **qemu** (dans [Logiciels](help:pkgman), ou `pkg install qemu` au Terminal). Sans lui, les machines se créent et se règlent, mais ne démarrent pas : un bandeau le rappelle.

![La fenêtre de Machines virtuelles](help/main.png)

## La fenêtre

- **En haut**, la barre d'outils : **Nouvelle**, **Se connecter**, **Démarrer**, **Suspendre**, **Arrêter**, **Éteindre**, **Paramètres**.
- **Au milieu**, la liste des machines : nom, état (**Arrêtée**, **Démarrage**, **En cours**, **En pause**, **Arrêt en cours**), processeurs, mémoire, durée de fonctionnement et système.
- **Dessous**, le volet de détails de la machine choisie, en onglets (voir plus bas) : **Résumé**, **Mémoire**, **Processeur**, **Réseau**, **Disque**.
- **À droite**, le volet **Actions** : d'abord ce qui vaut pour l'ordinateur (**Nouvelle machine virtuelle…**, **Ajouter une machine existante…**, **Actualiser**), puis ce qui vaut pour la machine choisie. Les mêmes actions sont dans le menu **Machine** et dans le menu du bouton droit sur la liste.

Un double-clic sur une machine (ou sur sa miniature) montre son écran : **Se connecter** si elle tourne ; arrêtée, elle démarre d'abord, puis son écran s'ouvre, comme dans Hyper-V.

## Le volet de détails

- **Résumé** : la **miniature de l'écran** de la machine qui tourne (relue toutes les deux secondes, tant que la fenêtre de Machines virtuelles se voit), son système, sa durée de fonctionnement, l'accélération réellement utilisée (l'hyperviseur Korin ou l'émulation de QEMU), ses processeurs et l'usage qu'elle fait de ceux de l'ordinateur, sa mémoire, son réseau, son disque.
- **Mémoire** : la mémoire de démarrage, celle que QEMU a attribuée, la mémoire du process de QEMU, celle de l'ordinateur.
- **Processeur** : les processeurs virtuels, l'utilisation (en % de l'ordinateur), les threads de QEMU, l'accélération, l'état de l'hyperviseur Korin.
- **Réseau** : la carte, le mode NAT, l'adresse de la machine (10.0.2.15, donnée par le DHCP de QEMU ; passerelle 10.0.2.2, DNS 10.0.2.3) et ses connexions.
- **Disque** : le fichier, son format, la taille du disque et celle du fichier, les octets lus et écrits depuis le démarrage, le DVD.

## Créer une machine

**Nouvelle machine virtuelle…** (Ctrl+N) ouvre l'assistant. Les étapes sont à gauche ; **Suivant** et **Précédent** passent de l'une à l'autre, **Terminer** crée la machine avec ce qui est choisi (les pages qu'on n'a pas vues gardent leurs valeurs par défaut).

1. **Nom et emplacement** : la machine est un dossier, `HOME:/VMs/<nom>` par défaut.
2. **Système et micrologiciel** : Linux, Windows, **DOS / Windows 3.x**, **Windows 95 / 98**, Autre ou Korin OS choisit des réglages adaptés pour la suite ; BIOS ou UEFI ; la **machine** : **q35** (PCIe, AHCI : les systèmes récents) ou **pc** (i440fx, IDE, ISA : DOS, Windows 3.x et 9x).
3. **Mémoire** : en Mo ; une machine ne reçoit pas plus que la mémoire de l'ordinateur, moins la part de Korin.
4. **Processeurs** : processeurs virtuels et cœurs de chacun, sans dépasser les cœurs de l'ordinateur ; l'accélération matérielle.
5. **Réseau** : aucun, ou NAT (la machine sort par la connexion de Korin) avec la carte virtio-net, Intel e1000, Realtek RTL8139, NE2000 (PCI ou ISA) ou AMD PCnet.
6. **Disque dur virtuel** : un nouveau disque (un fichier qcow2 qui grandit à mesure qu'il se remplit), un disque existant, ou aucun.
7. **Installation** : l'image ISO du système à installer, ou plus tard ; un **lecteur de disquette** (A:) et la disquette de démarrage.
8. **Son et affichage** : Intel HD Audio, AC97 ou Sound Blaster 16 (avec l'AdLib), affichage standard (VGA), virtio-vga ou Cirrus Logic, tablette USB.

Les préréglages anciens : **DOS / Windows 3.x** (machine pc, BIOS, 32 Mo, 1 processeur, disque IDE, disquette, Sound Blaster 16, NE2000 ISA, Cirrus Logic, sans USB) et **Windows 95 / 98** (pc, 128 Mo, Sound Blaster 16, AMD PCnet, Cirrus Logic).

## Les disquettes

Une machine qui a un lecteur de disquette (assistant, page **Installation**, ou **Paramètres › Disquette**) démarre sur la disquette qui y est, puis sur le disque dur. Pour installer un système depuis plusieurs disquettes (Windows 3.11, par exemple), changez de disquette pendant la marche, quand le programme d'installation le demande : **Changer de disquette…** (Ctrl+F, volet Actions, menu **Machine**, menu du bouton droit) s'ouvre dans le dossier de la disquette d'avant ; **Éjecter la disquette** vide le lecteur. La disquette en cours est dans le volet de détails (**Résumé**, **Disque**) et la dernière est retenue dans `vm.ini`. Les images : `.img`, `.ima`, `.vfd`, `.dsk` (720 Ko, 1,44 Mo, 2,88 Mo…) ; **Paramètres › Disquette** la protège en écriture.
9. **Résumé**, puis **Terminer** : le dossier, son `vm.ini` et le disque sont créés (le disque, au premier démarrage si QEMU n'est pas encore installé).

## Une machine Korin OS

Le type de système **Korin OS** fait une machine qui démarre sur une **copie du système qui tourne** : pas d'image ISO à trouver ni d'installation. L'étape **Système Korin** remplace celle du disque :

- le disque de la machine reçoit le chargeur, le noyau et l'initrd (pris sur la partition de démarrage, `/boot`), puis le système de base (`/bin`, `/sbin`, `/sys`, `/lib`, `/res`, `/etc`) ;
- la liste montre les logiciels installés (les apps de `/apps`, les outils de `/devtools`, d'autres dossiers), avec leur taille : cochez ceux à recopier aussi (**Cocher / décocher** ou un double-clic, **Tout**, **Aucun**) ; dessous, le total, la taille du disque et la place libre ;
- **Place libre en plus** : ce qui reste libre dans la machine.

**Terminer** fait le disque (`disk.qcow2` : une partition « KORIN OS » en FAT32 ; le fichier ne prend que ce qui est écrit), en montrant la progression ; **Annuler** l'arrête et retire la machine.

La machine part **propre** : ni `/home`, ni les comptes et mots de passe (`shadow.ini`), ni le Wi-Fi, ni les comptes en ligne, ni le coffre à secrets ne sont recopiés ; elle démarre comme un ordinateur neuf, avec le compte « Utilisateur ». Elle a le matériel que Korin PC pilote : UEFI, disque NVMe, réseau USB (`usb-net`), son HD Audio, tablette USB. Le journal de son noyau va dans `korin-debug.log` (**Journal du noyau**).

Si la partition de démarrage ne se lit pas (elle ne se monte que pour l'administrateur), **Administrateur…** le demande.

## Démarrer, arrêter

- **Démarrer** lance QEMU, sans fenêtre : la machine tourne, sa miniature est dans le volet de détails. **Se connecter** (ou un double-clic) ouvre son écran, pour s'en servir au clavier et à la souris ; le fermer le cache seulement, la machine continue.
- **Arrêter** demande au système de la machine de s'arrêter, comme le bouton d'alimentation d'un PC (ACPI) : il enregistre et s'éteint.
- **Éteindre** coupe la machine tout de suite, comme si on la débranchait.
- **Suspendre** fige la machine ; **Reprendre** la relance là où elle était. **Redémarrer** est le bouton de remise à zéro.
- **Insérer un disque (ISO)…** et **Éjecter le DVD** changent le DVD, même pendant la marche.

Fermer Machines virtuelles n'arrête pas les machines : rouverte, l'app les retrouve.

## Paramètres

**Paramètres…** (Ctrl+P) montre les réglages à la manière d'Hyper-V : à gauche **Matériel** (Micrologiciel et machine, Mémoire, Processeur, Disque dur, DVD, Disquette, Réseau, Son, Affichage) et **Gestion** (Nom, Accélération). Le matériel ne change que machine arrêtée ; le DVD, la disquette et le nom changent à tout moment.

- **Disque dur** : un autre fichier (qcow2, img, vmdk, vdi, vhdx), **Agrandir** (le disque grandit ; agrandissez ensuite la partition dans le système de la machine), **Créer** un disque s'il n'y en a pas, **Retirer le disque** (le fichier reste).
- **Accélération** : **matérielle** par l'hyperviseur de Korin quand il est là, sinon l'émulation logicielle de QEMU, plus lente.

## Renommer, supprimer

**Renommer…** (F2) change le nom ; une machine arrêtée rangée dans `HOME:/VMs` change aussi de dossier. **Supprimer…** efface son réglage, ses variables UEFI et son journal, puis demande s'il faut effacer aussi son disque dur : **Non** le garde. Un disque pris ailleurs (un disque existant) n'est jamais effacé.

## Les fichiers

Chaque machine est un dossier : `vm.ini` (ses réglages, un texte à lire), `disk.qcow2`, `efivars.fd` (UEFI) et `qemu.log`, le journal de QEMU (**Journal de QEMU** l'ouvre). Une machine rangée ailleurs que dans `HOME:/VMs` est notée dans `HOME:/etc/vmmanager.txt` ; **Ajouter une machine existante…** reprend un dossier qui a son `vm.ini`.
