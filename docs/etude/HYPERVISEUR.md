# L'hyperviseur de Korin PC (accélération matérielle des machines virtuelles)

État au 28/11/2026. Ce qui fait tourner les machines virtuelles de QEMU presque à la vitesse du processeur, comme
KVM sous Linux : l'équivalent de `-accel kvm` sous Korin est **`-accel nvmm`**. Sans lui, QEMU émule le processeur
(TCG), 10 à 50 fois plus lentement. Port de QEMU : [../QEMU.md](../QEMU.md) ; front end « Machines virtuelles » :
`src/apps/vmmanager`.

## 1. Pourquoi dans le noyau, et pourquoi NVMM

* VT-x (`VMXON`, `VMLAUNCH`) et AMD-V (`VMRUN`) ne s'exécutent qu'en anneau 0 : un service en espace utilisateur ne
  peut pas les lancer, même sur un micronoyau. Décision de l'utilisateur (28/11) : **un module isolé** du noyau du
  PC, éteint par défaut, branché par un seul appel système.
* L'API de KVM (ioctl de `/dev/kvm`) est très large et suppose un émulateur d'instructions dans le noyau. Celle de
  **NVMM** (NetBSD, Maxime Villard, licence BSD-2, compatible avec la licence MIT de Korin) est faite pour un noyau
  petit : le noyau fait entrer et sortir l'invité, tient sa mémoire et son état ; l'émulation des E/S et des accès
  aux périphériques (MMIO) se fait **en espace utilisateur** (libnvmm). QEMU a déjà un accélérateur `nvmm`
  (`target/i386/nvmm`, réservé à NetBSD dans son `meson.build`).
* Les deux moteurs de NetBSD, **AMD-V** (`nvmm_x86_svm.c`, avec la pagination imbriquée NPT) et **VT-x**
  (`nvmm_x86_vmx.c`, avec EPT et VPID), sont repris presque tels quels.

## 2. Ce qu'il y a

| Fichier | Rôle |
|---|---|
| `src/kernel/arch/x86_64/nvmm/nvmm.c` | partie générique **réécrite pour Korin** : machines, vCPU, tables NPT/EPT de l'invité, boucle d'exécution, `sys_hv`, fin de process ; et la couche de compatibilité (préemption, verrous, FPU, cœurs) |
| `nvmm_x86.c`, `nvmm_x86_svm.c`, `nvmm_x86_vmx.c` | les moteurs de NetBSD (révisions 1.25, 1.96, 1.98 de `sys/dev/nvmm/x86`), retouches marquées « Korin » |
| `nvmm_x86_asm.c` | entrée et sortie de l'invité (traduction de `nvmm_x86_svmfunc.S` et `nvmm_x86_vmxfunc.S`) |
| `nvmm_korin.h`, `include/` | ce que les moteurs attendent de NetBSD (`<sys/…>`, `uvm`, `pmap`, `kpreempt`, `xc_broadcast`…) |
| `abi/` | structures partagées avec les programmes (`dev/nvmm/nvmm.h`, `nvmm_ioctl.h`, `x86/nvmm_x86.h`) |
| `src/kernel/include/korin/nvmm.h` | ce que le reste du noyau en voit (trois fonctions) |
| `src/lib/nvmm` | la **libnvmm** de NetBSD (et son émulateur d'instructions x86, `libnvmm_x86.c`) sur `SYS_HV` |
| `tools/nvmm/build.sh` | construit `libnvmm.a` (x86_64-onyx-elf) dans `~/korin-nvmm/out` : le `NVMM_DIR` de `tools/qemu/build.sh` |
| `src/kernel/arch/pc/initrd/hvtest.c` | essai sans QEMU : `run hvtest` au moniteur du noyau |

Ce qui touche le reste du noyau (rien d'autre) : `SYS_HV = 0x9A` dans `src/inc/syscalls.inc` ; une ligne dans
`core/syscall.c` (l'aiguillage), une dans `core/proc.c` (`proc_finished` : les machines du process partent), une
dans `arch/pc/pc_main.c` (l'option `hv`) ; `tools/pc/build.sh` compile le dossier. Le Pi n'est pas concerné (son
noyau rend `E_NOSYS`).

## 3. L'activer

Le mot **`hv`** dans la ligne `cmdline =` de `\korin\boot.cfg` (partition de démarrage), puis redémarrer :

```
cmdline = hv
```

Sans lui, `SYS_HV` rend `E_NODEV` (l'état, op 31, rend 0) et QEMU retombe sur l'émulation (`-accel nvmm -accel
tcg`). Le moteur est choisi au premier appel : AMD-V si le processeur l'a (avec NPT), sinon VT-x (avec EPT,
VPID, invité sans restriction). VT-x doit être permis dans le BIOS (c'est le cas sur le ZBook : WSL2 s'en sert).
Le journal du noyau dit `hv : moteur x86-vmx, 16 coeurs` (ou la raison du refus).

## 4. L'appel système

`SYS_HV(op, &arguments, sizeof arguments)` → 0 ou `E_*`. `op` est le numéro de l'ioctl de NetBSD, les arguments
ses structures (`abi/dev/nvmm/nvmm_ioctl.h`), plus deux opérations propres à Korin :

| op | | |
|---|---|---|
| 0 à 14, 20 | `CAPABILITY`, `MACHINE_CREATE` … `VCPU_RUN`, `GPA_MAP`, `GPA_UNMAP`, `HVA_MAP`, `HVA_UNMAP`, `CTL` | comme NetBSD |
| 30 | `HV_OP_VCPU_STOP` (`struct hv_vcpu_stop`) | `nvmm_vcpu_stop` : le vCPU sort (interruption entre cœurs s'il tourne) |
| 31 | `HV_OP_STATUS` (sans arguments) | 0 éteint, 1 AMD-V, 2 VT-x, 3 permis mais sans matériel |

Un process ne voit que ses machines. Tout process peut s'en servir quand l'option est là (comme `/dev/kvm` ouvert à
tous) : un invité ne voit que la mémoire de son process. À revoir avec les capacités (`caps`, E33) si besoin.

## 5. Les écarts avec NetBSD (le fond)

* **Page de communication.** NetBSD la projette chez le process (`mmap` de `/dev/nvmm`). Korin : la libnvmm
  l'alloue et donne son adresse à `VCPU_CREATE` ; le noyau garde une copie, recopiée depuis la page du process au
  début de chaque appel sur le vCPU et vers elle à la fin (4 Ko par appel : rien à côté d'une sortie de l'invité).
  `mm.c` n'a pas changé. Le champ `stop`, que NetBSD écrit dans la page depuis un autre thread, passe par
  `HV_OP_VCPU_STOP`.
* **Mémoire de l'invité.** NetBSD remplace la mémoire du process par un objet `uvm` partagé avec l'espace de
  l'invité. Korin : `HVA_MAP` et `GPA_MAP` notent seulement les plages ; à la première faute de l'invité sur une
  page (sortie NPF / EPT violation), `nvmm.c` épingle la page du process (`mm_pin_page`, copie sur écriture cassée)
  et la met dans les tables NPT (format x86 ordinaire) ou EPT (WB, R/W/X), tenues par `nvmm.c`. Une page retirée
  (`GPA_UNMAP`) reste épinglée jusqu'à la destruction de la machine : un vCPU peut encore la voir dans son TLB
  tant qu'il n'est pas ressorti (les autres cœurs sont poussés à sortir, `arch_cpu_kick`). Hors de toute plage :
  sortie `MEMORY` vers le process (MMIO, que la libnvmm émule). Pas de grandes pages (4 Ko seulement).
* **Préemption.** Korin n'a pas de `kpreempt_disable` : `vcpu_run` tourne interruptions coupées et rend la main à
  `nvmm.c` à **chaque** sortie de l'invité (`nvmm_return_needed`) ; `nvmm.c` rouvre les interruptions (minuterie,
  ordonnanceur), regarde si un signal attend le thread (QEMU fait sortir ses vCPU par `SIGUSR1`), puis relance.
  AMD-V : l'IF de l'hôte au moment de `VMRUN` décide si les interruptions physiques font sortir l'invité
  (V_INTR_MASKING) ; il est rouvert entre `CLGI` et `STGI`, sous GIF = 0.
* **Cœurs.** NetBSD active SVM/VMX sur tous les cœurs d'un coup (`xc_broadcast`) ; Korin, au premier passage de
  chaque cœur (`nvmm_korin_cpu_prepare`). VT-x : la VMCS est rendue (`VMCLEAR`) à chaque fin d'appel, le thread
  pouvant changer de cœur entre deux appels (NetBSD la garde et la vide à distance par interruption) ; un peu plus
  lent, rien de partagé. CR0 et CR4 reçoivent les bits que `VMXON` exige (`IA32_VMX_CR0/CR4_FIXED0`).
* **FPU.** Le noyau de Korin ne s'en sert pas : celle du thread (encore dans les registres pendant l'appel
  système) va dans une zone par cœur pendant que celle de l'invité est chargée.
* **NRIPS** (AMD) facultatif : QEMU en émulation ne l'a pas ; `nrip` est alors calculé pour les sorties qui s'en
  servent (CPUID, HLT, RDMSR/WRMSR, XSETBV, MONITOR/MWAIT : longueurs fixes).
* Pas de suspension (S3) ni de déchargement : SVM/VMX restent actifs sur un cœur une fois servis (comme KVM chargé).

## 6. Essais

**Sous QEMU (cloud, 28/11/2026)** : `-cpu max` en émulation TCG donne un AMD-V **avec NPT** (sans NRIPS) ; VT-x
n'est pas émulé par QEMU (seul un vrai processeur Intel, ou KVM imbriqué, peut l'essayer).

```sh
. ~/korin-cloud/env.sh
KORIN_TEST=1 sh tools/pc/build.sh
sed -i 's/^cmdline = monitor$/cmdline = monitor hv/' build/pc/esp/korin/boot.cfg
python3 -I tools/pc/qemu_pc.py test --wait 25 --type "run hvtest" --after 25
grep -a hvtest build/pc/debug.log
```

| Essai | Résultat |
|---|---|
| `hvtest`, option `hv`, AMD-V imbriqué (QEMU TCG, 4 cœurs) | **26 réussis, 0 échec** : sortie E/S (l'invité écrit « K » sur le port 0xE9), lecture et écriture de sa mémoire par NPT, sortie `MEMORY` hors de sa mémoire, CPUID et HLT, `VCPU_STOP`, invité en boucle sans fin arrêté par un autre thread au bout de 302 ms, destruction, machine laissée à la fin du process |
| `hvtest` sans l'option | « hyperviseur éteint » (état 0) |
| `ktest` avec le module | 59 réussis, 0 échec |
| **QEMU dans Korin, `-accel nvmm`** (29/11) : `tools/qemu/pctest.py prep --cmdline hv`, puis `qemu-system-x86_64 -m 64 -nic none -kernel /home/qemu/hello.elf -device isa-debug-exit,iobase=0xf4,iosize=4 -accel nvmm -display none -serial file:/tmp/s2.txt` | **marche, 3 fois sur 3** : SeaBIOS, l'option ROM multiboot puis le petit noyau de `tools/qemu/test/hello.asm` tournent sur l'hyperviseur ; sortie série juste (« Korin : bonjour depuis l'invite multiboot de QEMU », nombres premiers), code 67, 4,6 à 5,5 s (TCG : 3,6 à 4,3 s ; sous QEMU imbriqué les deux sont émulés, les temps ne disent rien de la vitesse réelle) |
| Repli sans l'option `hv` : `-accel nvmm -accel tcg` | « failed to initialize nvmm: No such device / falling back to tcg », l'invité tourne en TCG |

| **La ligne du front end, `-accel nvmm`** (29/11) : `tools/qemu/test/vm.sh nvmm 2` (q35, 2 vCPU, disque virtio qcow2, `-netdev user` + virtio-net, son HDA par AudioKit, `-display korin`, QMP) | **marche** : SeaBIOS, iPXE (DHCP et TFTP de slirp) puis `hello.elf`, sur l'hyperviseur ; le texte de l'invité dans la fenêtre Korin et sur le port série. Deux correctifs ont été nécessaires (ci-dessous) |

**Correctif 1, QEMU (VGA sur q35 sans SMM).** La fenêtre 0xA0000–0xBFFFF n'était rendue au bus PCI (la VGA) que
par la région « smram-region » du chipset q35, créée seulement avec SMM ; `nvmm` n'a pas SMM : la RAM recouvrait la
VGA, l'invité écrivait son écran en RAM et la fenêtre restait noire (KVM a SMM, d'où rien sous Linux). Retouche
dans `tools/qemu/korin.patch` (`hw/pci-host/q35.c`) : l'alias est toujours là.

**Correctif 2, AMD-V émulé seulement (QEMU en TCG, sans NRIPS).** Le QEMU qui fait tourner Korin rend parfois une
sortie dont l'« état invité » est celui de l'hôte : RIP juste après `VMRUN`, CR3 de l'hôte, faute NPT sur l'entrée
511 de ses tables (adresse en `…ff8`) ; vu avec QEMU 8.2 et 10.2.1, au hasard (une course entre `cpu_vmexit`, qui
écrit le code de sortie, et `do_vmexit`, fait plus tard). La libnvmm ne sait pas émuler cette « sortie MEMORY » et
QEMU s'arrêtait (« Mem Assist Failed »). Parade dans `nvmm_x86_svm.c`, active seulement sans NRIPS : le VMCB est
copié avant chaque `VMRUN` ; si l'état de l'hôte y revient, la copie est remise et l'invité repart du même point
(journal : « VMCB écrasé par QEMU (AMD-V émulé) : remis »). Aussi sans NRIPS : la mémoire de l'invité est posée dans
les tables dès `GPA_MAP`. Un vrai processeur AMD a NRIPS : rien de cela ne s'applique (ni à VT-x).

L'option **`hvdebug`** (avec `hv`) écrit au journal du noyau les 300 premières sorties rendues à QEMU (raison, RIP,
CS, CR0, EFER, port ou adresse, octets de l'instruction) : `pctest.py prep --cmdline "hv hvdebug"`.

**À faire sur le ZBook** (VT-x, jamais essayé) : `hvtest` au moniteur (ou `run hvtest`), puis QEMU avec
`-accel nvmm` (paquet `qemu`) et le front end ; en cas de problème, `cmdline = hv hvdebug` et le journal. Ce qui n'a pas pu être vérifié ici : tout le chemin VT-x (VMXON, VMCS, EPT, VPID, sorties) ; les
invités longs (Linux, Windows) avec beaucoup de vCPU.

## 7. Risques et suites

* VT-x jamais exécuté : une erreur d'état de l'hôte fait échouer `VMLAUNCH` (sortie `INVALID`, pas de plantage) ;
  une erreur dans la sortie peut figer le cœur. Essayer d'abord `hvtest`, journal du noyau à la main.
* `fork` d'un process qui a une machine : ses pages passent en copie sur écriture, l'invité garde les anciennes
  (QEMU ne fait pas de `fork` en marche normale).
* Grandes pages dans les tables de l'invité (2 Mo), journal des pages modifiées (migration à chaud), gestion de
  l'APIC dans le noyau : pas faits.
* Redémarrage avec VMX actif : la remise à zéro par ACPI ou 0xCF9 marche ; `VMXOFF` n'est pas fait avant.
