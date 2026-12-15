# Étude : un pager dans liblinux (pagination à la demande des programmes de Linux)

14/12/2026. À la demande de l'utilisateur : les programmes de Linux (Claude Code surtout) sont les seules apps vraiment
lentes à démarrer sur Korin. Voir aussi `docs/etude/LINUX-HOST.md` (l'hôte) et `src/lib/linux/elf.c` (le chargeur).

## 1. Le problème

Claude Code 2.1.330 pour arm64 est un exécutable de 371 Mo (Bun : le moteur, puis son JavaScript dans la section
`.bun`). Sous Linux, le noyau projette le fichier et ne lit une page qu'au premier accès : Claude démarre vite. Sous
Korin, liblinux lisait **tout** le fichier à chaque lancement (`pread` dans une réservation anonyme). Le correctif du
14/12 (projection des segments sur l'objet du fichier de libposix, épingle `LINUX_PIN`) garde le fichier en mémoire
après le premier lancement, mais ce premier lancement, après chaque démarrage, lit toujours les 371 Mo.

## 2. Ce que Claude touche vraiment (mesuré)

Sous un vrai Linux (WSL, `qemu-aarch64` en mode utilisateur, qui projette le fichier comme Linux), un HOME vide, le
DFG coupé comme sous Korin ; `/proc/PID/smaps` relu toutes les 50 ms, le maximum de la taille résidente de chaque
segment projeté depuis le fichier :

| Segment | Taille | `--version` | `-p bonjour` | Interface (jusqu'au choix du thème) |
|---|---|---|---|---|
| LOAD0, données en lecture seule | 28 Mo | 3 Mo | 7,5 Mo | 6,6 Mo |
| LOAD1, code | 114 Mo | 7 Mo | 22 Mo | 20 Mo |
| LOAD2, données (GOT, TLS) | 0,1 Mo | 0,1 Mo | 0,1 Mo | 0,1 Mo |
| LOAD3, `.bun` (le JavaScript) | 220 Mo | 4,5 Mo | 56 Mo | 48 Mo |
| **Total** | **371 Mo** | **≈ 15 Mo (4 %)** | **≈ 86 Mo (23 %)** | **≈ 75 Mo (20 %)** |

Une séance de travail touchera plus (outils, sous-agents), mais le démarrage n'a besoin que d'un cinquième du fichier.
Estimation (pas mesurée sur le Pi) : à 20-40 Mo/s pour une carte SD en ext4, 371 Mo coûtent 9 à 18 s, 80 Mo 2 à 4 s.

## 3. Le principe

Comme `userfaultfd` sous Linux, mais dans liblinux, sans changer le noyau :

1. Au chargement (`load_common`), les gros segments du fichier (plus de 1 Mo, `p_filesz == p_memsz` ou pas) sont
   réservés sans pages : `mmap (PROT_NONE)` à leur adresse. liblinux note leurs plages et leur décalage dans le
   fichier, et garde le fichier ouvert.
2. Le programme touche une page absente : le noyau envoie SIGSEGV (l'adresse dans `si_addr`). Le gestionnaire du
   pager, installé par liblinux et toujours **devant** celui du programme, regarde l'adresse :
   - dans une plage du pager et pas encore chargée : il prend un verrou, projette le morceau (`mmap` anonyme
     `MAP_FIXED`, inscriptible), le lit par `pread`, y applique les droits du segment (`mprotect` ; pour le code,
     `__builtin___clear_cache`), marque le morceau chargé, et revient : l'instruction est refaite ;
   - sinon (une vraie faute, ou celle d'un JIT, de la pile...) : le gestionnaire que le programme a posé, comme si
     le pager n'existait pas (Bun a le sien : rapport de plantage, WebAssembly).
3. Les morceaux font 256 Ko à 1 Mo, pas 4 Ko : une faute coûte un signal, un `mmap`, un `pread` et un `mprotect`.
   Pour 80 Mo, cela fait 80 à 320 fautes, rien à côté de la lecture.

liblinux fait déjà tous les `sigaction` du programme (`glibc_sys.c` `lx_sigaction`, `syscall2.c`) : y placer le
gestionnaire du pager devant celui de Bun ne demande rien au noyau.

## 4. Les pièges

- **Un appel système sur une page pas encore chargée.** Le noyau ne passe pas par une faute de l'utilisateur : il
  rend `E_FAULT` (EFAULT pour le programme), et le pager ne voit rien. Exemple : Claude écrit sur le disque des
  fichiers embarqués dans `.bun` (ripgrep). Chaque appel système du programme passe par liblinux : pour ceux qui
  lisent ou écrivent un tampon (`write`, `pwrite`, `writev`, `send*`, `read*` dans un segment de données), on charge
  la plage avant l'appel ; filet en plus, un EFAULT dont un argument tombe dans une plage du pager charge la plage
  et refait l'appel.
- **Les threads.** Deux threads peuvent fauter dans le même morceau : un verrou, et un état par morceau (absent, en
  cours, chargé). Le gestionnaire ne doit appeler que ce qui est sûr dans un signal : `mmap`, `pread`, `mprotect`
  directs (pas de `malloc`, pas de `stdio`).
- **Le signal masqué ou la pile.** Si le programme masque SIGSEGV, ou si sa pile est trop petite pour la trame :
  le pager pose sa propre pile de signal (`sigaltstack`) par thread ; à vérifier avec les threads de Bun et de JSC.
- **`MADV_DONTNEED`** (Bun rend des pages de `.bun`) : la plage redevient « absente » (`mmap PROT_NONE`, morceau
  marqué absent) au lieu d'être relue tout de suite par `linux_refill`.
- **`mprotect` du programme** sur une plage du pager : retenir les droits voulus, les appliquer au chargement.
- **Le partage.** Deux Claude ouverts liraient chacun leurs morceaux (le cache de vfs atténue la seconde lecture).
- **Le fichier changé** pendant que le programme tourne (mise à jour du paquet) : `pkg` remplace le fichier (nouvel
  inode) ; garder le descripteur ouvert suffit si l'ancien fichier reste lisible tant qu'il est ouvert (à vérifier
  dans vfs et ext4fs).

## 5. Avec l'épingle : le meilleur des deux

L'objet du fichier de libposix est aujourd'hui rempli en entier à sa création. Un objet **creux** irait avec le pager :

- l'objet a la taille du fichier, sans pages (le noyau ne les prend qu'au premier accès, `ipc_shm_page`) ; un petit
  objet à côté garde l'état de chaque morceau ;
- à une faute, le pager lit le morceau dans l'objet (par une projection partagée inscriptible), le marque, et la
  vue du programme, une projection privée en copie sur écriture de l'objet, le voit ;
- épinglé, l'objet garde les morceaux déjà lus d'un lancement à l'autre, et entre process.

Le premier lancement lit 80 Mo au lieu de 371, les suivants presque rien.

## 6. Plan proposé

1. **Mesurer sur le Pi** le premier lancement d'aujourd'hui (temps, et part de la lecture) : `time claude --version`
   juste après un démarrage, puis une deuxième fois.
2. **Pager seul** (liblinux, PC et Pi) derrière un interrupteur `LINUX_PAGER=1` : réservation `PROT_NONE`,
   gestionnaire, morceaux de 512 Ko, verrou, chaîne vers le gestionnaire du programme ; `MADV_DONTNEED` ; les appels
   système à tampon. Essais : un programme qui lit son propre gros segment depuis plusieurs threads, un `write`
   depuis un segment pas chargé, puis Claude sous QEMU (PC et Pi) : `--version`, `-p`, l'interface.
3. **Mesurer** le gain, puis le mettre par défaut pour les fichiers de plus de 64 Mo.
4. **Objet creux et épingle** (libposix : `file_share` sans lecture complète, l'état des morceaux).

Ce qu'un pager dans le noyau ferait mieux (partage naturel, appels système sans EFAULT, tous les programmes) reste
possible plus tard ; celui de liblinux ne touche à rien d'autre que les programmes de Linux.

## 7. Fait (14/12/2026) : étape 2

`src/lib/linux/pager.c`, derrière `LINUX_PAGER=1` (`LINUX_PAGER_STATS=1` : morceaux lus, fautes, EFAULT repris, à la
sortie ; `LINUX_PAGER_CHUNK` : la taille d'un morceau en Ko). Ce qui a changé par rapport au principe :

- **deux vues d'un même objet** (`memfd_create`) : celle du programme, à l'adresse du segment, sans droits tant que
  le morceau n'est pas lu, et une vue inscriptible à part, par laquelle le pager lit. Un autre thread ne voit jamais
  un morceau à moitié lu (il faute, et attend le verrou) ;
- **SIGSEGV et SIGBUS jamais bloqués** (`set_korin` les retire des masques posés par le programme : les threads de
  Bun et de JSC bloquent tout) et posés avec `SA_NODEFER` (une faute du pager dans le gestionnaire du programme) ;
- **`SA_RESETHAND` gardé hors du noyau** pour ces deux signaux : le gestionnaire de fautes de Bun le demande, et le
  noyau le retirait à la première faute du pager (la suivante tuait le process, `ESR=82000007`).

Essais : `tools/linux/exectest/pagertest.c` (8 Mo lus par quatre threads, `write` depuis une zone pas lue,
`MADV_DONTNEED`, une vraie faute arrivée au gestionnaire du programme), dans `pi.sh`.

Mesures sous QEMU raspi4b (sans épingle, cache des fichiers froid à chaque lancement) :

| | lecture complète | projection | pager |
|---|---|---|---|
| `claude --version` | 410 à 430 s | 345 à 360 s | **40 à 43 s** |
| `claude --help` | | | 92 s |

L'épingle (deuxième lancement en 0,5 s) reste meilleure tant que le binaire est en mémoire ; avec le pager, elle
n'est pas faite (étape 4).

À noter, hors du pager : le noyau commun copie une page en copie sur écriture à l'écriture sans regarder les droits
de la région (`mm_fault`, `src/kernel/core/mm.c`) : sans le pager, une écriture dans le code d'un programme de
Linux ne faute pas.

## 8. Par défaut (15/12/2026)

- Le pager sert par défaut pour un exécutable d'au moins 64 Mo (`LINUX_PAGER_MIN`, en Mo), sauf s'il est déjà
  épinglé : la projection de l'objet en mémoire est alors plus rapide (0,5 s). `LINUX_PAGER=0` ou `1` force le choix.
- Après un lancement par le pager, l'épingle voulue (`LINUX_PIN`, machine d'au moins 3 Go) est faite par
  `linuxhost --pin PROGRAMME PID`, détaché (entrée et sorties sur `/dev/null`), **quand le programme a fini**, puis
  après `LINUX_PIN_DELAY` secondes (5).
- Mesuré sous QEMU : premier lancement 43 à 44 s (même dans un tube), puis 1,1 et 0,5 s une fois l'épingle faite.
- **Limite constatée sous QEMU** : la lecture du fichier entier (371 Mo, 6 minutes sous QEMU) bloque les autres
  process (création d'un tube ou lancement d'une commande : ETIMEDOUT), même lue par morceaux de 1 Mo
  (`file_object`, libposix). La cause est sous libposix (vfs ou pilote de la carte), pas cherchée. La même lecture
  se faisait avant au premier lancement, dans Claude ; elle vient maintenant après lui. Pas mesuré sur le Pi.
