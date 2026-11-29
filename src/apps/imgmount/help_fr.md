# Images disque

**Images disque** monte un fichier image comme un disque : une disquette (`.img`, `.ima`, `.vfd`, `.flp`), un vieux disque ou une carte copiés octet pour octet (`.img`, `.dsk`, `.bin`, `.raw`, `.hdd`, un `.vhd` fixe), l'image d'une seule partition, ou l'image d'un CD, d'un DVD ou d'un Blu-ray (`.iso`, `.udf`), y compris les ISO d'installation (Windows, Linux). L'app montre la table de partitions de l'image et le système de fichiers de chaque partition, puis monte celle qu'on choisit dans `/media`, où Fichiers et toutes les applications la voient comme une clé USB. Elle s'ouvre par le menu Korin OS, catégorie **Système**.

![La fenêtre d'Images disque](help/main.png)

## Ouvrir une image

- **Ouvrir une image…** (Ctrl+O) : choisissez le fichier. L'image apparaît dans la liste avec ce qu'elle contient : « disquette » ou « disque entier » quand elle n'a pas de table de partitions, sinon « MBR » ou « GPT » et une ligne par partition (numéro, type, système de fichiers et étiquette, taille).
- **Depuis Fichiers** : clic droit sur l'image, **Monter l'image**. Un double-clic sur un `.img`, `.ima`, `.vfd`, `.flp`, `.dsk`, `.vhd`, `.hdd` ou `.iso` fait de même : l'image est ouverte et ses volumes sont montés aussitôt. Une `.iso` de GameCube ou de Wii n'est pas un disque à monter : Images disque la passe à l'émulateur GameCube.

Korin lit **FAT12** (disquettes), **FAT16** (vieux disques), **FAT32**, **exFAT**, **ext4**, et les disques optiques : **ISO 9660** avec ses extensions **Joliet** (noms longs) et **Rock Ridge** (noms et dates de Linux), et **UDF** (DVD, Blu-ray, ISO d'installation de Windows, dont l'essentiel n'est qu'en UDF). Une partition NTFS, ext2 ou ext3 est montrée, mais ne se monte pas.

**Une ISO hybride** (une ISO d'installation qui démarre aussi depuis une clé) a une table de partitions devant son système ISO : la liste montre l'**Image entière** (l'ISO, montée sur `/media/imgN`) et ses partitions (souvent une partition EFI en FAT, sur `/media/imgNpK`). Monter l'image monte l'ISO et la partition EFI ; la partition qui ne fait que recouvrir l'ISO n'est pas montée une seconde fois.

## Monter et démonter

1. Choisissez la ligne de l'image (tous ses volumes) ou celle d'une partition.
2. **Monter** (Ctrl+M), ou double-clic sur la ligne. Cochez d'abord **Monter en lecture seule** pour ne rien pouvoir y écrire. Un disque optique (ISO 9660, UDF) l'est toujours : y créer, effacer ou renommer est refusé.
3. La colonne **Monté sur** donne le dossier : `/media/img0` pour une image sans table (img0 : la première image servie), `/media/img0p1` pour la partition 1 de l'image 0, `/media/img1p2` pour la partition 2 de l'image 1, etc. **Ouvrir dans Fichiers** l'y ouvre.

La première fois qu'une image est montée, Korin la **sert** comme un disque (le service `imgblk`, sous le nom `img0`, `img1`…) : c'est une opération d'administrateur, une carte demande votre mot de passe. Monter d'autres partitions de la même image ne le redemande pas.

**Démonter** (Ctrl+D) détache le volume choisi (ou tous ceux de l'image). Si des fichiers y sont encore ouverts, l'app le dit et demande s'il faut démonter quand même. Quand plus aucun volume de l'image n'est monté, Korin la libère de lui-même au bout de quelques secondes : le fichier image peut alors être copié, déplacé ou effacé. Le bouton d'éjection d'un volume `/media/img…` dans Fichiers, ou Éjecter dans Disques, démonte de la même façon.

**Retirer de la liste** démonte les volumes de l'image et l'enlève de la liste.

Plusieurs images peuvent être montées en même temps (dix au plus). Korin tient huit volumes montés en tout, le système compris.

## En ligne de commande

| Commande | Effet |
|---|---|
| `imgmount -l IMAGE` | la table et les systèmes de fichiers de l'image, sans la monter |
| `sudo imgmount [-r] IMAGE [PARTITION]` | sert l'image et monte ses volumes (`-r` : en lecture seule ; `PARTITION` : `1` ou `p1`, celle-ci seulement ; `0` : l'ISO d'une image hybride) |
| `imgmount` | les images servies et leurs volumes montés |
| `imgmount -u /media/img0p1` | démonte ce volume ; `imgmount -u img0` : tous ceux de l'image 0 |

## Bon à savoir

- Ce que Korin écrit sur une disquette ou un vieux disque reste lisible par DOS et Windows : un nom court comme `README.TXT` est écrit tel quel, un nom long reçoit aussi un nom court (`NOUVEA~1.TXT`).
- La racine d'une disquette (et de tout disque FAT12 ou FAT16) a un nombre fixe d'entrées (224 sur une disquette de 1,44 Mo) : quand elle est pleine, créez un dossier.
- Une image dont le fichier n'est pas modifiable (droits, volume en lecture seule) est servie en lecture seule.
- Sur un disque optique, un fichier de plus de 4 Go se lit (ISO 9660 niveau 3, UDF) ; les liens symboliques de Rock Ridge ou d'UDF ne sont pas montrés (Korin n'en a pas).
