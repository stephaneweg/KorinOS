# La couche POSIX d'ARMPI (`posix`)

`libposix` est la couche POSIX des programmes **C et C++** d'ARMPI : une **bibliothèque
statique** liée dans chaque programme (avec newlib 4.4 de la chaîne d'Onyx), pas un kit. Elle
est reprise de **libonyxposix** d'Onyx (`user/Runtime/libc/posix`, ≈ 9 000 lignes de C, licence
MIT, code de l'utilisateur), ses appels `kapi_*` remplacés par ce qu'ARMPI offre : appels système
(`src/inc/syscalls.inc`), AppKit (fichiers, tubes, lancement), vfs, NetKit (réseau).

| Où | Quoi |
|---|---|
| `src/lib/posix/*.c`, `crt0posix.S` | la bibliothèque, le point d'entrée |
| `src/lib/posix/armpi.h`, `armpi.c` | le côté ARMPI : appels système, erreurs, kits, file_sys d'AppKit, vfs |
| `src/lib/posix/include/` | en-têtes (sur ceux de newlib : `pthread.h`, `semaphore.h`, `poll.h`, `sys/socket.h`, `sys/mman.h`...) |
| `src/lib/posix/posix.ld` | script d'édition de liens : ELF64 `ET_EXEC` à `0x40_0000_0000`, comme les programmes en assembleur |
| `src/lib/posix/dlopen.c`, `dlmod.S` | le chargeur de modules (`dlopen`), l'objet que la spec ajoute à chaque module |
| `src/lib/posix/test/` | `posixtest.c`, `posixtest-cxx.cpp` : les essais d'Onyx, portés ; `posixtest-dl.cpp` et `dl/` : le groupe `dl` |
| `tools/posix/build.sh`, `dlexport.sh` | construction (WSL) ; la liste des exports d'un hôte de `dlopen` |
| `build/posix/` | le résultat : `include/`, `lib/libposix.a`, `lib/crt0posix.o`, `lib/posix.ld`, `lib/posix.specs`, `lib/dlhost.ld`, `lib/dlhost-cxx.ld`, `lib/dlmod.o` |
| `prebuilt/posixtest`, `prebuilt/posixtest-cxx`, `prebuilt/dltest/` | les essais et les modules du groupe `dl`, copiés sur `/bin` par `build.ps1` |

Rangement : `src/lib/posix` (décision de l'utilisateur) — une bibliothèque, pas un programme
(`src/bin`) ni un kit (`src/kits` : chargé une fois pour tout le système, sans adresse absolue,
en assembleur). Comme MediaKit, c'est du C compilé par la chaîne d'Onyx : **hors du selfhost**
(décision du 28/10/2026 : seuls WebKit et le code C porté y échappent ; tout le reste s'assemble
sous ARMPI).

## Construire et compiler un programme C

Dans WSL, la chaîne d'Onyx (`/opt/toolchains/aarch64-onyx-elf-14.2`, `tools/toolchain/fetch.sh`
d'Onyx : GCC 14.2, newlib 4.4 `--enable-newlib-reent-thread-local`, libstdc++ avec threads POSIX) :

```sh
sh tools/posix/build.sh             # libposix.a, crt0posix.o, posix.ld, posix.specs, posixtest(-cxx)
TC=/opt/toolchains/aarch64-onyx-elf-14.2/bin/aarch64-onyx-elf-
${TC}gcc -O2 -specs=build/posix/lib/posix.specs hello.c -o hello       # C
${TC}g++ -O2 -specs=build/posix/lib/posix.specs prog.cpp -o prog       # C++ (std::thread...)
```

`posix.specs` ajoute `crt0posix.o`, `libposix.a`, le script `posix.ld`, `-isystem
build/posix/include`, `-DFD_SETSIZE=1024`, `__unix__` et `__armpi__`. Le programme se copie dans
`/bin` (sans extension) et se lance du terminal comme les autres. `armpi_sys.h` (les numéros
d'appels) est **généré** depuis `src/inc/syscalls.inc` par le script : une seule source.

Démarrage (`crt0posix.S`, `start.c`) : `x0` = ligne d'arguments du noyau ; `TPIDR_EL0` du thread
principal (bloc TLS statique), tables de déroulement (exceptions C++), descripteurs 0–2,
environnement, `argv` (`argv[0]` = nom du process, puis la ligne coupée aux espaces ; guillemets
et `\"`, `\\`), constructeurs, `exit (main (...))`.

## Les kits depuis le C : `<armpi/kit.h>`

`armpi_kit_open (nom, version minimale)` mappe un kit (`/lib/<nom>.so`, lu par AppKit la première
fois, comme `kits_open` des programmes en assembleur) et rend sa table ; `armpi_kit_fn (kit, rang)`
une fonction (rang = ligne `kit_fn` du `.abi`, à partir de 0 ; AAPCS64) ; `armpi_kit_version` le
nombre de fonctions. S'en servent : la sortie son du moteur média de WebKit sur AudioKit
(`tools/webkit/glue/av_sound_armpi.c`) et l'en-tête C d'UIKit (docs/WEBKIT.md).

## L'arbre des chemins (15/11/2026)

Depuis le 15/11/2026, l'arbre de Korin **est** celui de POSIX ([FICHIERS.md](FICHIERS.md), section 4.5) : `/` est
le volume système, les autres volumes sont montés dans des dossiers, et vfs résout lui-même « `/a/b` », « `x` »,
« `../x` » par sa table des points de montage. libposix n'a plus rien à traduire (`path.c`).

| Chemin | Désigne |
|---|---|
| `/bin`, `/apps`, `/lib`, `/etc`, `/sys`, `/home` | des dossiers du volume système |
| `/devtools/gcc`, `/devtools/dotnet`, `/devtools/python`, `/devtools/rust` | les outils de développement (`PATH=/bin:/sbin:/devtools/gcc/bin:/devtools/rust/bin`) |
| `/tmp` | le volume en mémoire (ramfs) : `mkstemp`, `tmpfile`, `TMPDIR` |
| `/media/usb0`, `/media/sd1`, `/net/net0`, `/boot` | les autres volumes, montés là (`/etc/mounts.txt`) |
| `HOME:/a` | le dossier personnel de l'utilisateur en cours (`/home` aujourd'hui) ; `HOME=/home` |
| `PUBLIC:/a`, `APPS:/a` | les deux alias fixes de vfs : `/home/public/a`, `/apps/a` (`statvfs` les connaît aussi) |
| `/dev/null`, `/dev/zero`, `/dev/urandom`, `/dev/random`, `/dev/stdin`, `/dev/stdout`, `/dev/stderr`, `/dev/tty` | pseudo-fichiers (`fd.c`) |

* **`getcwd`** rend la forme ordinaire (« `/home/x` », « `/apps/x.app` ») : c'est celle que vfs donne.
* **`realpath`** rend la forme absolue et normalisée (sans « `.` », « `..` », « `//` » ; il n'y a pas de liens) ;
  un chemin écrit avec `HOME:/` garde ce préfixe (en majuscules).
* Un « `HOME:` » rencontré plus loin dans un chemin (« `/x/HOME:/y` » : un programme Unix qui a pris « `HOME:/y` »
  pour un chemin relatif et mis son dossier courant devant) repart de là. Aucun autre préfixe « `NOM:` » n'est
  accepté par vfs.
* Avant le 15/11/2026 : chemins à volume (`SD0:/a`, `RAM0:/tmp`), table de chemins virtuels (`/gcc`, `/bin`…), règle
  du volume courant pour les autres `/x`, et du 12 au 15/11 un arbre POSIX par-dessus (`/sd0`, `/sd1`, `/ram0`) que
  libposix traduisait. Rien de cela ne reste.

## Correspondance avec ARMPI

| Domaine | Onyx (`kapi_*`) | ARMPI |
|---|---|---|
| Threads | `thread_create_ex`, `join`, `self`, `priority`, futex | `SYS_THREAD_CREATE_EX` (pile `malloc`, `TPIDR_EL0` = TCB), `SYS_THREAD_JOIN`, `SYS_THREAD_SELF`, `SYS_THREAD_SET_PRIORITY` (priorité > 0 : haute), `SYS_FUTEX_WAIT` (délai) / `WAKE` |
| TLS, errno | TPIDR_EL0 par tâche | TPIDR_EL0 sauvé par le noyau à chaque commutation ; errno de newlib en `__thread` |
| Fichiers, répertoires | `file_open`, `dir_read`, `path_stat`... | client de fichiers d'AppKit (`file_sys` : `SYS_OPEN`, `SYS_READ`, `SYS_WRITE`, `SYS_SEEK`, `SYS_CLOSE`, `SYS_STAT`, `SYS_READDIR`, `SYS_MKDIR`, `SYS_UNLINK`, `SYS_CHDIR`, `SYS_GETCWD`) |
| Entrée / sortie standard | `stdin_read`, `stdout_write` | descripteurs 0, 1, 2 d'AppKit (tube donné par le père, sinon la console) ; un bout de pseudo-terminal de vterm : descripteur TTY de `tty.c` |
| Terminaux (10/11/2026) | | service vterm ([VTERM.md](VTERM.md)) : `isatty`, `tcgetattr`, `tcsetattr`, `tcflush`, `tcgetpgrp`, `tcsetpgrp`, `ioctl` (`TIOCGWINSZ`, `TIOCSWINSZ`, `TIOCGPGRP`, `TIOCSPGRP`, `FIONREAD`, `TCGETS`, `TCSETS*`, `TIOCGPTN`, `TIOCSCTTY`, `TIOCNOTTY`), `tcgetsid`, `posix_openpt`, `grantpt`, `unlockpt`, `ptsname`, `/dev/ptmx`, `/dev/pts/N`, `/dev/tty` |
| Groupes de process, sessions, contrôle des tâches (10/11/2026) | | `SYS_SETPGID`, `SYS_GETPGID` : `setpgid`, `getpgid`, `getpgrp`, `setsid` (`SETPGID (-1)`), `getsid` (`GETPGID` + `GETPGID_SID_MASK`) ; `kill (-g)`, `killpg`, `kill (0)` : `SIG_SEND` au groupe ; `waitpid`, `wait3`, `wait4`, `waitid` : `SYS_WAIT` étendu (section « Contrôle des tâches ») |
| Tubes | `pipe`, `stream_*` | vfs : `V_PIPE`, `V_PIPE_READ` (sans attente : `O_NONBLOCK`, poll), `V_PIPE_WRITE`, `V_PIPE_CLOSE` ; blocs de 64 Ko (`V_PIPE_*_BULK`), puis l'anneau partagé du tube (`V_PIPE_RING`, PC : `docs/etude/ANNEAUX.md` § 7) ; les entrées / sorties standard qui sont des tubes aussi |
| Sockets locaux (v76) | `sock_pair`, `sock_sendmsg` / `recvmsg` | noyau : `CHAN_CREATE`, `CHAN_SEND`, `CHAN_RECV` (poignées portées : `SCM_RIGHTS`), `CHAN_SHUTDOWN`, `HANDLE_WAIT` (poll), `HANDLE_INFO`, `HANDLE_CLOSE` (ABI.md `0x70`–`0x7D`) |
| Mémoire partagée (v76) | `shm_create`, `shm_open`, `shm_ctl`, `shm_map` | noyau : `SHM_CREATE`, `SHM_OPEN`, `SHM_UNLINK`, `SHM_CTL` (`ftruncate`, sceaux), `SHM_MAP` (`mmap MAP_SHARED`) |
| Descripteurs du fils (v76) | `spawn_ex2`, `get_handles` | noyau : `HANDLE_INHERIT` (le père, juste avant le lancement), `HANDLE_LIST` (le fils, au démarrage) |
| Process | `spawn_ex2`, `proc_wait`, `kill_pid` | vfs `V_EXEC` + AppKit `f_spawn_file` (→ `SYS_SPAWN_IMAGE`), `SYS_WAIT`, `SYS_PROCLIST`, `SYS_KILL`, `SYS_GETPID` |
| Mémoire | `sbrk`, `vm_map`... | `SYS_SBRK` (malloc de newlib) ; `mmap`, `munmap`, `mprotect`, `madvise`, `mincore` : `SYS_VM_MAP`, `VM_UNMAP`, `VM_PROTECT`, `VM_ADVISE`, `VM_PAGEINFO` (pagination à la demande) ; `MAP_PRIVATE` d'un memfd : `SHM_MAP` + `VM_COW` ; d'un fichier : plus bas (Mémoire, `file_pin`) |
| `epoll` | | `epoll.c`, sur `poll` : un canal de réveil quand un autre thread change la table, `EPOLLET` rappelé toutes les 50 ms, `EPOLLONESHOT` (mis de côté jusqu'au `EPOLL_CTL_MOD`) ; fermer un descripteur le retire des tables ; assez pour les sockets de .NET et Bun |
| Temps | `clock_info`, `sleep_us` | compteur `CNTPCT_EL0` (lisible en EL0), `SYS_TIME_MS`, horloge du noyau (`SYS_CLOCK_GET` : UTC et fuseau), `SYS_SLEEP` |
| Aléa | `random` | `SYS_GETRANDOM` (`getrandom`, `/dev/urandom`) |
| Réseau | `sock_*`, `net_resolve` | NetKit : `net_socket`, `net_connect`, `net_bind`, `net_listen`, `net_accept`, `net_send`, `net_recv`, `net_sendto`, `net_recvfrom`, `net_close`, `net_resolve`, `net_info` |
| Système | `meminfo`, `abi_version` | `SYS_SYSINFO` (cœurs, mémoire), `uname` = « ARMPI » |

Les codes d'erreur d'ARMPI (numéros de Linux) sont traduits en `errno` de newlib (`armpi.c` :
ENOSYS 38 → 88, ENOTEMPTY 39 → 90, ETIMEDOUT 110 → 116...).

## Ce qui marche (QEMU, 29-30/10/2026)

`posixtest`, groupe par groupe (`posixtest mem`, `thread`... : une commande par groupe, le
telnet d'essai coupe au bout de 60 s) :

| Groupe | Réussis | Échecs | Sautés (ce qu'ARMPI n'a pas) |
|---|---|---|---|
| mem | 16 | 0 | 0 (30/10/2026 ; avant `VM_MAP` : 8 réussis, 5 sautés) |
| thread | 19 | 0 | 0 |
| file (`/tmp/posixtest` et un dossier du volume système) | 40 | 0 | 4 (noms de 200 octets sur RamFS, `mtime`) |
| io | 9 | 0 | 0 |
| time | 7 | 0 | 0 |
| proc | **14** | 0 | 0 (30/10/2026 : environnement transmis, 8 Ko d'`argv`, variable de 9 Ko, 48 Mo de pile, redirections vers un fichier, héritage par un petit-fils) |
| ipc (31/10/2026) | **28** | 0 | 0 : `socketpair` SEQPACKET (limites gardées), STREAM, DGRAM, `poll` (délai, `POLLIN`), `SO_PEERCRED`, `memfd_create` + `ftruncate` + `fstat`, deux `MAP_SHARED` (mêmes pages), `MAP_PRIVATE` (copie, et `mprotect` n'atteint pas l'objet), sceaux, `SCM_RIGHTS` d'un memfd et d'un socket (3 iovecs, `MSG_CTRUNC`, `MSG_CMSG_CLOEXEC`), `shm_open` / `shm_unlink`, `posix_spawn` (le socket à son numéro chez le fils, `FD_CLOEXEC` gardé chez le père, `adddup2` sur 30), le fils écrit dans la mémoire du père, charge (3 000 paquets de 2 à 4 000 octets, 1 Mo en STREAM), un fils tué (bloqué dans `recv`) : `POLLHUP`, 8 Mo de mémoire partagée en vol rendus |
| net | 10 | 0 | 1 (`getsockname` / `getpeername` du chemin « anciens sockets ») |
| signal (30/10/2026) | 18 | 0 | 0 : fautes, `ucontext`, `sigaltstack`, `pthread_kill`, débordement de pile sur la page de garde, `SIGRTMIN`, `membarrier` ; le PC, 28/11/2026 : 22 / 0 / 0 avec `getcontext`, `makecontext` + `swapcontext`, `sigsetjmp (env, 0)` |
| misc | 24 | 0 | 0 |
| dl (11/11/2026) | **26** | 0 | 0 : section « dlopen » (les 24 premiers aussi sur le Pi, 11/11/2026) ; refait le 12/11/2026 avec le dérouleur partagé : 26 |
| cxx (`posixtest-cxx`) | **82** | 0 | 0 : `std::thread`, mutex, `condition_variable`, `thread_local`, statiques, `std::filesystem`, `steady_clock`, `async` / `future`, exceptions entre threads |

`posixtest file` dans un dossier de `/` (FAT32, service `fatfs`) et dans `/media/sd1/tmp` (exFAT) : 20
réussis, 0 échec, 1 sauté (`mtime`) — avant les corrections de `fatfs` du 29/10/2026 : 16 réussis,
4 échecs (deux descripteurs sur un fichier, `O_APPEND` à deux, nom de 200 caractères, `rmdir`).

## fork (10/11/2026, étape 3 de [TERMINAL-ET-FORK.md](TERMINAL-ET-FORK.md))

`fork` (`proc.c`) passe par `f_fork` d'AppKit (`SYS_FORK`, [KITS.md](KITS.md)) :

* **Avant** : les fonctions `prepare` de `pthread_atfork` (des dernières inscrites aux premières, 64
  au plus), puis les verrous internes, toujours dans cet ordre : lancement (`s_spawnLock`), liste
  des `FILE` et environnement de newlib, table des fils, `alive`, table des descripteurs, clés,
  liste des threads, régions de `mmap`, `malloc` en dernier.
* **Après** : le père les rend ; le fils (un seul thread : l'appelant) les remet à zéro, ainsi que
  les verrous de `stdin`, `stdout`, `stderr` (pas pris : un autre thread pouvait attendre sur un
  tube plein en les tenant), reprend son tid (`THREAD_SELF`), vide sa liste de threads et sa
  table des fils, fait oublier à NetKit le tampon du père ; puis les fonctions `parent` / `child`
  dans l'ordre d'inscription. Les autres threads du père n'existent pas dans le fils ; un verrou du
  programme qu'ils tenaient y reste fermé (comme partout).
* **Descripteurs** : tous hérités, aux mêmes numéros (fichiers, répertoires, tubes, sockets de
  NetKit, canaux et mémoire partagée du noyau). La **position d'un fichier est partagée** entre
  père et fils (gardée par fatfs ou ramfs après le `fork`) : `{ cmd1; cmd2; } > f` marche ;
  `pread` / `pwrite` passent par `f_pread` / `f_pwrite` et n'y touchent pas.
* `vfork` est `fork` : le père n'est pas suspendu ; ce que POSIX permet au fils d'un `vfork`
  (`_exit`, `exec*`) marche pareil. `getppid` : `SYS_GETPPID` (1 si le père est fini).
* `waitpid`, `wait` : les fils de `posix_spawn` et de `fork` ; `SYS_WAIT` attend dans le noyau
  (le père est réveillé à la fin du fils, sans sonder) ; `wait` / `waitpid (-1)` avec un seul fils
  l'attend ainsi, avec plusieurs demande à chacun sans attendre (`SYS_WAIT` étendu, `WNOHANG`)
  toutes les 5 ms.
* Essai : groupe `fork` de `posixtest` (mémoire séparée, `getpid` / `getppid`, tube hérité,
  fichier au descripteur 40, position partagée sur `/tmp` (ramfs) et sur `/` (FAT32) (écritures, `lseek` du fils,
  `O_APPEND`), `WNOHANG`, 50 `fork` + `wait`, ordre de `pthread_atfork`, père à plusieurs threads,
  socket TCP hérité sur 127.0.0.1).

## exec (10/11/2026, étape 4 de [TERMINAL-ET-FORK.md](TERMINAL-ET-FORK.md))

`execve` (`proc.c`) remplace le programme **dans le même process** (`SYS_EXEC`, [ABI.md](ABI.md)
`0x6B`, par `f_exec_file` d'AppKit, [KITS.md](KITS.md)) : même pid, même père, même groupe.

* **Avant** : `V_EXEC` à vfs (fichier absent : `ENOENT`, rien n'est touché). Puis les
  descripteurs `FD_CLOEXEC` et les sockets de NetKit (son état ne passe pas un exec) sont fermés.
* **Les autres descripteurs gardent leur numéro**, au-delà de 2 compris : fichiers (position
  continue, partagée après un `fork`), répertoires, tubes, bouts de pty, canaux locaux et mémoire
  partagée, `/dev/null`… Leur description (une seule pour des `dup`) va avec `argv` et `envp` dans
  l'objet de lancement, après les chaînes ; le nouveau programme les remet en place au démarrage
  (`__posix_exec_restore`), avec ses fils (`waitpid` les connaît toujours) et les signaux ignorés.
  AppKit passe ses propres descripteurs (64..127). Entrées / sorties 0 à 2 : aussi dites à vfs
  (un programme en assembleur les lit par `V_STDIO`) ; un fichier en 0 à 2 y devient un bout-fichier.
* **Signaux** (noyau) : gestionnaires remis par défaut, ignorés gardés, masque et attente gardés.
* Les tampons de `stdio` ne sont pas vidés (comme ailleurs : ce qui n'est pas écrit est perdu).
* **Repli** sur l'ancienne façon (lancer, attendre, `_exit` avec son code ; le pid change) : un
  programme de `/sys` (exec n'accorde pas les droits : `EPERM` d'AppKit), une DLL .NET, un
  AppKit d'avant exec. Un fichier non exécutable : `-1`, `EACCES` ; un script : son interprète
  (section suivante).
* **Programme de `/sys`** demandé par un process sans droits (`posix_spawn`, donc aussi `exec`,
  `system`, `popen`) : comme `sh` et AppKit (`fc_spawn`), libposix le fait lancer par init2
  (`INIT_OP_LAUNCH` ; init2 n'accepte que `/sys/…`, les droits viennent de vfs). Le fils a les
  entrées / sorties d'init2 (le journal), ni `argv[0]` ni environnement, et son père est init2 :
  `waitpid` attend sa fin (`SYS_PROC_INFO` toutes les 20 ms) et rend toujours le code 0. Avant le
  13/11/2026, bash disait « Not owner » (`EPERM`).
* `execvp`, `execvpe`, `execlp` : un nom sans `/` est cherché dans `PATH` (entrées comme `/bin`,
  `/devtools/gcc/bin`), puis par vfs comme `posix_spawn`
  (`/bin/<nom>`, `/apps/<nom>.app/main`). `fexecve` : le chemin du fichier ouvert.
* Un programme lié à l'ancienne libposix, lancé par exec, n'a que 0 à 2 (par vfs).
* Essai : groupe `exec` de `posixtest` (`getpid` / `getppid` gardés, `FD_CLOEXEC`, fichier, tube et
  canal au-delà de 2, position partagée, `envp`, code par `waitpid`, fils d'avant l'exec, signaux,
  `ENOENT`, `EACCES`, `execvp` par `PATH`) ; `exectest` côté AppKit.

## Bit d'exécution, scripts, `SIGALRM` (10/11/2026, étape 5 de [TERMINAL-ET-FORK.md](TERMINAL-ET-FORK.md))

* **`stat`, `fstat`, `lstat`** demandent `V_STATX` à vfs : un fichier exécutable (règles de chemin
  ou index des exécutables, [FICHIERS.md](FICHIERS.md) « Le bit d'exécution ») a `0755`, les autres
  `0644`, un répertoire `0755`. **`access`, `faccessat`, `eaccess`** avec `X_OK` : `EACCES` sans le
  bit (lire et écrire restent permis : un seul utilisateur).
* **`chmod`, `fchmod`, `fchmodat`** : `V_CHMOD` (seuls les bits `x` comptent : ajouter ou retirer de
  l'index). **`open(O_CREAT)` / `creat`** d'un fichier neuf avec un bit `x` (moins `umask`) : `chmod`
  juste après (l'éditeur de liens rend ainsi `a.out` exécutable).
* **Scripts** : `execve`, `posix_spawn`, `execvp` d'un script lancent son interprète (`#!`, sinon
  `/bin/sh`) avec argv = interprète, [argument de `#!`,] script, `argv[1..]` (vfs ouvre l'interprète :
  `ARMPI_ATTR_SCRIPT` ; `posix_spawn` refait alors l'objet des arguments). Un fichier non exécutable :
  `EACCES` (`E_PERM` de vfs).
* **`alarm`, `ualarm`, `setitimer`, `getitimer`** (`ITIMER_REAL`) : `SYS_SETITIMER` ([ABI.md](ABI.md)
  `0x6F`) ; le noyau envoie `SIGALRM` à l'échéance, puis à chaque intervalle. Pas de minuterie dans le
  fils d'un `fork` ; gardée par `exec`. `ITIMER_VIRTUAL`, `ITIMER_PROF` : `EINVAL` ; `timer_create` :
  `ENOSYS`.
* **Une lecture de tube bloquée** rend `EINTR` après un signal livré à un gestionnaire sans
  `SA_RESTART` (vfs attend 1 s au plus, `PIPE_SHORT`, puis libposix redemande ; un terminal : 1 s
  aussi, tty.c).
* Ajouts pour bash : `sigsetjmp` / `siglongjmp` (`<setjmp.h>` : newlib ne les donne qu'à Cygwin et
  RTEMS), `tcflow` (sans effet), `getgrnam`, `getgrent` / `setgrent` / `endgrent` (le seul groupe
  `root`), `siginterrupt` déclaré ; `pw_shell` vaut `/bin/bash` s'il est sur la carte, sinon `/bin/sh`.
* Essais : groupes `xbit` et `alarm` de `posixtest`.
* Ajouts pour QEMU (28/11/2026, [QEMU.md](QEMU.md)) : **`getcontext`, `setcontext`, `makecontext`,
  `swapcontext`** (`ucontext.c`, le PC seulement : registres gardés par l'ABI, mot de contrôle du x87, MXCSR, masque des
  signaux ; les coroutines de QEMU) ; `sigsetjmp (env, 0)` ne fait plus d'appel au noyau (le masque n'est lu
  que si `savemask` n'est pas nul) ; **`daemon`** (`proc.c`) ; les classes d'adresses `IN_CLASSA_NET`…
  `IN_MULTICAST` (`<netinet/in.h>`, libslirp). Essais : groupe `signal` de `posixtest` (22 sur le PC).

## Contrôle des tâches (10/11/2026, étape 6 de [TERMINAL-ET-FORK.md](TERMINAL-ET-FORK.md))

Le noyau arrête et reprend les process (`src/kernel/jobs.asm`, [ABI.md](ABI.md) « Contrôle des
tâches ») ; vterm envoie `SIGTSTP` (Ctrl+Z), `SIGTTIN` et `SIGTTOU` ([VTERM.md](VTERM.md)).

* **Actions par défaut** (`signal.c`, comme le noyau) : `SIGSTOP`, `SIGTSTP`, `SIGTTIN`, `SIGTTOU`
  arrêtent le process (`raise (SIGTSTP)` aussi : `SIG_SEND` à soi) ; `SIGCONT` le fait repartir,
  puis est ignoré s'il n'a pas de gestionnaire.
* **`waitpid`** : `WNOHANG`, `WUNTRACED`, `WCONTINUED` ; statuts de Linux (`<sys/wait.h>` de
  libposix) : `WIFSTOPPED`, `WSTOPSIG` ((signal << 8) | 0x7f), `WIFCONTINUED` (0xffff). pid -1, 0
  ou -groupe : les fils (du groupe : `getpgid` de chacun). Un fils arrêté n'est pas relevé ; son
  arrêt est rendu une fois. `wait3`, `wait4` (rusage à zéro), `waitid` (`P_ALL`, `P_PID`,
  `P_PGID` ; `WEXITED`, `WSTOPPED`, `WCONTINUED`, `WNOHANG` ; `si_code` `CLD_*`, `si_status` ;
  `WNOWAIT` avec `WEXITED` seul (11/11/2026, pour asyncio) : la fin est relevée dans le noyau et
  gardée dans libposix, le fils reste à relever par `waitpid`, qui rend cet état ; avec `WSTOPPED`
  ou `WCONTINUED` : `EINVAL`).
* **`SIGCHLD`** à l'arrêt et à la reprise d'un fils, sauf `SA_NOCLDSTOP` ; sans `siginfo`
  (`si_pid`, `si_code` à zéro) : un shell relit l'état par `waitpid (-1, WNOHANG | WUNTRACED |
  WCONTINUED)`, comme bash.
* **Sessions** : `setsid` (meneur de groupe : `EPERM`), `getsid` ; `ioctl (TIOCSCTTY)` (meneur
  de session) donne le pty à la session et son groupe au premier plan ; `TIOCNOTTY` ; `tcgetsid`
  (un pty sans session : la session de l'appelant).
* **Terminal en arrière-plan** : une lecture rend la main après `SIGTTIN` (le process s'arrête),
  puis, repris, est refaite ; de même `write` avec `TOSTOP`, `tcsetattr`, `tcsetpgrp`, `tcflush`
  après `SIGTTOU`. Si un gestionnaire a tourné : `EINTR`. `SIGTTIN` ignoré ou masqué, groupe
  orphelin : `EIO` ; `SIGTTOU` ignoré ou masqué : l'opération se fait (bash masque `SIGTTOU` pour
  `tcsetpgrp`).
* **Arrêt d'un process à plusieurs threads** : tous ; un thread dans un appel au noyau le finit
  d'abord (un `sleep` arrêté continue de compter, comme sous Linux ; un `read` de pty revient au
  plus tard au bout d'une seconde).
* Essai : `jobtest` (`src/lib/posix/test/jobtest.c`, `prebuilt/jobtest`, 40 essais, sans
  terminal : il devient meneur de session et joue le terminal sur un pty à lui) ; dans le Terminal,
  `sleep 30`, Ctrl+Z, `jobs`, `bg`, `fg` (le `sh` natif, [SHELL.md](SHELL.md)).
* **Pour bash `--enable-job-control`** : tout ce que vérifie `initialize_job_control` est là
  (`setsid`/`setpgid`, `tcgetpgrp`/`tcsetpgrp` avec `SIGTTOU` masqué, `waitpid` avec `WUNTRACED`
  et `WCONTINUED`, `SIGCHLD`, `killpg`). Simplifié : pas de `siginfo` pour `SIGCHLD`, `waitpid`
  bloquant n'est pas interrompu par un signal (`SYS_WAIT`), `waitid` avec `WNOWAIT` pour une fin seulement.

## IPC entre process (30/10/2026 : ce qu'il faut à WebKit2)

`ipc.c` (et les branches `POSIX_FD_LSOCK` / `POSIX_FD_SHM` de `socket.c`, `file.c`, `stat.c`,
`mman.c`, `poll.c`, `fd.c`, `proc.c`) sur les appels `0x70`–`0x7D` du noyau
(`src/kernel/ipc.asm`, [ABI.md](ABI.md) « 0x70 ») :

* `socketpair (AF_UNIX, SOCK_SEQPACKET | SOCK_STREAM | SOCK_DGRAM [| SOCK_NONBLOCK |
  SOCK_CLOEXEC])` : un canal du noyau, deux poignées → deux descripteurs. `send`, `recv`,
  `sendmsg`, `recvmsg` (iovecs, `SCM_RIGHTS`, `MSG_DONTWAIT`, `MSG_PEEK`, `MSG_TRUNC`,
  `MSG_CTRUNC`, `MSG_CMSG_CLOEXEC`), `read`, `write`, `shutdown`, `getsockopt` (`SO_TYPE`,
  `SO_DOMAIN`, `SO_PEERCRED` : le pid du créateur de la paire, `SO_RCVTIMEO` / `SO_SNDTIMEO`
  appliqués), `getsockname` / `getpeername` (AF_UNIX sans nom), `ioctl (FIONREAD)`, `fstat`
  (`S_IFSOCK`). Fin : `recv` → 0, `send` → `EPIPE` (pas de `SIGPIPE`).
* `memfd_create` (`MFD_CLOEXEC`, `MFD_ALLOW_SEALING`), `shm_open` (`O_CREAT`, `O_EXCL`, `O_TRUNC` ;
  `FD_CLOEXEC`) / `shm_unlink` (noms globaux du noyau), `ftruncate`, `fstat` (`S_IFREG`, taille),
  `fcntl (F_ADD_SEALS / F_GET_SEALS)`, `mmap` : `MAP_SHARED` = `SHM_MAP` (les mêmes pages dans
  chaque process qui projette l'objet), `MAP_PRIVATE` = une copie ; `munmap`, `mprotect`,
  `madvise` comme pour la mémoire anonyme.
* `poll` / `select` : attente dans le noyau (`HANDLE_WAIT`) ; un `shutdown` d'un autre thread
  réveille celui qui attend (ce que fait WebKit pour arrêter son thread de surveillance).
* `posix_spawn` : chaque descripteur LSOCK / SHM sans `FD_CLOEXEC`, après les `adddup2` (la copie
  n'a pas `FD_CLOEXEC`) et `addclose`, est donné au fils à son numéro (`HANDLE_INHERIT` juste
  avant le lancement, sous un verrou du process ; le fils les place au démarrage, `HANDLE_LIST`
  dans `__posix_fd_init`). C'est ce qu'attend `ProcessLauncherOnyx.cpp` : le socket du fils à son
  numéro, donné dans `argv`.

**Pourquoi des objets du noyau à poignées, et pas des nœuds de vfs.** Les trois besoins sont
d'abord des affaires de **mémoire et d'attente**, que seul le noyau sait faire : projeter les mêmes
pages physiques dans plusieurs process (régions `VMK_SHARED` de `vmspace.asm`, fautes de page),
dormir jusqu'à un message sans sonder (les tubes de vfs sont sondés, 1 ms dans `poll`), et faire
passer une référence d'un process à un autre sans qu'aucun service n'ait à suivre qui tient quoi.
Par vfs, chaque message aurait coûté deux `SVC_CALL` (512 octets au plus, copiés deux fois), un
descripteur passé aurait demandé à vfs de connaître le receveur avant la réception, et la
mémoire partagée serait revenue au noyau de toute façon. Les objets à poignées (comme Onyx v76,
Zircon, les *handles* de seL4) donnent au même endroit : le comptage des références (poignées,
messages en vol, régions, nom, liste de lancement), la fermeture à la mort d'un process
(`vm_destroy`), les limites par process (1 023 poignées) et globales (1 024 anneaux de 64 Ko), et
une attente précise (`HANDLE_WAIT`). Le reste du système (fichiers, tubes, services) ne change
pas ; les tubes de vfs restent les entrées / sorties standard des programmes.


## dlopen (11/11/2026, conception : [PYTHON.md](PYTHON.md) §2.5 bis)

Un vrai chargeur d'objets partagés, dans `dlopen.c` : `dlopen`, `dlsym`, `dlclose`, `dlerror`,
`dladdr`, `dl_iterate_phdr`, `__tls_get_addr`. Les programmes restent statiques (`exec` ne charge
rien, `posix.ld` ne change pas pour eux) ; un programme qui charge des modules est un **hôte**.
Les kits gardent leur mécanisme à eux (`/lib`, AppKit) : le chargeur n'y cherche jamais.

**Relier un hôte et un module** (posix.specs) :

```sh
gcc -specs=$P/posix.specs -rdynamic hote.c -o hote                          # hôte C
g++ -specs=$P/posix.specs -rdynamic hote.cpp $P/dlhost-cxx.ld -o hote       # hôte qui exporte libstdc++
gcc -specs=$P/posix.specs -fPIC -shared mod.c -o mod.so                     # module C
g++ -specs=$P/posix.specs -fPIC -shared -nostdlib++ mod.cpp -o mod.so       # module C++
gcc -specs=$P/posix.specs -fPIC -shared b.c a.so -Wl,-rpath,'$ORIGIN' -o b.so   # DT_NEEDED a.so
```

* **Une seule libc, un seul dérouleur.** Un module ne porte ni newlib, ni libposix, ni libstdc++ (deux
  `malloc`, deux `errno`, deux tables de descripteurs) : avec `-shared`, la spec ne relie que
  `libgcc_mod.a` et `dlmod.o` (le mot nul qui termine `.eh_frame`, que libgcc lit jusqu'à lui, dans
  une section gardée par `--gc-sections`, et un `__dso_handle` propre au module). `libgcc_mod.a` est
  libgcc (ses aides, sans état, sont cachées : on ne peut pas les prendre à l'hôte) **sans son
  dérouleur** : à sa place, `dlunwmod.S`, des `_Unwind_*` et `__register_frame*` cachés qui sautent
  vers les `__posix_unw_*` que l'hôte exporte (`dlunwind.S` ; les vrais sont `GLOBAL HIDDEN` dans
  libgcc.a). Sans cela chaque module avait sa copie du dérouleur, qui ne connaissait aucune table
  (`dlopen` les inscrit chez l'hôte) : une panique Rust dans une `cdylib` finissait en `abort`
  ([RUST.md](RUST.md), 12/11/2026). Pour le C++, `-nostdlib++` retire la libstdc++ que g++
  ajouterait. `-nostdlib` marche aussi, mais il faut alors ajouter `-lgcc_mod` et `dlmod.o` à la main.
* **L'hôte exporte toute la libc.** `-rdynamic` (`--export-dynamic --no-dynamic-linker`) donne à
  l'exécutable une `.dynsym`, une `.hash` et une `.dynamic` (dans `posix.ld`) ; `strip` les garde.
  C'est le choix fait plutôt que relire la `.symtab` par `/proc/self/exe` (les paquets dépouillent
  les programmes) ou qu'une seconde édition de liens qui produirait une table (deux passes, et la
  table déplace les adresses qu'elle décrit) : ld fait la table en une passe. Un `--whole-archive`
  de newlib ne se relie pas (des membres doublent ceux que libposix remplace : `environ`, `signal`,
  `mktemp`, les verrous ; d'autres appellent `__errno` et `_impure_ptr`, que cette newlib n'a pas) :
  `tools/posix/dlexport.sh` calcule les membres sûrs de libposix, libc, libm et libgcc (pas de
  doublon, tout ce qu'ils appellent fourni : point fixe) et écrit `dlhost.ld`, des `EXTERN (...)`
  que la spec passe avec `-rdynamic` (≈ 2 800 symboles) ; `dlhost-cxx.ld` fait de même pour
  libstdc++ (≈ 7 000), à ajouter par un hôte C++ ou qui charge des modules C++. `posixtest` grossit
  de 0,3 à 5,8 Mo (dépouillé) : le prix d'avoir toute la libc. Les symboles du script de liens sont
  cachés (`HIDDEN`) ; les quelques relocations que ld laisse à l'hôte vers ses propres symboles
  (`pthread_cancel` lu par le GOT) sont faites par `start.c` au démarrage.
* **Chargement.** `ET_DYN` d'AArch64 seulement ; une région de l'arène de `mmap` pour toute
  l'image ; les segments sans écriture y sont **projetés depuis le fichier** (`mmap MAP_PRIVATE` :
  les pages du fichier du noyau, en copie sur écriture, donc **partagées entre les process** qui
  chargent la même bibliothèque ; la dernière page aussi si aucun segment inscriptible ne la touche),
  les autres lus (repli par lecture si la projection échoue ; `__posix_dl_shared_bytes` compte les
  octets projetés). Puis les droits par segment (`mprotect`, une page partagée par deux segments prend les
  deux) et `PT_GNU_RELRO` en lecture seule. Relocations immédiates (pas de liaison paresseuse) :
  `RELATIVE`, `ABS64`, `GLOB_DAT`, `JUMP_SLOT`, `TLSDESC`, `TLS_TPREL64`, `TLS_DTPMOD64`,
  `TLS_DTPREL64`, `IRELATIVE` ; `DT_TEXTREL` et `DT_REL` refusés. Un symbole fort introuvable fait
  échouer `dlopen` (`dlerror` le nomme) ; un faible vaut 0.
* **Symboles.** L'hôte d'abord, puis les modules `RTLD_GLOBAL`, puis le module et ses dépendances
  (en largeur). `dlsym (poignée)` : le module et ses dépendances ; `RTLD_DEFAULT` et
  `dlopen (NULL)` : l'hôte et les modules globaux ; `RTLD_NEXT` : après l'objet de l'appelant.
  `DT_HASH` et `DT_GNU_HASH`.
* **Recherche.** Un nom avec `/` ou `:` est un chemin ; un nom seul est cherché dans `DT_RPATH`
  (si pas de `DT_RUNPATH`), `LD_LIBRARY_PATH` (séparé par `:`),
  `DT_RUNPATH` (`$ORIGIN` : le dossier du module qui demande), puis `/usr/lib`. Jamais `/lib`.
  Un module déjà chargé (même chemin réel) rend la même poignée.
* **TLS.** Un hôte a, dans le bloc TLS de chaque thread, une **réserve de 32 Ko** après le bloc du
  programme (`--defsym=__posix_dl_tls_reserve_abs`, que lisent `posix.ld` et `tls.c` ; le TP est
  alors aligné sur 64). Une autre taille : `gcc -rdynamic -tls-reserve=0x40000` (option de la spec ;
  un `-Wl,--defsym` viendrait après le script et serait ignoré). Chaque module y reçoit un décalage fixe de TP (modèle statique) : `TLSDESC`
  se résout par un résolveur qui rend ce décalage (`ldr x0, [x0, #8]`), `TPREL64` à ce décalage.
  `dlopen` copie l'image du module dans les threads vivants ; un thread qui naît la reçoit de
  `__posix_thread_list_add` (sous le verrou de la liste). Les `__thread` d'un module vers l'hôte
  (`errno` de newlib est `_tls_errno`) passent aussi. Réserve épuisée, ou alignement > 64 : `dlopen`
  échoue.
* **Constructeurs, exceptions.** `DT_INIT`, `.init_array` au chargement, après les dépendances ;
  `.fini_array` et `DT_FINI` à `exit` (`__cxa_atexit` posé avant les constructeurs, donc après les
  destructeurs que le module inscrit). Le dérouleur de libgcc (`unwind-dw2-fde`) **ne passe pas par
  `dl_iterate_phdr`** : `dlopen` inscrit le `.eh_frame` du module (trouvé par `PT_GNU_EH_FRAME`) par
  `__register_frame_info`. `dl_iterate_phdr` liste quand même les modules (adresse, nom, en-têtes,
  `dlpi_tls_modid`, `dlpi_tls_data`) pour les autres dérouleurs.
* **`dlclose`** compte les références et ne décharge jamais (les pointeurs restent valables).
  **`dladdr`** : le fichier, la base, et le symbole de la `.dynsym` qui contient l'adresse (sinon le
  plus proche en dessous) ; dans l'hôte, ses seuls symboles exportés (aucun sans `-rdynamic`).
* **`dlerror`** est par thread. Un programme relié sans `-rdynamic` : `dlopen (NULL)` rend une
  poignée, `dlopen (fichier)` échoue en disant pourquoi.
* **Un programme relié à des `.so`** (`gcc -specs=$P/posix.specs -rdynamic app.c -L. -lfoo
  -Wl,-rpath,'$ORIGIN'`) : ld lui laisse un `DT_NEEDED`, un PLT (`.plt`, `.rela.plt`, rangés par
  `posix.ld`) et des `R_AARCH64_COPY` (les variables de la bibliothèque, recopiées dans son
  `.dynbss`). Le noyau ne charge que les `PT_LOAD` : `start.c` appelle `__posix_dl_startup`, avant
  les constructeurs du programme. Ses `DT_NEEDED` sont chargés (cherchés comme ceux d'un module,
  `$ORIGIN` = le dossier du programme), tous dans la portée globale, leurs constructeurs différés ;
  puis les relocations du programme : `COPY` (depuis la bibliothèque, après ses relocations à elle,
  qui visent déjà la copie : l'hôte est cherché d'abord), `JUMP_SLOT`, `GLOB_DAT`, `TLS_TPREL64`
  (ses `__thread` lus en « initial exec ») ; puis les constructeurs des bibliothèques, dépendances
  d'abord, enfin ceux du programme. Une bibliothèque introuvable : message sur l'erreur standard,
  code 127. **PLT canonique** : une fonction dont le programme prend l'adresse vaut, partout, l'entrée
  de son PLT (le symbole non défini de valeur non nulle de sa `.dynsym`) : les bibliothèques reçoivent
  la même adresse, sauf pour leurs `JUMP_SLOT`. La libc reste dans le programme (un hôte, toute la
  libc) ; il n'y a pas de `libc.so`.
* **Essai** : groupe `dl` de `posixtest` (QEMU et le vrai Pi 4, 11/11/2026 : **24 réussis**, 0 échec ;
  QEMU le même jour : **26** avec les pages partagées et `dllinktest`) : un module C
  (globales, pointeur `RELATIVE`, constructeur, appel de l'hôte, `errno` et `strtol` de l'hôte, un
  `malloc` partagé), ses `__thread` dans un thread né avant le `dlopen` et sur 4 threads, `dladdr`,
  deux modules liés par `DT_NEEDED` (`$ORIGIN`), `RTLD_NOLOAD`, `dlclose`, `dl_iterate_phdr`, un
  module C++ trouvé par `LD_LIBRARY_PATH` (objet statique, exception levée dans le module et
  rattrapée par l'hôte, exception levée et rattrapée dans le module), un fichier qui n'est pas ELF,
  le code des modules projeté depuis leurs fichiers ; puis `dllinktest`, relié à `libdltestl.so`
  (`-tls-reserve=0x10000`) : son constructeur avant celui du programme, un appel par le PLT, des
  variables recopiées (`COPY`) et une seule copie, la même adresse de fonction des deux côtés, la libc
  de l'hôte, ses `__thread` en « initial exec » sur 4 threads, la portée globale, `dladdr`, le code
  projeté (11 réussis).
  Les modules d'essai (`src/lib/posix/test/dl/`) vont dans `prebuilt/dltest/`, copiés sur
  `/bin` à côté de `posixtest` par `build.ps1`.
* **Pas fait** : pas de déchargement ; pas de versions de symboles ; pas de `RTLD_LAZY` (tout est
  lié tout de suite) ; pas de `dlinfo`, `dlmopen`, `dlvsym` ; pas de `libc.so` (chaque programme
  garde sa libc) ; libtool et cmake ne savent pas encore que `aarch64-onyx-elf` fait des `.so` (à
  régler port par port) ; les `__thread` des modules au-delà de la réserve (`-tls-reserve`) ne se
  chargent pas.

## Ajouts pour CPython (11/11/2026, [PYTHON-PORT.md](PYTHON-PORT.md))

Ce que le `configure` et le C de CPython 3.14 demandaient et que libposix n'avait pas ; ajouté ici
plutôt que contourné dans CPython :

| Ajout | Où | Pourquoi |
|---|---|---|
| `libdl.a`, `libpthread.a`, `librt.a`, `libutil.a` **vides**, et `-L build/posix/lib` dans la spec | `tools/posix/build.sh` | tout est dans libposix (comme la glibc 2.34) ; le `configure` de CPython ajoute `-ldl` dès qu'il voit `backtrace` (bogue GH-133081), d'autres ajoutent `-lpthread` ou `-lutil` |
| `limits.h` : `SSIZE_MAX`, `HOST_NAME_MAX` | `include/limits.h` (sur celui de newlib et de GCC) | newlib n'a pas `SSIZE_MAX` (`PY_SSIZE_T_MAX`) ; pas de garde autour de `#include_next` : le `syslimits.h` de GCC repasse par ce fichier |
| `syslog.h` : toutes les « facilities » de Linux (`LOG_MAIL`, `LOG_AUTH`, `LOG_LOCAL1` à `7`...), `LOG_PRI`, `LOG_FAC`, `LOG_NOWAIT`, `LOG_ODELAY` | `include/syslog.h` | le module `syslog` les exporte sans `#ifdef` ; elles ne changent rien (tout va au journal du noyau) |
| `termios.h` : les vitesses `B50` à `B1000000`, `CBAUD`, `CS5` à `CS7`, `PARODD`, `CRTSCTS`, les délais de sortie (`NLDLY`, `CRDLY`, `TABDLY`...), `IUCLC`, `OLCUC`, `XCASE`, `FLUSHO`, `PENDIN` | `include/sys/termios.h` | valeurs de Linux ; le module `termios` exige le jeu POSIX ; vterm ignore la vitesse |
| `posix_fallocate`, `posix_fadvise` déclarées, `POSIX_FADV_*` | `include/fcntl.h` | elles existaient dans `file.c` sans déclaration (`-Werror=implicit-function-declaration`) |
| `timezone`, `daylight` | `include/time.h` | newlib n'a que `_timezone` et `_daylight` ; déclarées avec une étiquette asm vers ces symboles (une macro casserait `struct timezone`) |
| **`openpty`, `forkpty`, `login_tty`** | `pty.c`, `include/pty.h` | sur `posix_openpt` + `ptsname_r` + `open ("/dev/pts/N")` ; `login_tty` : `setsid`, `TIOCSCTTY`, `dup2` sur 0, 1, 2. Sans `openpty`, `os.openpty` de CPython prend un repli pour les STREAMS de System V (`I_PUSH`) |
| `chroot` | `misc.c` | déclarée par newlib, absente : `ENOSYS` (pas de racine par process) |
| `waitid (..., WEXITED \| WNOWAIT)` | `proc.c` | le `ThreadedChildWatcher` d'asyncio attend ainsi ses fils (puis `waitpid`) ; avant : `EINVAL` |
| la fin de l'esclave vue par le maître après `openpty` | `tty.c` (`__posix_tty_unhold`) | `posix_openpt` garde l'esclave ouvert dans le process du maître jusqu'à son `open` ; `openpty` l'ouvre tout de suite et lâche cette réserve : quand le fils de `forkpty` (`pty.fork`) s'arrête, `read` du maître rend `EIO`, comme sous Linux (sinon il attendait toujours) |
| `setenv`, `unsetenv` vérifient le nom | `env.c` | newlib acceptait `setenv ("=x")` et `setenv ("")`, puis refusait d'`unsetenv` la variable créée (`EINVAL`) : `os.environ.clear ()` échouait. Les deux sont maintenant dans libposix (sur `_setenv_r`, `_unsetenv_r`) : nom vide ou avec `=` → `EINVAL` |
| **action par défaut d'un signal, `abort` : tué par le signal** | `signal.c` | `_exit (-sig)` (le code d'ARMPI que `waitpid` rend en `WIFSIGNALED`) au lieu de `_exit (128 + sig)` : un fils qui fait `abort ()` est vu « tué par `SIGABRT` » (`returncode == -6` de `subprocess`), comme sous Linux ; un shell affiche toujours 134 |
| `sysconf (_SC_TTY_NAME_MAX)` | `misc.c` | 32 ; `os.ttyname` de CPython le demande avant `ttyname_r` (sinon `EINVAL`) |
| `ESHUTDOWN` | `include/errno.h` | newlib le réserve à `__LINUX_ERRNO_EXTENSIONS__` (même numéro, 110) ; le module `errno` de CPython l'exporte |
| **`bind` sur le port 0** | `socket.c` | netd n'en choisit pas (`EINVAL`) : libposix prend un port éphémère libre (49152 à 65535, à partir d'un point au hasard, le suivant si `EADDRINUSE`) ; `getsockname` le rend. Le même trou que pour Node ([NODEJS.md](NODEJS.md) §5.3), réglé côté libposix |
| **`poll` sur un tube : `POLLOUT` seulement avec `PIPE_BUF` octets libres** | `poll.c`, op `V_PIPE_ROOM` (48) de vfs (`src/svc/vfs`, `src/inc/fs.inc`) | avant, toujours prêt : un `write` de `PIPE_BUF` octets attendait après un `poll` « prêt », et `communicate ()` de `subprocess` se bloquait quand le fils remplissait `stderr` avant de lire son entrée. vfs donne la place libre (l'anneau de 64 Ko) ; sans lecteur : `POLLERR` ; un vfs ancien (`E_INVAL`) : toujours prêt, comme avant |

## Ajouts pour Rust (12/11/2026, [RUST.md](RUST.md))

| Ajout | Où | Pourquoi |
|---|---|---|
| `__errno ()` | `misc.c`, `include/errno.h` | cette newlib n'a que la variable `__thread _tls_errno` ; la caisse `libc` et la `std` de Rust (et tout langage qui ne lit pas un `__thread` du C) passent par cette fonction, comme sur les autres newlib |
| **un seul dérouleur** : `__posix_unw_*` exportés, `libgcc_mod.a` pour les modules | `dlunwind.S`, `dlunwmod.S`, `tools/posix/build.sh`, spec `*libgcc` | section « dlopen » ; le module C++ d'essai passe de 32 à 9 Ko |
| le mot nul de `.eh_frame` gardé par `--gc-sections` | `dlmod.S` (section `"aR"`) | rustc relie toujours avec `--gc-sections` : sans rien qui la référence, la section partait et le dérouleur lisait au-delà de la fin |
| `getsockname` rend l'adresse donnée à `bind` | `socket.c` (`lip`, aussi pour les sockets d'`accept`) ; 127.0.0.1 pour un socket relié à 127.x | netd ne lie que des ports : un socket lié à 127.0.0.1 se disait sur 0.0.0.0 (UDP) ou sur l'interface (TCP), et `UdpSocket::local_addr` de Rust envoyait au mauvais endroit |
| échéances immenses saturées | `pthread_sync.c` (`__posix_ms_until`), `time.c` (`clock_nanosleep`) | la `std` donne `tv_sec = i64::MAX` pour un délai sans fin ; la conversion en ns débordait : `pthread_cond_timedwait` rendait `ETIMEDOUT` tout de suite |
| `IPV6_UNICAST_HOPS` à `IPV6_DROP_MEMBERSHIP`, `IPV6_JOIN_GROUP`, `IPV6_LEAVE_GROUP`, `struct ipv6_mreq` | `include/netinet/in.h` | valeurs de Linux ; `std::net` les nomme sans `cfg`. Toujours pas de socket `AF_INET6` |

## Fonctions de sortie sans limite (18/11/2026)

**Le défaut de newlib** : `atexit`, `on_exit` et `__cxa_atexit` rangent leurs fonctions dans une table de **32 places**.
`newlib.h` annonce `_ATEXIT_DYNAMIC_ALLOC`, mais la croissance par `malloc` n'est pas compilée pour nos cibles : le code de
`__register_exitproc` (PC et Pi) rend -1 dès la 33e inscription. Or les destructeurs des objets statiques de C++ y
vont aussi, inscrits au fil du code qui tourne. Un gros programme remplit donc la table : au-delà, ses destructeurs ne
sont plus appelés à la sortie, sans un mot, et une bibliothèque qui vérifie le résultat échoue. Le cas trouvé : OpenSSL,
dont la première initialisation fait `atexit (OPENSSL_cleanup)`. Si `atexit` refuse, OpenSSL refuse ensuite toute
recherche d'algorithme jusqu'à la fin du process. Dans le process web de Jet sur Facebook, WebCrypto (AES-GCM) échouait,
et la page n'envoyait pas le mot de passe ([WEBKIT.md](WEBKIT.md), « Connexion à Facebook »).

**Le remplacement** (`exitproc.c`) : `libposix` fournit les deux fonctions par lesquelles passe newlib,
`__register_exitproc` (qu'appellent `atexit`, `on_exit`, `__cxa_atexit`) et `__call_exitprocs` (`exit`, et
`__cxa_finalize` quand `dlclose` décharge un module). La spec les tire de `libposix` avant newlib (`-u`, comme
`signal.o`), si bien que `__atexit.o` et `__call_atexit.o` de newlib ne sont plus liés.
* **Croissance** : 32 places d'abord, sans allocation (un programme peut s'inscrire avant que `malloc` serve), puis un
  tableau qui double, alloué hors du verrou.
* **Comportement de newlib conservé** : les fonctions sont appelées de la dernière à la première, une seule fois
  chacune, et hors du verrou. Une fonction qui en inscrit d'autres pendant la sortie les voit appelées aussi. Avec
  un module, seules ses fonctions de `__cxa_atexit` sont appelées. `__libc_fini_array` (`.fini_array`) est inscrit
  en premier par un constructeur de priorité 0, donc appelé en dernier, comme le faisait `__call_atexit.c`
  (`--enable-newlib-register-fini`).
* **fork** : le verrou est une feuille (rien n'est pris sous lui), pris avant `malloc` (`proc.c`).
* **Effet** : il faut relier un programme pour qu'il en profite (`libposix` est statique). Les specs du sysroot de
  WebKit suivent : celle du PC est copiée de `posix.specs`, et `-u` est ajouté à celle du Pi (`tools/webkit/sysroot.sh`).
* **Vérifié** : la logique, sur l'hôte (2 000 inscriptions, l'ordre, les modules, une inscription pendant la sortie,
  le code d'`on_exit`). L'édition de liens de `posixtest` du PC : les fonctions viennent d'`exitproc.o`,
  `__atexit0` de newlib a disparu, et `register_fini` est la première entrée de `.init_array`. `posixtest` a deux
  essais de plus (groupe thread) : 1 000 `__cxa_atexit` sous un faux module puis `__cxa_finalize` (ordre inverse,
  une fois), et 100 `atexit` de plus acceptés. **Sur le ZBook** (18/11) : `posixtest thread` 21/0, les deux essais
  compris, et le programme sort normalement avec plus de 100 fonctions inscrites.
* **Jet** initialise de plus OpenSSL au départ, sans `atexit` (`OPENSSL_INIT_NO_ATEXIT`, `main.cpp`) : cela ne
  dépend plus de la table.

## stdio et st_blksize (20/11/2026)

* **Le défaut** : la newlib de Korin (4.4.0) n'est pas construite avec `HAVE_BLKSIZE` ; le tampon de chaque `FILE`
  faisait toujours `BUFSIZ`, 1024 octets sur le PC. Un `fread` de gros fichier devenait un `read ()` de 1 Ko par
  remplissage, autant d'allers-retours avec `vfs`. Trouvé par `cdmhost`, qui mettait 11 s à lire le module Widevine
  (21,7 Mo) ; tout programme qui lit ou écrit de gros fichiers par stdio en souffrait (Python, GCC, les apps).
* **La correction** : `stdiobuf.c` remplace `__smakebuf_r` et `__swhatbuf_r` de `makebuf.o` (même code que
  newlib 4.4.0, même repli sans mémoire) : un **fichier régulier** reçoit un tampon de `st_blksize`, que `stat` et
  `fstat` annoncent maintenant à **64 Ko** (`stat.c`, `POSIX_BLKSIZE`) ; terminal, tube, socket gardent `BUFSIZ`.
  `start.c` y fait référence, pour que la version de libposix soit toujours liée avant que la libc ne demande la
  sienne (sinon, selon l'ordre des objets de `libc.a`, l'éditeur de liens pouvait prendre celle de la libc).
  `st_blocks` reste en blocs de 512 octets.
* **Mesure** (`src/lib/posix/test/fbench.c`, QEMU PC, fichier de 21,7 Mo) :

  | Lecture | Avant | Après |
  |---|---|---|
  | `fread` par blocs de 64 Ko, tampon par défaut | 4,1 à 7,1 s (3 à 5 Mo/s) | **0,58 s (36 Mo/s)** |
  | `fread` après `setvbuf` de 64 Ko | 0,20 s | 0,18 s |
  | `read ()` par blocs de 4 Mo | 0,06 s | 0,05 s |

* `posixtest` (groupes `mem`, `thread`, `file`, `io`, `time`, `proc`, `ipc`, `signal`, `misc`) passe avec cette
  libposix. Elle ne vaut que pour les programmes reliés ensuite : libposix est liée statiquement.

## Disque plein : `ENOSPC` (21/11/2026)

* **Le défaut** : sur un volume FAT32 ou exFAT plein, fatfs rendait **0** à une écriture (le cluster suivant
  n'avait pas pu être alloué) : `write ()` rendait 0 sans `errno`, que la plupart des programmes prennent pour un
  succès ou une boucle sans fin. `ld` laissait des exécutables tronqués (SIGILL, SIGSEGV au lancement), cargo et
  rustc « failed to write whole buffer », `cp` copiait sans rien dire une partie du fichier.
* **La correction** : fatfs (`fo_rw` de `fat32.c`, `exfat_rw` de `exfat.c`, et `vol_rw` de `fatfs.asm`) rend
  `E_NOSPC` quand rien n'a pu être écrit, une écriture courte sinon (la suivante rend `E_NOSPC`) ; AppKit le passe
  tel quel, libposix en fait `-1` et `errno = ENOSPC`. ext4fs et ramfs le rendaient déjà. Le trou que `pwrite`
  comble de zéros (sans AppKit) ne boucle plus sur une écriture qui rend 0.
* **Les commandes en C** (korinrt) : une erreur d'écriture de la sortie standard est gardée (`krt_out_err`) ;
  `E_NOSPC` donne « `nom: écriture : disque plein` » et le code 1 à la sortie (`cat … > f`). `cp` dit
  « `cp: destination : disque plein` » (la destination tronquée reste, comme GNU cp). `echo`, `pwd`… intégrés à
  `sh` et redirigés : même message, code 1. Les commandes en assembleur du Pi ne changent pas.
* **Essai** (QEMU PC, FAT32 avec 4 Mo libres) : un programme qui écrit par blocs de 64 Ko reçoit `ENOSPC` après
  4,3 Mo, puis encore à chaque écriture ; un `write ()` de 1000 octets sur le disque plein : `ENOSPC` tout de suite ;
  `cp`, `cat >`, `echo >` : le message et le code 1 ; la place libérée (`rm`), l'écriture repart.

## Ce qui manque (ENOSYS, ou sans effet)

* **Processus** : `exec*` garde le pid (section « exec » ; repli : lancer, attendre, finir) ;
  `posix_spawn` : un fichier peut être l'entrée / la sortie d'un fils
  (`adddup2`, `addopen`, descripteurs 0 à 2 : le fils l'ouvre lui-même, sans reprendre la position
  du père) ; `addopen` au-delà de 2 → `ENOTSUP` ; les canaux locaux et la mémoire
  partagée sans `FD_CLOEXEC` passent au fils à leur numéro, `adddup2` / `addclose` compris, mais
  pas les fichiers, tubes ou sockets de NetKit au-delà de 2 (`fork` les donne tous ; un bout de pty passe en 0 à 2,
  hérité ou par `adddup2`) ; `system` et
  `popen` lancent le premier mot (pas de shell).
* **Signaux** : asynchrones, livrés par le noyau (ABI.md, `0x2B`) : `sigaction` avec
  `sa_sigaction` et `SA_SIGINFO`, fautes rattrapables avec `si_addr`, `ucontext_t` modifiable
  (forme de Linux arm64), `pthread_kill` vers un autre thread, masques par thread, `sigaltstack`,
  `sigpending`, `sigsuspend`, `pause`, `sigwait`, `membarrier` (`<sys/membarrier.h>`). `kill`
  vers un autre process : tout signal. `SA_RESTART` n'a pas d'effet : un `sleep`, un `poll` ou un
  `recv` interrompus rendent `EINTR` ; une lecture de terminal ou de tube aussi (en 1 s au plus ;
  un tube : seulement sans `SA_RESTART`), mais une lecture de fichier ou un appel de service vont au
  bout. `SIGPIPE` n'est jamais levé. `SIGCHLD` vient du noyau, à la fin, à l'arrêt et à la
  reprise d'un fils lancé par ce process, seulement si un gestionnaire est installé : sans lui, un
  `sleep` n'est pas interrompu.
* **Mémoire** : `mmap` anonyme = région du noyau peuplée à la demande (`VM_MAP` : réservations
  de plusieurs Go, `MAP_FIXED` dans l'arène `0x58_0000_0000`–`0x68_0000_0000`, `PROT_EXEC`,
  protections appliquées) ; fichier en lecture de 64 Ko à 128 Mo : ses pages sont gardées dans un
  objet nommé d'après lui, une seule fois pour tous les process, en copie sur écriture (`VM_COW`) ;
  il part avec le dernier process qui le projette, sauf s'il est épinglé (`file_pin`, plus bas), et un
  fichier modifié prend un autre nom ; `mprotect` vers l'exécution nettoie le cache de données de
  chaque page (Cortex-A72 : IDC = 0) ;
  autre fichier : copie privée lue puis protégée ; `MAP_SHARED` en écriture → `ENOTSUP`. Sur un noyau sans `VM_MAP` (`E_NOSYS`), repli sur le tas (ni `MAP_FIXED`, ni plus de
  256 Mo, ni `PROT_EXEC`).
* **Garder un fichier en mémoire** (`<sys/mman.h>`, propres à ARMPI) : `file_pin (chemin)` lit le
  fichier une fois et le garde sans process, quelle que soit sa taille (0, ou -1 et `errno`) ;
  `file_unpin (chemin)` rend l'épingle, et l'objet part avec le dernier process qui le projette ;
  `file_pinned (chemin)` dit s'il est épinglé. `mmap` prend alors ses pages, même sous 64 Ko.
  L'objet est trouvé par nom, taille et date du fichier : l'épingle d'un fichier qui a changé
  n'est plus atteignable et reste jusqu'au redémarrage.
* **Fichiers** : une seule date par fichier (`st_mtime`, `st_atime` et `st_ctime` valent la même,
  2 s de précision sur FAT : [FICHIERS.md](FICHIERS.md)), pas de droits sauf le bit d'exécution
  (section plus haut), pas de propriétaires (`chown` sans effet), pas de liens (`link`, `symlink` → `ENOSYS`,
  `readlink` → `EINVAL`), `rename` : sans copie sur un même volume, d'un volume à l'autre un
  fichier est recopié et un répertoire rend `EXDEV` ; `ftruncate` relit et réécrit le fichier, 64 fichiers ouverts au plus par process (AppKit ; `getrlimit (RLIMIT_NOFILE)` le dit depuis le 21/11/2026,
  `rlim_max` et `_SC_OPEN_MAX` restent à 1024, la table des descripteurs),
  `statvfs` donne la vraie place du volume (FS_INFO de son service ; place inconnue : `f_blocks` = 0 ;
  `fstatvfs` : des valeurs fixes). **Verrous de fichiers** (01/12/2026) : voir « Verrous de fichiers » plus bas.
* **IPC** : pas de socket `AF_UNIX` nommé (`socket (AF_UNIX)`, `bind`, `connect` : seulement
  `socketpair`) ; `SCM_RIGHTS` ne porte que des canaux locaux et de la mémoire partagée (un tube de
  vfs, un fichier, un socket de NetKit : `EOPNOTSUPP`) ; `read` / `write` d'un objet partagé :
  `EINVAL` (le projeter) ; `MSG_PEEK` ne rend pas de descripteurs ; pas de futex entre process sur
  une page partagée (`IPC::Semaphore` de WebKit n'est compilé que pour Linux) ; `SO_RCVBUF` /
  `SO_SNDBUF` fixes (64 Ko).
* **Réseau** : IPv4 seulement (AF_INET6, AF_UNIX → `EAFNOSUPPORT`) ; `connect` toujours
  bloquant (rend 0 même sur un socket non bloquant) ; l'autre bout d'un `accept` est inconnu
  (0.0.0.0:0) ; `shutdown` ferme à moitié (TCP : FIN après ce qui reste en file, on reçoit toujours ; ensuite `send` rend `EPIPE`) ;
  `getifaddrs` → `ENOSYS` ; pas de SIGPIPE.
* **poll / select** : canaux locaux et mémoire partagée seuls (64 au plus) : une attente dans le
  noyau (`HANDLE_WAIT`) ; avec d'autres descripteurs, boucle en espace utilisateur (1 ms, les
  canaux réveillent tout de suite) ; un bout d'écriture de tube est
  toujours « prêt » ; l'entrée standard aussi, sauf un pty (vterm : `VT_INFO`, prêt s'il y a des
  octets ou si l'autre côté est parti).
* **Terminaux** ([VTERM.md](VTERM.md)) : `isatty` n'est vrai que sur un bout de pty (plus sur la
  console ni sur un tube). Un `read` sur un pty attend dans vterm, qui rend la main toutes les
  secondes : si un gestionnaire de signal a tourné entre-temps (compteur de `signal.c` : les
  gestionnaires passent par `__posix_sig_tramp`), `read` rend `EINTR` ; Ctrl+C rend la main tout
  de suite. Sur un pty, `TERM=xterm-256color` et `COLORTERM=truecolor` si `TERM` manque ou vaut
  `dumb`. Contrôle des tâches : section plus haut.
* **Processeur** : `getauxval (AT_HWCAP)` rend FP et NEON, rien d'autre : le noyau ne dit pas ce que
  sait le processeur ([OPENSSL.md](OPENSSL.md)).
* **Divers** : `dlopen` : section « dlopen » (un programme relié sans `-rdynamic` ne charge rien ;
  `dl_iterate_phdr` y voit le programme seul, en-têtes ELF gardés par `posix.ld`, `PT_GNU_EH_FRAME` par
  `--eh-frame-hdr` ; `dladdr` y rend le programme, sans nom de symbole) ; pas de `/proc`, sauf `readlink ("/proc/self/exe")`, déduit d'`argv[0]`
  et de `PATH` (le noyau ne garde pas le chemin), puis `/apps/<nom>.app/main` (une app lancée par le bureau a
  pour `argv[0]` le seul nom du process), et `access ("/proc")`, qui réussit : SDL et PhysicsFS le regardent d'abord ; `sched_getaffinity` : tous les cœurs,
  `sched_setaffinity` sans effet ; `statfs` : celles de `statvfs` ; `syscall` : seulement
  `gettid`, `getrandom`, `membarrier` (numéros de Linux arm64, `ENOSYS` sinon) ; `fnmatch` (`fnmatch.c`) ; `timer_create` → `ENOSYS`, fuseau
  UTC seulement, une seule identité (uid 0).

`fatfs` (FAT32 : `/` ; exFAT : `/media/sd1` sur le Pi) : les ouvertures d'un même fichier partagent son état dans
le service (taille, clusters : docs/FICHIERS.md, « fatfs : fichiers ouverts partagés ») — `pread` /
`pwrite` croisés, `O_APPEND` à deux descripteurs, `stat` d'un fichier ouvert ailleurs ; noms
jusqu'à 255 caractères dans le système de fichiers, mais un chemin passe par AppKit et vfs
(≈ 254 octets, « `/` » compris ; vfs y ajoute le nom interne du volume) : un nom de plus de ≈ 249 octets n'est pas joignable, et
`readdir` rend 255 octets au plus. Sur `/tmp` (RamFS) les noms sont limités à 63 octets.

## Notes

* **`mmap` sur les appels du noyau** (29/10/2026) : `mman.c` appelle `VM_MAP`, `VM_UNMAP`,
  `VM_PROTECT`, `VM_ADVISE`, `VM_PAGEINFO` (docs/ABI.md `0x06`–`0x0C`) ; les blocs du tas
  (`heap_map`, `heap_find`) ne servent plus que de repli sur un ancien noyau.
* **Piles** : 256 Ko par défaut par pthread (une région de `mmap`, à la demande, sous une page de garde
  `PROT_NONE` : `pthread_attr_setguardsize`, 0 : aucune), 64 Mo au plus ; le
  thread principal a la pile du noyau : **64 Mo** (`USER_STACK_SIZE`, tous les programmes),
  peuplés à la demande (région `VMK_STACK`) : elle ne coûte que ce qui est touché.
* **Arguments et environnement d'un fils** (`posix_spawn`, `exec*`, 30/10/2026) : le noyau ne
  donne qu'une ligne de 1 024 octets (`ARGS_MAX`) et pas d'environnement. `proc.c` met donc
  `argv` (`argv[0]` compris) et `envp` dans un **objet partagé** (`SHM_CREATE`), sans limite de
  longueur, donné au fils par `HANDLE_INHERIT` avec la marque `0x80000000 | pages` ; `env.c` le
  relit au démarrage, puis le rend. La ligne reste remplie pour les programmes en assembleur (vide
  si elle dépasse 1 024 octets) ; lancé par un programme en assembleur, un programme C a la ligne
  et les valeurs par défaut (`PATH=/bin:/sbin:/devtools/gcc/bin:/devtools/rust/bin`, `TMPDIR=/tmp`, `HOME=/home`). Le même protocole
  existe en assembleur : `f_spawn_env` et `f_start_blob` d'AppKit (`spawnenv.inc`, utilisés par `sh`).
* **Chemins** : section « L'arbre des chemins ». Du 05 au 15/11/2026, `getcwd` suivait un `chdir` vers un chemin
  virtuel (« `/apps/x` » plutôt que « `SD0:/apps/x` »), sinon un programme qui comparait les deux formes se trompait
  (Irrlicht montait un dossier par `realpath`, le listait depuis `getcwd` et coupait chaque nom : SuperTuxKart ne
  trouvait plus ses modèles). Avec l'arbre unique, il n'y a plus qu'une forme.
* **Verrous de fichiers** (`fd.c`, 01/12/2026 ; étape 0 de la base de données, docs/etude/BASE-DE-DONNEES.md §3) :
  `fcntl (F_SETLK, F_SETLKW, F_GETLK)`, `flock`, `lockf` sont de vrais verrous, tenus par vfs pour tout le
  système (`V_LOCK`, 59 ; `src/svc/vfs/locks.c`) : verrous d'octets **par process** et par chemin du fichier,
  lecture partagée, écriture exclusive ; `F_SETLKW` attend (vfs répond plus tard ; au bout de 20 s il rend la main
  et libposix redemande), `EDEADLK` si l'attente bouclerait ; fermer **n'importe quel** descripteur du fichier rend
  tous les verrous du process sur ce fichier (règle de POSIX, que SQLite connaît) ; un process qui meurt les rend
  tous. `flock` pose un verrou sur tout le fichier **au nom du process** (pas de la description ouverte, comme BSD :
  deux `open` du même fichier dans un process ne se gênent pas). Limites : 128 fichiers verrouillés et 1024 plages
  en même temps (`ENOLCK` au-delà), 64 attentes ; deux chemins vers le même fichier (un chemin virtuel) sont deux
  fichiers ; un vfs d'avant `V_LOCK` (`E_INVAL`) : tout est accordé, comme avant. Essai : `posixtest lock`.
  **La taille d'un fichier ouvert** (`fstat`, `lseek` depuis la fin) est la plus grande de celle du descripteur
  d'AppKit et de celle de vfs, toujours (avant le 01/12 : seulement si le même process avait le fichier ouvert deux
  fois) : un process voit le fichier grandir quand un autre y écrit (SQLite à plusieurs process, DBKit).
* **`flockfile`, `ftrylockfile`, `funlockfile`** (`stdiolock.c`, 10/11/2026, pour git) : le verrou
  récursif que newlib garde dans chaque `FILE` (rien pour un `FILE` de `sprintf`) ; `getgrnam`,
  `getgrnam_r` (seul « `root` », gid 0) et `initgroups` (sans effet), comme `getgrgid`.
* **`mkdtemp`, `mkstemp`, `mkstemps`, `mkostemp`, `mkostemps`, `mktemp`** et leurs `_r`
  (`tempname.c`, 10/11/2026) : `mkdtemp` de newlib ne créait pas le répertoire (pas de `mkdir` dans
  son `_gettemp`) ; tout le module est remplacé, pour que `mktemp.o` de newlib ne soit jamais tiré.
  Noms tirés de `getrandom`. Essai : groupe `file` de `posixtest` (`mkdtemp`, `mkstemps`).
* `warn`, `warnx`, `err`, `errx`, `vwarn`, `vwarnx`, `verr`, `verrx` sont faibles : un programme
  peut avoir les siens (binutils).
* **En-têtes de la chaîne** : `pthread.h`, `sys/_pthreadtypes.h`, `semaphore.h`, `sys/dirent.h`
  gardent les dispositions de ceux d'Onyx (libstdc++ de la chaîne a été compilé avec) ; seuls les
  noms internes (`__posix_*`) changent.
* Les commentaires repris tels quels d'Onyx sont restés en anglais ; ce qui est propre à ARMPI est
  commenté en français.

## À vérifier sur le vrai Pi (PocketTerm)

* `posixtest` groupe par groupe et `posixtest-cxx` (vitesse réelle des boucles de `poll` et des
  attentes avec délai ; quatre cœurs réels pour `std::thread`) ;
* `posixtest net` en Wi-Fi (DNS, TCP, UDP vers 8.8.8.8) ;
* `posixtest file` dans un dossier de `/` sur la vraie carte (20 réussis attendus, comme sous QEMU).
* `posixtest ipc` (27 réussis attendus : canaux, mémoire partagée, un fils tué ; la charge mesure la
  vitesse réelle des anneaux sur quatre cœurs).

## La réserve par thread de malloc, et les verrous (02/12/2026)

newlib a un seul tas sous un seul verrou, et `lock_word` (`pthread_sync.c`) endormait le thread à la première
rencontre puis réveillait **tous** les dormeurs : dès deux threads, chaque `malloc` + `free` coûtait dix fois plus.

* **Les verrous** (tous les mutex, les verrous de newlib) : 100 tours d'attente active (`pause`, `yield` sur le Pi)
  avant le futex ; la sortie ne réveille qu'un dormeur.
* **`malloc_cache.c`** : `malloc`, `free`, `calloc` de libposix gardent par thread des blocs de 1 Ko au plus
  (classes de 16 octets, 16 Ko ou 128 blocs par classe, 512 Ko par thread), remplis et rendus par lots sous une
  seule prise du verrou, rendus au tas à la fin du thread (référence faible depuis `pthread.c`). Les blocs restent
  ceux de newlib : `realloc`, `memalign`, `_malloc_r` se mélangent. Un programme qui apporte son `malloc` garde le
  sien.

Mesures (ZBook, `tools/webkit/tests/latency/mallocbench.c`, un malloc + free par thread) :

| threads | avant | après |
|---|---|---|
| 1 | 47 ns | 10 ns |
| 2 | 500 ns | 20 ns |
| 4 | 1581 ns | 33 ns |
| 8 | 3761 ns | 96 ns |

Essais dans Korin : `test/malloctest.c` (blocs vérifiés échangés entre 12 threads, 1000 threads sans que le tas
grandisse, `fork` pendant que 4 threads allouent, mutex) : 0 échec ; `posixtest` : tous les groupes passent, aux
deux échecs près que la libposix d'avant a aussi sur le PC (nombre de cœurs et `RLIMIT_NOFILE` du Pi) ; `dl` pas
essayé (le g++ de Korin refuse `-rdynamic`). Jet relié avec : 4 workers qui allouent 740-970 → 200-220 ms, un DOM de
6000 éléments 132 → 115 ms. **Pas essayé sur le Pi.** Publié pour le PC dans gcc 1.0.17 (24/12/2026) ; le paquet `pc` est à reconstruire.

Construire libposix dans Korin : `tools/posix/build.sh` avec un `gcc` qui écarte les en-têtes de la libposix
installée (`-nostdinc`, `*cpp` vidé), puis lier avec `-B` un dossier dont le fichier `specs` désigne la neuve.

