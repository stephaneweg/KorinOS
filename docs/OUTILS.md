# Les commandes Unix (`/bin`)

Réécrites en assembleur d'après les outils d'Onyx (`user/BinUtils`), dans le selfhost. Chacune est
un petit programme de `src/bin/<nom>/`, sur le socle `src/inc/tool.inc` (l'équivalent de `tool.h`
d'Onyx). `sh` ([SHELL.md](SHELL.md)) les trouve par `PATH` (`/bin`). Elles se lancent aussi d'un
programme C, avec des arguments sans limite de longueur.

| Commande | Options |
|---|---|
| `cat` | fichiers, `-` : entrée standard |
| `ls` | `-a`, `-l` (`drwxr-xr-x taille nom` ; le bit x : vfs), `-C` (en colonnes), `-1`, `--color[=QUAND]`, trié ; voir plus bas |
| `cp` | `-r`, source(s) destination |
| `mv` | sans copie sur un volume, un fichier recopié d'un volume à l'autre |
| `rm` | `-f`, `-r` |
| `mkdir` | `-p` |
| `chmod` | `755`, `+x`, `a-x`, `u=rwx,go=r` : seul `x` compte (l'index des exécutables de vfs, [FICHIERS.md](FICHIERS.md)) |
| `rmdir`, `touch` (`-c`), `basename` (suffixe), `dirname`, `pwd`, `sleep`, `echo` (`-n`), `true`, `false`, `test`, `clear` | |
| `head`, `tail` | `-n N`, `-N` |
| `wc` | `-l`, `-w`, `-c` |
| `tee` | `-a` |
| `tr` | `-d`, plages `a-z`, `\n`, `\t` |
| `cut` | `-d C -f 1,3-5`, `-c 2-4` |
| `sort` | `-r`, `-n`, `-u` (tri fusion, stable) |
| `uniq` | `-c`, `-d`, `-u` |
| `grep` | `-E`, `-i`, `-v`, `-n`, `-c`, `-l`, `-q`, `-e` |
| `sed` | `-n`, `-E`, `-e` ; adresses (numéro, `$`, `/motif/`, plages) ; `s` (`g`, `p`, `&`, `\1`), `d`, `p`, `q` |
| `find` | `-name`, `-type f\|d`, `-maxdepth` |
| `arc` | archives, sur ArchiveKit : `arc l\|t archive` (lister, vérifier), `arc x archive [dossier]`, `arc c archive [-0..-9] fichiers` (format d'après `.zip`, `.tar`, `.tgz`, `.tar.gz`, `.gz`), `arc f` (formats) |
| `zip` | ZIP comme Info-ZIP, sur ArchiveKit : `zip [-r] [-0..-9] [-j] [-k] [-q] [-p DOSSIER] archive chemins`, `zip -d archive noms` (motifs `*` `?`, ou un dossier) ; une archive qui existe est réécrite à côté (`.tmp`) puis remplacée. `arc` reste l'outil à lettres (TAR, tar.gz, gz aussi) |
| `unzip` | `[-l\|-v\|-t\|-p] [-o\|-n] [-j] [-q] [-d dossier] archive [noms] [-x noms]` ; sans `-o`/`-n`, demande avant de remplacer ; pas d'entrées chiffrées (`-P` refusé) |
| `diff` | `-q` ; sorties `2c2`, `5a6,7`, `8,9d7` avec `<`, `---`, `>` ; codes 0 pareils, 1 différents, 2 erreur |
| `ed` | l'éditeur de lignes d'Onyx : `-p invite` ; adresses `N . $ +N -N /re/ ?re? 'x , ;` ; `a i c d j p n l s m t k g v r w W wq e E f = u q Q h H` (regex de `sed`) |
| `nl` | `-b a` (aussi les lignes vides) ; plusieurs fichiers : un seul texte |
| `hexdump` | `-s position`, `-n nombre` (décimal ou `0x`) |
| `date` | `-u`, `+FORMAT` (`%Y %m %d %H %M %S %y %F %T %s %n %%`) ; ne règle pas l'horloge |
| `uname` | `-a -s -n -r -v -m -p` : Korin, `hostname =` de `etc/system.ini`, version du paquet `armpi`, niveau d'ABI des kits (`etc/pkg/abi`) |
| `df` | `[volume ou chemin...]` : système de fichiers, taille, pris, libre, étiquette (`VFS_VOLUMES`, `FS_INFO`) |
| `sysstat` | `[pid \| nom]` : appels système par seconde (mesurés sur une seconde) et en tout ; pour un process, ses 8 appels les plus fréquents (`SYS_PROC_STATS`, [ABI.md](ABI.md)) |
| `volume` | la sortie principale du mixer : `volume [0..100 \| mute \| unmute \| toggle]`, `volume output [auto\|jack\|hdmi\|usb\|n°\|nom]`, `volume apps`, `volume app <nom\|pid> <0..100\|mute\|unmute>` ; `soundctl` reste l'outil complet, par numéros |
| `wget` | `[-O fichier] [-q] [-S] URL` : HTTP seulement (redirections suivies, 5 au plus) ; le corps sur la sortie standard sans `-O`. HTTPS refusé : pas de TLS pour l'assembleur. **En clair** : la page peut être lue ou changée en route ; ne pas s'en servir pour un programme ou un script à lancer (pkg, curl et git vérifient, eux, TLS) |
| `nslookup` | `nom` : l'adresse IPv4, par le serveur DNS du bail |
| `netstat` | `-t`, `-u`, `-l`, `-i` : interfaces, configuration IP, sockets de tout le système (op `NET_OP_SOCKETS` de netd, `net_sockets` de NetKit) |
| `whois` | `[-h serveur] [-p port] domaine [serveur]` : whois.iana.org, puis le serveur de son `refer:` |
| `ftp` | `[-u utilisateur] [-p mot de passe] [hôte [port]]`, commandes sur l'entrée standard : `open`, `user`, `ls`, `dir`, `cd`, `cdup`, `pwd`, `get`, `put`, `mget`, `mput`, `delete`, `mkdir`, `rmdir`, `rename`, `size`, `lcd`, `lpwd`, `quote`, `close`, `bye` ; passif, binaire, pas de FTPS : **le mot de passe et les fichiers passent en clair**, à réserver au réseau local. `sh` interactif (telnet) ne donne pas le clavier à ses programmes : `ftp hôte < commandes.txt`, ou un tube |
| `mount` | sans argument : les volumes ; `VOLUME:` le remonte (source de `mounts.txt`, ou `blk.usbNp1`) ; `VOLUME: source [service]` |
| `umount` | `POINT \| VOLUME` (23/11/2026) : démonte un volume (`/media/ram`, `/net/…`), la mémoire d'un ramfs est rendue ; `/` jamais ; pour une clé, `eject` (il écrit d'abord les fichiers ouverts) |
| `eject` | `[-f] [/media/usbn \| /media/imgNpK]` : les entrées des fichiers ouverts écrites (`FS_SYNC` de fatfs), refusé s'il en reste sans `-f`, puis démonté ; cartes jamais ; le volume d'une image disque (source `blk.img…`, 29/11/2026) s'il est nommé |
| `imgmount` | (29/11/2026, [FICHIERS.md](FICHIERS.md) 4.7) `-l IMAGE` : table et systèmes de fichiers de l'image ; `[-r] IMAGE [PARTITION]` : la sert (`imgblk -t imgN`, uid 0 : `sudo`) et monte ses volumes sur `/media/imgN` (sans table, ou l'ISO d'une image hybride : partition 0) ou `/media/imgNpK` ; ISO 9660 et UDF par isofs, toujours en lecture seule ; `-s 2048` (essai) : l'image présentée en secteurs de 2048, comme un lecteur de CD ; sans argument : les images servies ; `-u [-f] POINT\|imgN` : démonte un volume, ou tous ceux de l'image imgN (l'image est libérée ensuite) |
| `mkfs` | `[-t auto\|fat32\|exfat\|ext4] [-L étiquette] [-c octets] [-y] [-f] [--card] VOLUME \| blk.PARTITION` : FAT32, exFAT (`src/lib/exfat`) ou ext4 (`src/lib/ext4`, pas remonté tant qu'il n'y a pas de service ext4), écrit par le service bloc ; une partition sans volume (`blk.nvme0p3` : l'installateur) n'est pas montée ensuite ; confirmation sur l'entrée standard sans `-y` (vide : rien n'est fait) ; `/` jamais, la carte avec `--card` |

**`ls`** : sans option, un nom par ligne et sans couleur, comme avant (pour les scripts). `-l` donne
`-rw-r--r--`, `-rwxr-xr-x` (exécutable) ou `drwxr-xr-x`, la taille et le nom ; le bit x vient de vfs
(`V_STATX`, les règles de chemin et l'index de [FICHIERS.md](FICHIERS.md)), un appel par fichier,
seulement avec `-l` ou la couleur. `-C` range les noms en colonnes **de haut en bas**, comme GNU `ls -C` :
le plus de colonnes possible, chacune large de son nom le plus long + 2 espaces (la dernière sans), la
ligne plus courte que la largeur — celle du pty si la sortie en est un (`VT_GWINSZ`, [VTERM.md](VTERM.md)),
sinon `$COLUMNS`, sinon 80 ; des espaces seulement, pas de tabulations (GNU `-T0`). `-l` l'emporte sur
`-C`, `-1` l'annule. Les fichiers donnés qui se suivent s'affichent ensemble (en colonnes avec `-C`),
les dossiers après, sans titre `dossier:`. `--color` (ou `=always`, `yes`, `force`) : toujours ;
`=auto` (`tty`, `if-tty`) : si la sortie standard est un bout de vterm (`V_STDIO`, comme `sh`), pas dans
un tube ni un fichier ; `=never` (`no`, `none`), le défaut. Les couleurs de `dircolors` : dossiers
`01;34`, exécutables `01;32`, archives `01;31` (`.tar .tgz .gz .bz2 .xz .zst .zip .7z .rar .opk .deb
.rpm .jar`), images et vidéos `01;35` (`.png .jpg .jpeg .gif .bmp .svg .webp .tif .tiff .ico`, `.mp4
.webm .mkv .avi .mov`), sons `00;36` (`.mp3 .wav .flac .ogg .opus .m4a .aac .mid .midi`), extensions
sans casse ; un dossier passe avant un exécutable, un exécutable avant son extension ; pas de liens
symboliques (FAT). Les octets sont ceux de GNU : `ESC[0m` une fois avant le premier nom en couleur, puis
`ESC[01;34m` nom `ESC[0m`. `LS_COLORS` est lu pour `di`, `ex`, `fi` et `*.ext` (casse ignorée ; `0` ou
`00` : sans couleur) et complète ces couleurs ; ses autres clés (`ln`, `rs`, `or`...) sont ignorées.
`/etc/bash.bashrc` met `alias ls='ls --color=auto -C'`, `ll='ls -l --color=auto'` et
`la='ls -a --color=auto -C'` : dans un script, ou après `\ls`, `ls` reste nu.

`echo`, `test`, `true`, `false` et `pwd` existent aussi dans `sh` : ces programmes servent à `make`,
qui lance directement une commande simple sans passer par le shell. `test` et la commande intégrée
partagent une seule source (`src/inc/testcmd.inc`).

**Expressions régulières** (`src/inc/regex.inc`) : le motif est compilé en une petite machine
(caractère, ensemble, choix, saut, capture), exécutée avec retour arrière. Syntaxe de base
(`\(`, `\)`, `\|`, `\+`, `\?`) ou étendue (`-E`), `.`, `[a-z]`, `[^x]`, `*`, `^`, `$`. Pas encore :
`{n,m}`, renvois `\1` dans le motif (ils marchent dans le remplacement de `sed`).

Pas encore : `awk`, `xargs`, `ps` et
`kill` en programmes (ils restent dans `sh`), et `sort -k`. Réseau et volumes : `nslookup` sans
autre serveur ni nom inverse, `mkfs` sans FAT16, `ftp` sans FTPS.

**Essai** : `/devtools/gcc/test/tooltest.sh` (`tools/gcc/test`) se vérifie lui-même. Sous QEMU (30/10/2026) :
71 PASS, 0 FAIL. Pas encore sur le Pi.

**Essai des commandes de novembre** (`zip`, `unzip`, `diff`, `ed`, `nl`, `hexdump`, `date`, `uname`, `df`,
`sysstat`, `volume`) : sous QEMU par telnet le 05/11/2026, une ou plusieurs lignes par option (`ed` d'après un
script sur l'entrée standard). Pas encore sur le Pi ; ni la question de `unzip` ni `ed` au clavier essayés.

Réseau et volumes : essayés sous QEMU (05/11/2026), contre des serveurs de l'hôte seulement (HTTP,
WHOIS et FTP d'essai sur 10.0.2.2) et une clé USB jetable (`--usbdisk`, formatée deux fois, éjectée et
remontée ; l'image relue sur le PC). Pas encore sur le Pi ; le renvoi `refer:` de `whois` (qui passe
par whois.iana.org) et `eject -f` avec des fichiers ouverts ne sont pas essayés.
