# Montages par compte : Google Drive dans le dossier de l'utilisateur

*État (19/12/2026) : étape 1 faite pour Google Drive (vfs, init2, Fichiers ; voir docs/GDRIVE.md, « Montages par
compte ») ; restent telnetd et la console (`VFS_SESSION`), smbfs (étape 4), l'étape 2.*

*Étude du 09/12/2026. Demande de l'utilisateur : le volume Google Drive appartient à un compte, il ne demande pas
d'élévation, il est monté à l'ouverture de la session et démonté à sa fermeture ; si A et B montent chacun leur
Drive, chacun ne voit que le sien, y compris pour des sessions à distance (telnet) sous des comptes différents.*

## 1. Aujourd'hui

| | Ce qui se passe |
|---|---|
| Qui sert le Drive | `gdrivefs`, lancé par vfs **sous l'uid de celui qui monte** (`SYS_SPAWN_AS`, vfs.c) ; il prend ses jetons dans l'oauthd de ce compte (`oauth.<uid>`), qu'un autre compte ne peut pas lire (O1, E48) |
| Où | `/net/netN`, dans la table unique des volumes de vfs (`VOL_MAX` = 8) et des points de montage (path.c, `MAP_MAX` = 32) |
| Qui le voit | **tout le monde** : access.c laisse `/tmp`, `/media`, `/net` et `/home/public` à tous (« propriétaire du montage : plus tard »). B lit et écrit le Drive de A par `/net/net0`, avec les jetons de A : c'est une fuite |
| Retenu pour les démarrages suivants | Fichiers écrit la ligne dans `/etc/mounts.txt`, fichier du système (E72) : **d'où l'élévation** (`mounts_set` → `ui_elevate`) |
| Remonté au démarrage | par vfs, en uid 0 (`mount_uid` = 0) : gdrivefs tourne alors en root et demande ses jetons à l'oauthd du système, pas à celui du compte ; probablement en échec (pas essayé) |

Le montage lui-même ne demande pas l'élévation : `monter_permis` (vfs.c) laisse un compte monter une source du
réseau (`gdrive:`, `smb:`, `//`) ou amovible sous `/media/` ou `/net/`.

## 2. Ce qui est proposé (étape 1) : le Drive dans le dossier du compte

**Point de montage : `/home/<compte>/GDrive/<nom>`** (décision de l'utilisateur, 09/12 : le `home =` du compte dans
`/etc/users.ini`, puis `GDrive/`, puis le nom du Drive, `perso` par défaut ; plusieurs Drives possibles :
`GDrive/perso`, `GDrive/travail`…). `<nom>` est celui du compte OAuth `gdrive/<nom>` et de la source `gdrive:<nom>`.
`GDrive` est un dossier ordinaire du compte, créé au premier montage ; chaque `<nom>` dessous est un point de montage.
**Montage par session** : monté à l'ouverture de la session du compte, démonté à sa fermeture (2.3).

L'isolation vient des règles qui existent déjà : access.c refuse à un compte le dossier d'un autre
(`home_autre`, sauf une règle accordée par `/etc/access.ini`). Un volume monté dans `/home/A/` est donc à A seul,
pour tout ce qui passe par un chemin externe : Fichiers, le shell, telnet, les apps. Rien de nouveau à inventer pour
la lecture et l'écriture.

### 2.1 vfs

- `monter_permis` : accepter aussi pour un compte un point **dans son propre dossier** (sous `home_compte(uid)`,
  jamais le dossier d'un autre, jamais `..`), et seulement une source du réseau (`gdrive:`, `smb:`, `//`), pas une
  partition (C4, E26). Pour `gdrive:<nom>`, le point attendu est `<home>/GDrive/<nom>` ;
- Le volume retient **son compte** (`struct volume` : `u32 owner`, l'uid qui l'a monté ; 0 : le système). Sert au
  démontage de la session (2.3), à la liste des volumes (un compte ne voit pas dans Fichiers les volumes des autres)
  et à `VFS_UNMOUNT` (seuls le compte et l'uid 0 démontent).
- Le dossier du point est créé au montage s'il manque (à vérifier : comment le montage dans un dossier traite un
  dossier absent depuis l'arbre Unix du 15/11) ; vide une fois démonté.
- `VOL_MAX` passe de 8 à 16 : chaque compte connecté peut avoir ses volumes.

### 2.2 La liste des montages du compte

**`HOME:/etc/mounts.txt`**, le même format que `/etc/mounts.txt` (« `/home/A/GDrive/perso = gdrive:perso, gdrivefs` »),
au même endroit que les autres réglages personnels (`conf_path_uid`, comme `startup.txt`, `session.off`). Fichiers
l'écrit sous l'uid du compte : **plus d'élévation**. `/etc/mounts.txt` garde les montages du système (partitions,
`/media/sd1`…).

Les comptes des partages SMB suivent le même chemin : aujourd'hui dans `/etc/smbfs.ini` (système), ils passent dans
`HOME:/etc/smbfs.ini` ; un partage monté par un compte va dans son dossier (`HOME:/Réseau/<partage>` ou `/net/…`
pour un partage monté par l'administrateur pour tous).

### 2.3 Ouverture et fermeture de la session

Une seule porte dans vfs : une requête `VFS_SESSION (uid, ouverte | fermée)`, acceptée de l'uid 0 seulement
(init2, telnetd, console).

- **Ouverte** : vfs lit `HOME:/etc/mounts.txt` du compte et monte chaque ligne avec `mount_uid` = ce compte (gdrivefs
  sous son uid, avec ses jetons). Un compteur de sessions par uid : la deuxième session du même compte (le bureau
  plus un telnet) ne remonte rien.
- **Fermée** : compteur à zéro → les volumes dont `owner` est ce compte sont démontés. gdrivefs envoie à Google les
  fichiers encore dans son tampon (`HOME:/gdrive/spool`) avant de s'arrêter : le démontage attend la fin de ces envois
  (borné ; ce qui reste dans le tampon repart au montage suivant).

Qui l'appelle :
- le bureau : init2, à l'ouverture (`startup_si_ouverte`) et à la fermeture (`logout_request`, avant
  `plat_logout`) ; à l'arrêt de la machine, la fermeture de la session d'abord ;
- telnet : telnetd, après `rp_account` (le compte connecté) et à la fin du shell ; la console de même.

Un jeton expiré au remontage : le montage échoue proprement, et Fichiers propose « Se reconnecter à Google Drive… »
quand on ouvre le dossier (aujourd'hui : le journal dit « oauth browser gdrive/NOM »).

### 2.4 Fichiers

- « Se connecter à Google Drive… » demande le nom (`perso` proposé), monte sur `HOME:/GDrive/<nom>` et écrit
  `HOME:/etc/mounts.txt` : plus d'élévation.
- Le Drive apparaît dans les emplacements (barre de gauche) du compte ; la liste des volumes ne montre pas ceux des
  autres comptes.
- Démonter retire la ligne de `HOME:/etc/mounts.txt` ; le compte OAuth reste.
- Migration : une ligne `netN = gdrive:…` de `/etc/mounts.txt` est déplacée au premier montage dans le
  `HOME:/etc/mounts.txt` du compte dont l'oauthd a `gdrive/NOM` (ou, plus simple, retirée : on se reconnecte).

### 2.5 Ce que ça règle

| Demande | Étape 1 |
|---|---|
| Pas d'élévation | oui : tout se passe dans le dossier du compte |
| Monté à l'ouverture, démonté à la fermeture | oui (2.3) |
| A et B ne voient chacun que leur Drive | oui : `/home/A/GDrive/perso` et `/home/B/GDrive/perso`, chacun refusé à l'autre |
| Deux sessions telnet sous deux comptes | oui : même règle, l'identité vient du noyau |
| Le même chemin pour tous (`/net/net0`) | non : chacun a le sien, `HOME:/GDrive/perso` (le même texte, pas le même dossier) |

## 3. Étape 2 (si on la veut) : un point de montage « virtuel » par compte

Le même chemin (`/net/net0`) qui mène à un volume différent selon le compte qui demande, comme les espaces de noms
de montage de Linux, en plus simple.

Faisable : vfs connaît le compte de chaque requête (`pid_uid`, fiche `struct pr`). Ce qui change :
- la table des points (path.c, `chemins_v`) prend un **propriétaire** par entrée (0 : tout le monde) ; la recherche
  au plus long préfixe ne retient que les entrées du système et celles du compte appelant ; deux comptes peuvent
  avoir chacun une entrée `/net/net0` ;
- les noms internes restent uniques (`net0`, `net0b`…) : le cache des noms (ncache) et les tampons, indexés par nom
  interne, ne mélangent rien ;
- la liste d'un dossier qui contient des points (`/net`) ne montre que ceux du compte ;
- `point_pris`, `point_de`, `points_retirer`, le démontage et `VFS_MOUNTS` (liste) filtrent par compte ;
- un process de l'uid 0 (services) voit les points du système et, pour un service qui agit pour un compte (le
  transfert d'appel SVC_FORWARD de vfs), ceux du compte de la requête d'origine.

Coût : moyen, au cœur de vfs (path.c, vfs.c, la liste des volumes) ; risque de régression sur la résolution des
chemins, à couvrir par des essais (deux comptes, mêmes points, telnet). L'étape 1 donne déjà l'isolation : l'étape 2
n'apporte que le même chemin pour tous. À décider après l'étape 1.

## 4. Ordre proposé

1. vfs : `owner` des volumes, `monter_permis` dans le dossier du compte, `VOL_MAX` 16, `VFS_SESSION` avec compteur.
2. init2 (ouverture, fermeture, arrêt), telnetd et la console : `VFS_SESSION`.
3. Fichiers : `HOME:/GDrive/<nom>`, `HOME:/etc/mounts.txt`, plus d'élévation, liste des volumes par compte ; migration de
   l'ancienne ligne.
4. smbfs : comptes et montages dans le dossier du compte (même mécanique).
5. Essais QEMU (PC) : deux comptes, le bureau et un telnet, le faux Drive (`tools/nettest/gdrivesrv.py`) : A ne voit
   pas le Drive de B, démontage à la fermeture, remontage à l'ouverture, envoi en cours au démontage.
6. Doc : `docs/GDRIVE.md`, `docs/SMB.md`, `docs/FICHIERS.md`.
7. (Plus tard, si voulu) l'étape 2.
