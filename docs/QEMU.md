# QEMU sur Korin PC

QEMU **10.2.1** porté sur Korin PC (x86-64), le 28/11/2026 : `qemu-system-x86_64` (émulation TCG, et l'accélérateur
`nvmm` sur l'hyperviseur du noyau : [etude/HYPERVISEUR.md](etude/HYPERVISEUR.md)) et `qemu-img`, dans
`/apps/qemu/bin`. Le front end « Machines virtuelles » (`src/apps/vmmanager`) s'en sert. Construit en croisé sous
Linux, statique, sur la libposix du PC ; rien ne vient de Linux ni d'un BSD dans le code de QEMU : Korin y est un
système à part (`host_os = 'korin'`, `CONFIG_KORIN`).

## 1. Construire

Sous Linux (WSL ou une machine du cloud, après `tools/cloud/setup.sh` et `. ~/korin-cloud/env.sh`), depuis la
racine du dépôt :

```sh
ARCH=x86_64 sh tools/posix/build.sh        # libposix du PC (getcontext… : section 4)
sh tools/qemu/deps.sh                      # zlib, libintl, libffi, PCRE2, glib, pixman, libslirp  (≈ 1 min sur 4 cœurs)
sh tools/qemu/build.sh                     # configure + ninja : TCG seul        (≈ 5 à 10 min sur 4 cœurs)
NVMM_DIR=~/korin-nvmm/out sh tools/qemu/build.sh   # avec -accel nvmm (tools/nvmm/build.sh d'abord)
sh tools/qemu/stage.sh [build/pc/sysroot]  # build/pc/qemu/sdroot/apps/qemu, et dans l'arbre donné
```

| Script | Rôle |
|---|---|
| `tools/qemu/env.sh` | versions, SHA-256 des archives, dossiers (`~/korin-qemu` : `dl/`, `src/`, `out-x86_64/`), le meson des dépendances (la roue 1.9.0 livrée avec QEMU) et le fichier croisé (`system = 'korin'`) |
| `tools/qemu/deps.sh` | les bibliothèques, statiques, dans `~/korin-qemu/out-x86_64/deps` (include, lib, pkgconfig) |
| `tools/qemu/build.sh` | QEMU : `--without-default-features` puis `--enable-tcg --enable-tools --enable-system --enable-pixman --enable-slirp --enable-vnc --audio-drv-list=korin`, `--static --disable-pie --disable-fdt --disable-download`, ni Rust, ni greffons, ni modules ; les relais d'UIKit et d'AudioKit (`tools/kits/abi2c.py`) dans `out-x86_64/kits` ; sortie `out-x86_64/install/bin` (`install-nvmm/bin` avec `NVMM_DIR`) |
| `tools/qemu/mkpatch.sh` | `save` : la source (tenue sous git, commit « pristine ») → `korin.patch` ; `apply` : l'inverse |
| `tools/qemu/korin.patch` | les retouches de QEMU (section 3) |
| `tools/qemu/glib.patch` | glib sans gio ni girepository sur Korin (gio demande `arpa/nameser.h` ; QEMU ne le prend pas) |
| `tools/qemu/ui/`, `tools/qemu/audio/` | les fichiers propres à Korin, recopiés dans l'arbre de QEMU par `build.sh` : `ui/korin.c`, `ui/korin-uikit.[ch]`, `audio/korinaudio.c` |
| `tools/qemu/stage.sh` | rangé comme dans Korin : binaires dépouillés, firmwares, keymaps, licence |
| `tools/qemu/pctest.py` | l'essai dans Korin sous QEMU q35 (section 6) |
| `tools/qemu/test/hello.asm` | le plus petit invité : noyau multiboot (fasm) qui écrit sur COM1 et l'écran texte, puis `isa-debug-exit` |
| `tools/qemu/test/disp.sh`, `vm.sh` | les essais de l'affichage, du son, du réseau et du QMP, et la ligne de commande du front end (posés dans `/home/qemu` : une ligne de plus de 255 caractères ne passe pas par telnet) |

Les archives sont prises dans `~/.cache/korin-src` (`qemu/` pour QEMU, glib, pixman, libslirp, libffi ; `rg-deps/`
pour PCRE2 10.46 et `git-deps/` pour zlib 1.3.1, celles de `setup.sh sources`), sinon téléchargées (sources
officielles), SHA-256 vérifiés. Gettext : pas de proxy-libintl (son dépôt GitHub n'est pas joignable de partout) ;
`deps.sh` écrit une `libintl` de neuf fonctions qui rendent le texte d'origine.

Produits : `qemu-system-x86_64` 26 Mo dépouillé (29 Mo avec les symboles), `qemu-img` 2,9 Mo.

**Dans Korin** : `/apps/qemu/bin/qemu-system-x86_64`, `/apps/qemu/bin/qemu-img` (le dossier est dans
`/etc/exec.txt`), `/apps/qemu/share/qemu/` : SeaBIOS (`bios-256k.bin`, `bios.bin`), les BIOS VGA, `kvmvapic.bin`,
`linuxboot*.bin`, `multiboot*.bin`, `pvh.bin`, `efi-{e1000,e1000e,virtio,rtl8139}.rom` (démarrage réseau), l'UEFI
(`edk2-x86_64-code.fd` et le modèle `edk2-i386-vars.fd`, décompressés), `firmware/60-edk2-x86_64.json`,
`keymaps/` (`-k` de VNC). `stage.sh` prend la construction avec nvmm si elle existe (sans l'option `hv` du noyau,
`-accel nvmm` échoue proprement et `-accel nvmm -accel tcg` retombe sur TCG).

## 2. Ce qui est construit, ce qui ne l'est pas

| | |
|---|---|
| Accélérateurs | `tcg` (le code généré est en mémoire RWX : `mmap` le permet, le noyau le note dans le journal, « w^x : … inscriptible et exécutable ») ; `nvmm` avec `NVMM_DIR` |
| Machines | toutes celles de `x86_64-softmmu` (`q35`, `pc`, `isapc`…), périphériques par défaut ; pas `microvm` (demande libfdt, coupée) |
| Affichage | `-display korin` (section 5), `-display none`, `-nographic`, `-vnc` |
| Son | `-audiodev korin` (section 5), `none`, `wav` |
| Réseau | `-netdev user` (libslirp 4.9.1), `socket`, `hubport` ; pas de `tap`, `vhost`, `bridge`, `l2tpv3`, `netmap`, `af-xdp` |
| Disques | `qcow2`, `raw`, `vmdk`, `vdi`, `vhdx`, `vpc`, `qed`, `parallels`, `dmg` (sans compression autre que zlib), `nbd` client ; pas de `curl`, `ssh`, `iscsi`, `rbd`, `gluster`, `nfs` |
| Contrôle | QMP et le moniteur sur TCP (`-qmp tcp:127.0.0.1:PORT,server=on,wait=off`) |
| Absent | gtk, sdl, opengl, spice, curses, gio/dbus, vhost-user, kvm, linux-aio, io_uring, seccomp, TLS (gnutls), sasl, libusb, usbredir, smartcard, Rust, greffons TCG, modules, `-daemonize` non essayé |

## 3. Les retouches (`korin.patch`)

| Fichier | Pourquoi |
|---|---|
| `configure` | `__armpi__` (la spec de libposix) → `host_os=korin` |
| `meson.build` | `korin` parmi les systèmes connus ; `CONFIG_KORIN`, `CONFIG_KORIN_UI` ; le pilote de son `korin` (le premier de la liste par défaut) ; nvmm sur Korin avec `--enable-nvmm` (`nvmm.h` puis `-lnvmm`, chemins de `NVMM_DIR`) ; `-Wl,--wrap=abort` |
| `meson_options.txt` | `korin` permis dans `--audio-drv-list` |
| `qapi/ui.json`, `qapi/audio.json` | `DisplayType` `korin`, `AudiodevDriver` `korin` (options génériques) |
| `ui/console.c` | `korin` est l'affichage par défaut quand il est construit |
| `ui/meson.build`, `audio/meson.build` | les fichiers de Korin, liés à `-luikit` et `-laudiokit` |
| `audio/audio.c`, `audio/audio_template.h` | le pilote `korin` dans les deux aiguillages par pilote (sans eux : `abort` au démarrage, dans `audio_validate_opts`) |
| `util/memfd.c` | `memfd_create` de libposix pour la mémoire partagée de QEMU (surfaces de l'affichage) : sinon un fichier de `/tmp` projeté `MAP_SHARED`, que Korin refuse en écriture (`ENOTSUP`) |
| `util/oslib-posix.c` | `abort` écrit d'abord la pile des appels sur stderr (« qemu: abort, pile : 8cb428 … ») : Korin n'a pas de gdb pour un process ; à lire par `addr2line -f -e ~/korin-qemu/out-x86_64/install*/bin/qemu-system-x86_64` |
| `block/file-posix.c` | `<sys/ioctl.h>` (inclus seulement pour Linux, macOS et les BSD) |
| `target/i386/nvmm/nvmm-all.c` | `EPROGMISMATCH` (errno de NetBSD) défini en `EPROTO` s'il manque |

## 4. La couche POSIX : ajouts et écarts

Ajouté à libposix pour QEMU (POSIX par nécessité ; [POSIX.md](POSIX.md)) :

* `getcontext`, `setcontext`, `makecontext`, `swapcontext` (`src/lib/posix/ucontext.c`, le PC seulement) : les
  coroutines de QEMU (bloc, QMP) sont celles de `util/coroutine-ucontext.c` ; `posixtest signal` les essaie (22 / 0
  dans Korin PC sous QEMU) ;
* `sigsetjmp (env, 0)` sans appel au noyau (le masque n'est lu que s'il faut le garder) : QEMU en fait un à chaque
  entrée dans le processeur virtuel et à chaque changement de coroutine ;
* `daemon` ; `IN_CLASSA_NET`… dans `<netinet/in.h>` (libslirp).

Écarts connus (QEMU fait sans) :

| Écart | Effet |
|---|---|
| pas de `timer_create` | aucun : QEMU 10 n'a plus que ses minuteries dans la boucle (`ppoll`) |
| `poll` d'un socket ou d'un tube : boucle d'1 ms | la boucle principale se réveille au plus 1 ms après un paquet ou un réveil (tube de l'`EventNotifier`) ; un peu de processeur au repos |
| pas d'`eventfd`, pas de `signalfd` | les remplaçants de QEMU : un tube, et un thread qui attend par `sigwait` (`util/compatfd.c`) |
| pas d'`AF_UNIX` nommé | QMP et moniteur par TCP (`127.0.0.1`, la boucle locale de netd) ; `-qmp unix:` refusé |
| `connect` bloque même en non bloquant | `-netdev user` : une connexion TCP sortante de l'invité fige la boucle de QEMU jusqu'à son établissement |
| pas de `/etc/resolv.conf` | corrigé (29/11, `tools/qemu/slirp.patch`, appliqué par `deps.sh`) : le relais DNS de slirp (10.0.2.3) prend le serveur DNS de Korin par `net_info` de NetKit (champ `NI_DNS`, reçu par DHCP) ; avant, il envoyait les requêtes de l'invité à 127.0.0.1:53 (adresse IP reçue, mais « could not resolve host name » dans la VM) |
| pas d'ICMP sans droits | le `ping` de l'invité par slirp ne sort pas (comme sous Linux sans `ping_group_range`) |
| `MAP_SHARED` de fichier en écriture refusé | contourné par `memfd_create` (ci-dessus) |
| FAT32 : fichiers de 4 Go au plus | un disque `raw` ou un qcow2 qui grossit au-delà échoue sur la carte ou une clé : sur le PC installé, `/` et `/home` sont en ext4 |
| verrous de fichiers (`F_OFD_SETLK`) | à vérifier ; au besoin `-drive …,file.locking=off` |
| un seul utilisateur, pas de `/proc` | `qemu_get_exec_dir` part d'`argv[0]` : lancer par un chemin absolu (`/apps/qemu/bin/…`) pour que QEMU trouve `../share/qemu` |

## 5. L'affichage et le son de Korin

**`-display korin`** (`ui/korin.c`, `ui/korin-uikit.c`) : la console 0 (la carte graphique de l'invité) est une
fenêtre d'UIKit, cadre et couleurs du thème, titre = `-name`.

* Les 36 px du haut du contenu sont la bande du cadre (elle déplace la fenêtre : Korin n'a pas de barre de titre) ;
  on y écrit le titre et l'état (« En pause », « Ctrl+Alt+G : rendre la souris »).
* L'image de l'invité est dessous, à sa taille si elle tient dans l'écran, réduite sinon (pixman, filtre bilinéaire,
  proportions gardées), centrée dans la fenêtre si on l'agrandit ; marges en `TJ_SUNKEN`. Un changement de mode de
  l'invité refait la taille de la fenêtre.
* Les rectangles changés sont réunis puis recopiés et montrés une fois par tour (30 ms).
* **Clavier** : les codes de touche de Korin sont ceux du HID (la place de la touche) ; `qemu_input_map_usb_to_qcode`
  les donne à QEMU. La disposition (AZERTY, US…) est celle que règle le système de l'invité, comme sur une vraie
  machine : rien à traduire côté Korin. Ctrl+Alt+P : pause / reprise ; Ctrl+Alt+G : rendre la souris.
* **Souris** : absolue avec une tablette (`-device usb-tablet`, ce que met le front end, et qu'un système invité
  met en service) ; sinon (souris PS/2) un clic dans l'image (appui puis relâchement, pris à la fin du tour
  d'événements) prend le pointeur (`ui_pointer_lock`), Ctrl+Alt+G, la perte du focus ou la fermeture le rendent.
  Molette.
* **Menus** dans la barre : Machine (Pause, Réinitialiser, Éteindre (ACPI), Arrêter tout de suite), Affichage
  (Agrandir la fenêtre, Taille réelle). Fermer la fenêtre arrête la machine (comme `-display sdl`), sauf
  `-display korin,window-close=off`.
* **`-display korin,show=off`** (le front end, comme VMConnect d'Hyper-V) : aucune fenêtre au départ ; la console est
  tenue (QEMU dessine, le `screendump` de QMP marche) et le rafraîchissement passe à 200 ms, sans recopie.
  **SIGUSR2** envoyé au process (`kill (pid, SIGUSR2)`) : la fenêtre s'ouvre (taille de l'image réduite à l'écran,
  centrée) ou, si elle est là, revient devant (`ui_raise`). Le bouton fermer la **ferme sans arrêter la machine**
  (pointeur rendu, touches relâchées) ; un autre SIGUSR2 la rouvre. Les menus Machine et Affichage restent (Arrêter
  tout de suite arrête QEMU). Sans `show=off`, SIGUSR2 ramène aussi la fenêtre devant et fermer arrête la
  machine, comme avant. Le gestionnaire de SIGUSR2 (installé dans `early_init`, avant la machine : un signal
  envoyé pendant le démarrage ne tue pas QEMU) ne pose qu'un drapeau, lu au tour suivant. SIGUSR2 est libre :
  seul le backend de coroutines `sigaltstack` s'en sert, et QEMU est construit avec `ucontext`.
* Sans bureau (UIKit refusé) : message et code 1 ; prendre `-display none` ou `-vnc`.
* `KORIN_QEMU_EVLOG=1` : chaque événement d'UIKit reçu sur stderr (type, sorte, x, y, code, caractère, mods).

**`-audiodev korin`** (`audio/korinaudio.c`) : un flux d'AudioKit par voix de sortie, à la fréquence et au nombre
de canaux de la voix, en s16 (AudioKit convertit vers le s16 stéréo 44,1 kHz du service `sound`), avance de 16 Ko
(≈ 90 ms) ; `ak_write` n'attend jamais, QEMU garde le reste pour le tour suivant. L'entrée prend le micro
(`ak_rec_open (0)`) seulement pendant que l'invité enregistre ; sans micro (QEMU, machine sans entrée) du silence
au rythme de l'horloge. C'est le pilote par défaut : `-device intel-hda -device hda-duplex` sans `-audiodev`
l'utilise.

## 6. Essais dans Korin (sous QEMU q35)

`tools/qemu/pctest.py` : une copie de `build/pc/sysroot`, QEMU posé par `stage.sh`, `hello.elf` dans
`/home/qemu`, telnetd, puis le disque (`build/pc/qemutest/disk.img`) ; `run` démarre Korin sous le QEMU de la
machine (`-cpu max`, 4 cœurs, 3 Go) et passe les commandes par telnet (comme `tools/python/pctest.py`).

```sh
sh tools/pc/build.sh && sh tools/pc/sysroot.sh
python3 -I tools/qemu/pctest.py prep [--hv]
python3 -I tools/qemu/pctest.py run \
    "@120 /apps/qemu/bin/qemu-img create -f qcow2 /tmp/t.qcow2 64M" \
    "@60 /apps/qemu/bin/qemu-img info /tmp/t.qcow2" \
    "@600 /apps/qemu/bin/qemu-system-x86_64 -accel tcg -m 64 -display none -serial file:/tmp/ser.txt -nic none -kernel /home/qemu/hello.elf -device isa-debug-exit,iobase=0xf4,iosize=4" \
    "@20 cat /tmp/ser.txt"
```

Résultats (28-29/11/2026, Korin PC sous QEMU 10.2.1 TCG, 4 cœurs, dans un conteneur sans KVM : QEMU imbriqué dans
QEMU) :

| Essai | Résultat |
|---|---|
| `qemu-img --version`, `create -f qcow2 /tmp/t.qcow2 64M`, `info` | justes (0,2 à 0,6 s) |
| `posixtest signal` | 22 réussis, 0 échec (dont `makecontext` + `swapcontext`) |
| `-accel tcg`, `hello.elf` (SeaBIOS, multiboot, 2262 nombres premiers, `isa-debug-exit`) | sortie série juste, code 67, **3,6 à 4,3 s** de bout en bout |
| `-accel nvmm -accel tcg` sans l'option `hv` | « NVMM: Initialization failed, error=19 » / « failed to initialize nvmm: No such device » / « falling back to tcg », puis comme TCG (3,6 s) |
| `-accel nvmm` seul sans `hv` | les deux mêmes lignes, code 1 |
| `-accel nvmm` avec `hv` (AMD-V imbriqué du QEMU extérieur) | d'abord « NVMM: Mem Assist Failed », puis **marche** (29/11) après deux correctifs : la VGA du q35 sans SMM (`korin.patch`) et une parade du noyau contre un défaut de l'AMD-V émulé par QEMU ; voir [etude/HYPERVISEUR.md](etude/HYPERVISEUR.md) §6 |
| `-nographic` (série et moniteur sur le terminal de telnet) | l'invité tourne et finit (code 67), mais la sortie arrive tronquée et la session telnet ne revient pas : sous Korin, préférer `-display none -serial file:…` ou `-serial tcp:…` |
| `-display none -netdev user,id=n0 -device e1000,netdev=n0` ; `-qmp tcp:127.0.0.1:4444,server=on,wait=off` ; `-display korin` (avec `-kernel hello.elf`, isa-debug-exit) | code 67 tous les trois, stderr vide (4,2 s, 6,1 s, 6,8 s) |
| `dns.sh` (29/11) : iPXE par le réseau exécute `dns.ipxe` (TFTP de slirp) : `chain http://example.com/` | « http://example.com/... ok » : le nom est résolu par le relais DNS de slirp (correctif `slirp.patch`) et la page chargée ; dans Korin, `nslookup example.com` répond par le serveur reçu par DHCP |
| `disp.sh` : `-display korin -audiodev korin … -device intel-hda -device hda-duplex -boot n -netdev user,tftp=/home/qemu,bootfile=hello.elf -device e1000 -qmp tcp:0.0.0.0:4444` | la fenêtre « Essai-Korin » s'ouvre aux couleurs du thème, menus Machine et Affichage dans la barre ; **iPXE obtient une adresse par le DHCP de slirp et charge `hello.elf` par son TFTP**, le texte de l'invité s'affiche (capture `build/pc/qemutest/disp-a.png`) ; QMP depuis la machine hôte (redirection de port du QEMU extérieur) : `query-status` running, `query-name` Essai-Korin, `stop` (évènement STOP, paused), `cont` (RESUME, running), `human-monitor-command info usernet`, `system_powerdown` (POWERDOWN), `quit` (SHUTDOWN) ; stderr vide |
| `vm.sh tcg` : la ligne du front end (`-accel tcg -accel tcg`, q35, 2 cœurs, 128 Mo, disque qcow2 virtio de 1 Go créé par `qemu-img`, virtio-net + TFTP, intel-hda, qemu-xhci + usb-tablet, `-display korin`, QMP) | fenêtre « Machine-essai », iPXE de virtio-net charge `hello.elf` (capture `vm-tcg.png`) ; `query-accelerators` → enabled tcg, present nvmm qtest tcg ; `query-block` → virtio0 ; `soundctl` : client « qemu-system-x86_64 », flux 1 sur la sortie virtuelle (le son n'est pas audible sous QEMU) |
| `vm.sh nvmm 2` (`-accel nvmm -accel tcg`, image avec `hv`, 29/11) | **marche** : SeaBIOS, iPXE (DHCP et TFTP), `hello.elf` sur l'hyperviseur ; texte dans la fenêtre Korin (`vga-nvmm3.png`) et sur le port série (`-serial file:/tmp/vm-serial.txt`) ; 2 essais sur 3, le troisième arrêté par le script d'essai (telnet), pas par QEMU |
| `vm.sh nvmm 2 off` (`-display korin,show=off`, nvmm, 29/11 ; QEMU extérieur avec `-device usb-tablet,bus=xhci.0` pour que les clics de l'essai bougent le pointeur) | aucune fenêtre au départ (`t-hidden.png`) ; QMP `screendump` en PPM, fenêtre jamais ouverte : 0,25 à 0,55 s, **921 615 octets** (640 × 480, `/tmp/shot.ppm`), sous QEMU imbriqué ; `format: png` : « Enable PNG support with libpng for screendump » (pas de libpng) ; `usr2` (SIGUSR2 par `-pidfile /tmp/vm.pid`) : la fenêtre s'ouvre avec l'écran de l'invité (`t-shown.png`) ; un clic dans l'image prend le pointeur (souris PS/2 : `hello.elf` n'a pas de pilote USB ; `t-grabbed.png`), Ctrl+Alt+G le rend ; le bouton fermer : fenêtre fermée (`t-closed.png`), `query-status` → running ; `usr2` encore : la fenêtre revient (`t-again.png`) |
| `vm.sh tcg 2 on` puis le bouton fermer | QEMU s'arrête (évènement SHUTDOWN, le pid n'existe plus) : comportement d'avant gardé |
| essais du 28/11 : le bouton fermer « ne fermait pas » | faux problème : le QEMU extérieur de l'essai n'avait pas de tablette, les clics de `pctest` ne bougeaient pas le pointeur (`KORIN_QEMU_EVLOG=1` : appui rendu au dernier point vu) ; le pointeur est maintenant pris au relâchement, plus à l'appui |

## 7. Le contrat avec « Machines virtuelles »

Le front end lance :

```
/apps/qemu/bin/qemu-system-x86_64 -name <vm> -machine q35 -accel nvmm -accel tcg -smp <cpus>,cores=<c>,threads=1 \
    -m <Mo> -drive file=<disque>,if=virtio,format=qcow2 [-cdrom <iso>] [-bios … | -drive if=pflash,…] \
    -netdev user,id=n0 -device virtio-net-pci,netdev=n0 -audiodev korin,id=snd0 -device intel-hda \
    -device hda-duplex,audiodev=snd0 -display korin,show=off -device qemu-xhci -device usb-tablet \
    -qmp tcp:127.0.0.1:<port>,server=on,wait=off
/apps/qemu/bin/qemu-img create -f qcow2 <fichier> <taille>G
```

* `-accel nvmm -accel tcg` : sans l'option `hv`, deux lignes sur stderr puis TCG (vérifié) ; avec, nvmm.
* UEFI : `-drive if=pflash,format=raw,readonly=on,file=/apps/qemu/share/qemu/edk2-x86_64-code.fd` et une copie de
  `edk2-i386-vars.fd` par machine (`-drive if=pflash,format=raw,file=<vars>`).
* QMP : `qmp_capabilities`, puis `query-status`, `stop`, `cont`, `system_powerdown`, `quit`.
* Montrer l'écran (double-clic) : `kill (pid, SIGUSR2)` ; la fenêtre s'ouvre ou revient devant ; la fermer ne
  l'arrête pas (`show=off`). Envoyer SIGUSR2 seulement une fois QEMU lancé (son gestionnaire est installé avant
  la machine ; le QMP qui répond suffit à le savoir).
* Miniature : `{"execute": "screendump", "arguments": {"filename": "/tmp/<vm>.ppm"}}` (PPM P6 ; pas de PNG, pas de
  libpng), même fenêtre fermée.

## 8. Pièges

* La spec de libposix ne passe pas `-specs` à configure : `build.sh` écrit deux compilateurs d'appoint
  (`out-x86_64/bin/korin-gcc`, `korin-g++`) qui l'ajoutent, et `PKG_CONFIG=pkg-config` (sinon configure cherche
  `x86_64-onyx-elf-pkg-config`).
* `tar` en root garde les propriétaires de l'archive : `--no-same-owner`, sinon git refuse l'arbre (« dubious
  ownership »).
* La sortie d'erreur d'un `abort` sans message : la pile écrite par `__wrap_abort`, puis `addr2line`.
* Une commande de plus de 255 caractères tapée dans une session telnet est coupée (la fin, `2>/tmp/…` compris,
  disparaît) : la mettre dans un script (`sh /home/qemu/vm.sh`). Le front end lance par `posix_spawn` : pas de
  limite.
* `-nographic` sous telnet : voir le tableau ci-dessus.
* Le premier `-accel` qui n'existe pas (`nvmm` dans une construction sans `NVMM_DIR`) : « invalid accelerator
  nvmm » puis l'accélérateur suivant.

## 9. Reste

* `-accel nvmm` sur le ZBook (VT-x).
* `screendump` en PNG : libpng dans `deps.sh` si le front end en a besoin.
* Sur le ZBook : `-display korin` au vrai clavier et au touchpad, le son par le HDA, les temps.
* Plein écran (fenêtre sans cadre `WF_TOP`, comme SDL et Godot), presse-papiers, curseur de l'invité
  (`dpy_cursor_define`), plusieurs consoles (Ctrl+Alt+1…), changement de taille demandé à l'invité
  (`dpy_set_ui_info`, virtio-gpu).
* Le paquet `qemu` (`tools/pkg/packages-pc.ini`, 29/11/2026) : `apps/qemu/` posé par `stage.sh`, `needs = pc >=
  2026.11.139` (l'hyperviseur du noyau) ; Machines virtuelles (`app.vmmanager`) le demande.
