# Machines virtuelles

**Machines virtuelles** crée et conduit des machines virtuelles x86-64 : un autre système (Linux, Windows, DOS, BSD…) qui tourne dans une fenêtre de Korin OS, sur un PC virtuel fait par **QEMU**. La fenêtre ressemble à celle du Gestionnaire Hyper-V de Windows. Elle s'ouvre par le menu Korin OS, catégorie **Système**.

QEMU vient du paquet **qemu** (dans [Logiciels](help:pkgman), ou `pkg install qemu` au Terminal). Sans lui, les machines se créent et se règlent, mais ne démarrent pas : un bandeau le rappelle.

![La fenêtre de Machines virtuelles](help/main.png)

## La fenêtre

- **En haut**, la barre d'outils : **Nouvelle**, **Se connecter**, **Démarrer**, **Suspendre**, **Arrêter**, **Éteindre**, **Paramètres**.
- **Au milieu**, la liste des machines : nom, état (**Arrêtée**, **Démarrage**, **En cours**, **En pause**, **Arrêt en cours**), processeurs, mémoire, durée de fonctionnement et système.
- **Dessous**, le volet de détails de la machine choisie : système, micrologiciel, processeurs, mémoire, accélération, disque dur et sa taille, DVD, réseau, son, affichage, dossier.
- **À droite**, le volet **Actions** : d'abord ce qui vaut pour l'ordinateur (**Nouvelle machine virtuelle…**, **Ajouter une machine existante…**, **Actualiser**), puis ce qui vaut pour la machine choisie. Les mêmes actions sont dans le menu **Machine** et dans le menu du bouton droit sur la liste.

Un double-clic sur une machine : **Se connecter** si elle tourne, **Paramètres…** sinon.

## Créer une machine

**Nouvelle machine virtuelle…** (Ctrl+N) ouvre l'assistant. Les étapes sont à gauche ; **Suivant** et **Précédent** passent de l'une à l'autre, **Terminer** crée la machine avec ce qui est choisi (les pages qu'on n'a pas vues gardent leurs valeurs par défaut).

1. **Nom et emplacement** : la machine est un dossier, `HOME:/VMs/<nom>` par défaut.
2. **Système et micrologiciel** : Linux, Windows ou Autre choisit des réglages adaptés pour la suite ; BIOS ou UEFI.
3. **Mémoire** : en Mo ; une machine ne reçoit pas plus que la mémoire de l'ordinateur, moins la part de Korin.
4. **Processeurs** : processeurs virtuels et cœurs de chacun, sans dépasser les cœurs de l'ordinateur ; l'accélération matérielle.
5. **Réseau** : aucun, ou NAT (la machine sort par la connexion de Korin) avec la carte virtio-net, Intel e1000 ou Realtek RTL8139.
6. **Disque dur virtuel** : un nouveau disque (un fichier qcow2 qui grandit à mesure qu'il se remplit), un disque existant, ou aucun.
7. **Installation** : l'image ISO du système à installer, ou plus tard.
8. **Son et affichage** : Intel HD Audio ou AC97, affichage standard (VGA) ou virtio-vga, tablette USB.
9. **Résumé**, puis **Terminer** : le dossier, son `vm.ini` et le disque sont créés (le disque, au premier démarrage si QEMU n'est pas encore installé).

## Démarrer, arrêter

- **Démarrer** lance QEMU : la machine s'ouvre dans sa propre fenêtre. **Se connecter** remet cette fenêtre devant.
- **Arrêter** demande au système de la machine de s'arrêter, comme le bouton d'alimentation d'un PC (ACPI) : il enregistre et s'éteint.
- **Éteindre** coupe la machine tout de suite, comme si on la débranchait.
- **Suspendre** fige la machine ; **Reprendre** la relance là où elle était. **Redémarrer** est le bouton de remise à zéro.
- **Insérer un disque (ISO)…** et **Éjecter le DVD** changent le DVD, même pendant la marche.

Fermer Machines virtuelles n'arrête pas les machines : rouverte, l'app les retrouve.

## Paramètres

**Paramètres…** (Ctrl+P) montre les réglages à la manière d'Hyper-V : à gauche **Matériel** (Micrologiciel, Mémoire, Processeur, Disque dur, DVD, Réseau, Son, Affichage) et **Gestion** (Nom, Accélération). Le matériel ne change que machine arrêtée ; le DVD et le nom changent à tout moment.

- **Disque dur** : un autre fichier (qcow2, img, vmdk, vdi, vhdx), **Agrandir** (le disque grandit ; agrandissez ensuite la partition dans le système de la machine), **Créer** un disque s'il n'y en a pas, **Retirer le disque** (le fichier reste).
- **Accélération** : **matérielle** par l'hyperviseur de Korin quand il est là, sinon l'émulation logicielle de QEMU, plus lente.

## Renommer, supprimer

**Renommer…** (F2) change le nom ; une machine arrêtée rangée dans `HOME:/VMs` change aussi de dossier. **Supprimer…** efface son réglage, ses variables UEFI et son journal, puis demande s'il faut effacer aussi son disque dur : **Non** le garde. Un disque pris ailleurs (un disque existant) n'est jamais effacé.

## Les fichiers

Chaque machine est un dossier : `vm.ini` (ses réglages, un texte à lire), `disk.qcow2`, `efivars.fd` (UEFI) et `qemu.log`, le journal de QEMU (**Journal de QEMU** l'ouvre). Une machine rangée ailleurs que dans `HOME:/VMs` est notée dans `HOME:/etc/vmmanager.txt` ; **Ajouter une machine existante…** reprend un dossier qui a son `vm.ini`.
