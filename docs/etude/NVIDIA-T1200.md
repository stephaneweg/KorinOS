# NVIDIA T1200 du ZBook : un pilote pour les modèles de langage (Gemma 4), étude

Étude demandée par l'utilisateur le 29/11/2026 : se servir de la NVIDIA T1200 du ZBook pour faire tourner les modèles
de langage (llama.cpp, Gemma 4) en mémoire du GPU. Elle prolonge [VULKAN.md](VULKAN.md) (étape 5, « NVIDIA : service
du GPU (GSP), faux libdrm de nouveau, NVK ») et suit le modèle du GPU Intel ([GPU-INTEL.md](GPU-INTEL.md)).

**Rien de ce qui suit n'a été essayé** : QEMU n'émule aucun GPU NVIDIA, tout se vérifiera sur le ZBook. Les faits
externes viennent des sources lues le 29/11/2026 (Linux v7.4-rc4, Mesa main 27.0-devel, llama.cpp master) ; les
chiffres marqués *estimé* sont des calculs, pas des mesures.

**Décision de l'utilisateur (29/11/2026) : la voie Vulkan** (GSP + service `nvgpu` + NVK + Vulkan de llama.cpp). La
voie CUDA (le Resource Manager ouvert de NVIDIA porté en service, `libcuda` et cuBLAS de Linux par `liblinux`, avec
UVM) a été regardée et écartée : plus lourde, verrouillée sur une version des bibliothèques fermées de NVIDIA ; à
reconsidérer seulement si NVK déçoit sur le ZBook.

## 0. En bref

| Question | Réponse |
|---|---|
| Possible ? | **Oui, par la voie ouverte** : le micrologiciel GSP-RM de NVIDIA (le GPU s'initialise lui-même), un service Korin qui le démarre et lui parle, **NVK** (le pilote Vulkan de Mesa, conforme Vulkan 1.4 sur Turing), et le backend **Vulkan de llama.cpp**. CUDA, lui, est impossible (sa partie utilisateur est fermée et faite pour Linux) |
| Où est le pilote | un **service en C** `nvgpu` (`src/svc/nvgpu`), seul à toucher aux registres, comme `intelgpu` |
| Comment Mesa lui parle | **pas de faux libdrm cette fois** : NVK passe par une petite interface interne (`nvkmd.h`, 629 lignes) ; on lui écrit un second backend « korin » qui parle au service |
| Micrologiciel | **obligatoire** : GSP-RM (`gsp-535.113.01.bin` ou `570.144`, ~24-28 Mo) et les « booters » de TU116/TU117, de linux-firmware ; redistribuables par NVIDIA, pas ouverts : un paquet à part |
| Ce qu'il en coûte | *estimé* : 6 000 à 10 000 lignes de C pour le service (démarrage GSP, messages, mémoire, canaux, copie, calcul ; sans affichage ni veille), le backend `nvkmd` de NVK, et Mesa avec NAK (son compilateur de shaders, en Rust : la cible `x86_64-unknown-korin` existe) |
| Gemma 4 26B-A4B (16,9 Go) | **en partie** : la partie commune (attention, couches denses, cache) sur le GPU (~1,3 à 1,6 Go de poids), les experts en RAM (`--cpu-moe`) ; la génération reste bornée par la RAM (~0,8-0,9 Go d'experts lus par mot) |
| Gemma 4 E4B (5 Go) | **presque entier** : ~3 Go sur le GPU (les embeddings par couche restent en RAM dans llama.cpp), serré avec le cache : un contexte modéré, peut-être `-ngl` partiel |
| Plus loin | « Colibri » : les experts les plus utilisés en mémoire du GPU, mesurés, le reste en RAM (§ 8) |
| Risque principal | le démarrage du GSP (micrologiciel signé, ordre exact des étapes) : sans lui rien ne marche ; nouveau l'a mis au point, on suit son code ligne à ligne |

## 1. Le matériel

| | |
|---|---|
| GPU | **NVIDIA T1200 Laptop**, `10DE:1FBC`, TU117GLM (Turing, puce 0x167/0x168 pour Mesa : « TU11x ») |
| Mémoire | **4 Go GDDR6**, bus de 128 bits : ~160 à 192 Go/s (selon la fréquence) ; la RAM du ZBook (DDR4-3200, deux canaux) : ~51 Go/s |
| Calcul | 1024 cœurs CUDA ; **pas de cœurs tensoriels** (TU11x) : pas de « cooperative matrix » dans NVK ; mais `shaderIntegerDotProduct` (DP4A), `shaderFloat16`, sous-groupes de 32 |
| Place | `01:00.0` (sa fonction son, `01:00.1`, est déjà vue et servie par `hda` : la carte est alimentée au démarrage) |
| Portable hybride | l'écran interne est sur l'Intel ; la NVIDIA ne sert qu'à calculer (c'est tout ce qu'on lui demande) |
| BAR (*à relever*) | typiquement BAR0 16 Mo (registres), BAR1 256 Mo (fenêtre sur la mémoire vidéo), BAR3 32 Mo : à lire dans le journal de pcid du ZBook (étape 0) |

**L'alimentation.** Sur un portable Optimus récent, le GPU peut être coupé (D3cold) : il disparaît alors du bus
(lectures à `0xFFFFFFFF`). nouveau l'allume par les ressources ACPI du port racine (`_PR3` : `_ON`, puis `_PS0`)
quand elles existent, sinon par le `_DSM` d'Optimus. Puisque `01:00.1` répond au démarrage, le firmware d'HP rend la
carte allumée : **règle simple, ne jamais la mettre en D3cold** au début ; la gestion d'énergie viendra après (acpid a
ACPICA : `_PR3`, `_PS0`, `_PS3`). Piège connu sur les portables Turing : D0 → D3hot → D3cold → D0 peut faire
disparaître le GPU derrière certains ponts Intel (Linux saute D3hot pour le pont `0x1901`).

## 2. Les voies possibles, et celle qu'on prend

| Voie | Pour | Contre |
|---|---|---|
| **GSP-RM + service Korin + NVK + Vulkan de llama.cpp** | tout est ouvert sauf le micrologiciel (redistribuable) ; GSP fait l'initialisation de la mémoire, des horloges, de l'énergie ; NVK conforme Vulkan 1.4 sur Turing ; llama.cpp a un backend Vulkan | il faut démarrer GSP (§ 4) et écrire le service ; NVK est encore derrière le pilote propriétaire en vitesse |
| L'ancienne voie de nouveau (sans GSP) | pas de gros micrologiciel | Turing demande alors de signer et charger soi-même le contexte graphique (ACR, FECS, GPCCS), horloges bloquées à celles du démarrage : lent ; nouveau lui-même l'a abandonnée par défaut |
| Les modules ouverts de NVIDIA (open-gpu-kernel-modules, MIT) | supportent le T1200 (`1FBC` dans leur liste) | ce n'est que la moitié noyau : CUDA et le Vulkan de NVIDIA, en espace utilisateur, sont fermés et faits pour Linux. Utiles comme **référence** des structures et messages de GSP (ceux de nouveau en viennent) |
| Nova (le pilote Rust de Linux) | vise Turing et plus récent | « en cours, peut ne pas marcher » ; un essai sur TU117 échouait au booter en mars 2026 : pas un modèle aujourd'hui |

On prend la première, en suivant **nouveau** (`drivers/gpu/drm/nouveau/nvkm/subdev/gsp` de Linux) pour le démarrage
et les messages, et en gardant NVK presque tel quel.

## 3. Architecture

```
  llama.cpp (ggml-vulkan)      vktest, Godot...
          │ VkKit (chargeur Vulkan de Korin) : anv (Intel) et NVK (NVIDIA)
          │ NVK + NAK (Mesa)
          │ backend nvkmd « korin » (dans le process) : mémoire, adresses GPU, soumissions, synchronisation
          │   → messages au service (SVC_CALL) ; mémoire partagée pour la mémoire système vue du GPU
          ▼
  service nvgpu (src/svc/nvgpu, C) ── seul à mapper BAR0 (registres) et BAR1 (fenêtre VRAM), à tenir le DMA
     démarrage GSP (§ 4), files de messages RPC, objets RM (client, device, espaces d'adresses, canaux),
     tables de pages GPU par client, canaux GPFIFO + sonnette, interruptions (MSI) et délais
          ▼
  GSP-RM (micrologiciel de NVIDIA, sur le cœur RISC-V du GPU) : initialisation de la VRAM, horloges, énergie,
  ordonnancement des canaux
```

**Pourquoi `nvkmd` plutôt qu'un faux libdrm.** Pour iris et anv, on a imité les ioctls d'i915 (faux libdrm). NVK,
lui, ne touche au noyau que par `nvkmd.h` (629 lignes ; ~3 300 avec le backend nouveau et son winsys) : créer de la
mémoire, la projeter, lier des adresses GPU (`VM_BIND`), soumettre des listes de commandes (`EXEC`), attendre. Un
backend `nvkmd_korin` est plus petit et plus propre que d'imiter les ioctls de nouveau (`VM_INIT`, `VM_BIND`,
`EXEC`, `syncobj`, `GEM_*`, `CHANNEL_*`, `NVIF`…), et il ne dépend pas de leur évolution.

**Sécurité (N3, N11).** Le service a les droits du matériel (MMIO, DMA, IRQ) par sa ligne dans la table des capacités
de vfs (`table_caps` : `G_PCI`, soit `G_MMIO | G_DMA | G_IRQ | G_SVC`, comme `intelgpu` sans `G_WS`). Sans IOMMU (VT-d : étape 4 du durcissement),
le GPU peut lire toute la mémoire : le service doit seul écrire les tables de pages du GPU, ne donner aux clients que
leurs propres tampons, et rendre la mémoire DMA d'un client fini par `DMA_RELEASE` (les limbes DMA du noyau). Le
micrologiciel est vérifié par le GPU lui-même (signature NVIDIA) ; le paquet qui le porte est signé comme les autres.

## 4. Démarrer GSP sur Turing (ce que fait nouveau, `tu102.c`, `fwsec.c`)

1. **Lire le VBIOS** (par la ROM de la BAR, ou PROM dans BAR0) et en extraire **FWSEC**, un petit programme signé
   (« heavy secure ») pour un falcon.
2. **Préparer la mémoire WPR2** en haut de la VRAM : FRTS (1 Mo), l'image de démarrage, l'ELF de GSP-RM projeté par
   une table « radix3 », le tas de GSP, puis le bloc `GspFwWprMeta` qui décrit tout cela.
3. **Lancer FWSEC** sur le falcon de GSP avec la commande `FRTS` (0x15) : il découpe et verrouille WPR2 (le registre
   `0x1fa828`, WPR2_HI, dit si c'est fait).
4. **Lancer `booter_load`** (signé lui aussi) sur le falcon **SEC2**, avec l'adresse de `WprMeta` dans ses boîtes aux
   lettres 0 et 1 : il vérifie et charge le chargeur de GSP sur le cœur RISC-V, qui démarre GSP-RM. TU11x a sa propre
   section de signatures (`.fwsignature_tu11x`).
5. **Parler à GSP-RM** par ses files de messages : `GSP_SET_SYSTEM_INFO`, `SET_REGISTRY`, puis `GET_GSP_STATIC_INFO`
   (la taille de la VRAM, les régions de la mémoire…).
6. À l'arrêt : `booter_unload`, puis FWSEC avec la commande `SB` (0x19).

Micrologiciel (linux-firmware, `nvidia/tu117/gsp` → `tu116/gsp`) : `booter_load-*.bin`, `booter_unload-*.bin`
propres à TU116/TU117, `bootloader-*.bin` et `gsp-*.bin` (de TU102, communs à TU10x et TU11x), en version
`535.113.01` ou `570.144` (nouveau essaie 570 puis 535 pour TU116/TU117). Piège vu sous Nova : sans
`gen_bootloader-570.144.bin`, « WPR2 not created after FWSEC-FRTS ». Licence : `LICENCE.nvidia`, redistribuable, pas
ouvert : un paquet `nvidia-gsp-firmware` (dans `/lib/firmware/nvidia/...`), hors du système.

## 5. Ce que le service fait lui-même une fois GSP démarré

D'après les messages qu'utilise nouveau (`rm/r535`, ~7 000 lignes de C, dont l'affichage et la veille, inutiles ici) :

* **Objets RM** par `GSP_RM_ALLOC` / `GSP_RM_CONTROL` : client racine, `NV01_DEVICE_0`, `NV20_SUBDEVICE_0`, espace
  d'adresses `FERMI_VASPACE_A` (0x90f1), groupe de canaux, canal `TURING_CHANNEL_GPFIFO_A` (0xc46f), sonnette
  `TURING_USERMODE_A` (0xc461), copie `TURING_DMA_COPY_A` (0xc5b5) et **calcul `TURING_COMPUTE_A` (0xc5c0)**.
* **Contextes graphiques** : tampons alloués par le service, tailles lues de GSP, remis à GSP
  (`GPU_PROMOTE_CTX`) ; ordonnancement par `NVA06F_CTRL_CMD_BIND` et `GPFIFO_SCHEDULE`.
* **Mémoire virtuelle du GPU** : le service tient les tables de pages et en donne le répertoire à GSP
  (`DMA_SET_PAGE_DIRECTORY`, `VASPACE_COPY_SERVER_RESERVED_PDES`) ; une table par client (comme les PPGTT d'Intel).
* **BAR1** : la fenêtre du processeur sur la VRAM (256 Mo), par une table du service ; **BAR2** : la mémoire
  d'instance (`UPDATE_BAR_PDE`).
* **Interruptions** : la table de routage vient de GSP (`INTR_GET_KERNEL_TABLE`), plus celles des files de messages.

## 6. NVK et NAK pour Korin

* **Mesa** est déjà porté (iris, anv, lavapipe : `tools/mesa`). NVK s'ajoute à la même construction, avec son
  backend `nvkmd_korin`, comme `korin-pc.patch` l'a fait pour anv.
* **NAK** (le compilateur de shaders de NVK) est en Rust (~55 000 lignes) : Mesa demande rustc ≥ 1.85, bindgen
  ≥ 0.71.1 (sauf 0.72.0, 0.73.0 et 0.73.1) et meson ≥ 1.7. La cible `x86_64-unknown-korin` existe
  ([RUST.md](../RUST.md)) : NAK se construit en croisé avec Mesa.
* **VkKit** : son chargeur doit voir deux GPU (anv et NVK) ; llama.cpp choisit par `GGML_VK_VISIBLE_DEVICES` (fait
  le 30/11 : un second kit, `/lib/vkkitnv.so`, et un vrai chargeur dans `/lib/vkkit.so`, § 9 et
  [VULKAN.md](VULKAN.md) § 5).
* **Essai** : `vktest` sur la NVIDIA (instance, GPU, un lot vérifié), comme pour anv.

## 7. llama.cpp et Gemma 4

**llama.cpp avec Vulkan.** Le backend Vulkan (`GGML_VULKAN`) n'a rien de propre à NVK : il prendra, sur TU117, les
chemins sans cooperative matrix (scalaire, fp16, et DP4A pour les quantifications). Il compile ses shaders GLSL en
SPIR-V à la construction (`glslc`) : il faut `glslc` (shaderc) pour Korin, ou une construction croisée de llama.cpp
(aujourd'hui construit dans Korin, `tools/llamacpp`). Aucune mesure publiée de llama.cpp sur NVK pour Turing ; pour
repère, une GTX 1660 Ti Mobile (TU116, pilote propriétaire, Vulkan) : ~512 mots/s en lecture et ~57 mots/s en
génération sur Llama-2-7B Q4_0. NVK sera en dessous (synchronisation, compilateur) : à mesurer.

**Gemma 4** (sorti le 2/4/2026, Apache 2.0) :

| Modèle | Paramètres | Q4_K_M | Sur 4 Go |
|---|---|---|---|
| **26B-A4B** | 25,2 G au total, **3,8 G actifs** par mot ; MoE de 128 experts (8 actifs + 1 commun), 30 couches (5 à fenêtre de 1024 pour 1 globale), contexte 256K | 16,9 à 17,0 Go | *estimé* : experts ~22,8 G (en RAM), le reste ~2,4 G (embeddings 0,74, attention ~1,1, MLP dense ~0,54) : ~1,3 à 1,6 Go de poids sur le GPU, plus le cache (petit pour les couches à fenêtre, croît avec le contexte pour les 5 globales) |
| **E4B** | 4,5 G effectifs (8 G avec les embeddings), dense, 42 couches, contexte 128K | 5,0 à 5,4 Go | *estimé* : les embeddings par couche (~2,8 G) restent en RAM dans llama.cpp : ~3 Go sur le GPU ; serré avec le cache : contexte modéré, ou `-ngl` un peu en dessous du total |

Commandes visées (llama.cpp récent) :

```bash
# 26B-A4B : tout sur le GPU sauf les experts ; --fit garde 1 Go de marge par défaut : la baisser sur 4 Go
llama-server -m gemma-4-26B-A4B-it-UD-Q4_K_M.gguf -ngl 99 --cpu-moe -fitt 256 -c 32768 -t 8 --port 8080
# s'il reste de la place : quelques couches d'experts sur le GPU aussi
llama-server ... -ngl 99 --n-cpu-moe 26 ...
# E4B : presque tout sur le GPU
llama-server -m gemma-4-E4B-it-Q4_K_M.gguf -ngl 99 -c 16384 -t 8 --port 8080
```

**Ce qu'on peut en attendre.** Pour le 26B-A4B, chaque mot lit ~0,8 à 0,9 Go d'experts en RAM : la génération reste
bornée par la RAM et le processeur ; le GPU accélère surtout la lecture du texte (le prompt) et la part commune. Pour
E4B, presque tout est sur le GPU : la génération profite de sa mémoire (3 à 4 fois plus rapide que la RAM). Chiffres
à mesurer sur le ZBook.

**Modèles à mesurer à l'étape 6** (`llama-bench`, processeur seul puis NVIDIA ; décidé le 30/11) : un petit modèle
(~3 B, tout en VRAM), Gemma 4 E4B (presque tout en VRAM), Gemma 4 26B-A4B (`--cpu-moe`), et **Devstral** (Mistral,
code ; l'utilisateur le télécharge sur sa VM) : **Devstral Small 2** (24 B, dense, ~14 Go en Q4_K_M) : seul un quart
des couches tient en VRAM : gain faible en génération (×1,2 à ×1,4 attendu), net en lecture du prompt ; cache KV à
borner (`-c`) : sa fenêtre est très longue et le cache prend vite de la VRAM ou de la RAM.
**Premier essai décidé (30/11) : gpt-oss-20b** (MoE, ~3,6 B actifs, MXFP4 ~12–13 Go ; bon avec les outils), par
`llama-server --jinja` (API compatible OpenAI, `--cpu-moe` : les experts en RAM), et **Vibe** branché dessus (son
fournisseur « Autre (compatible OpenAI) », point d'accès `http://127.0.0.1:8080/v1`) : l'utilisateur s'en sert, par
exemple pour faire écrire un Tetris en C/UIKit avec les compétences de `/res/agents/skills`. Puis les autres modèles
(Ministral 3 8B, Gemma 4, Granite 4.0, Devstral Small 2).

## 8. « Colibri » : la partie la plus utile sur le GPU

Idée de l'utilisateur : placer en mémoire du GPU ce qui sert le plus, le reste en RAM (puis sur le NVMe pour les
modèles plus gros que la RAM).

1. **Placement manuel** (llama.cpp tel quel) : `--cpu-moe`, `--n-cpu-moe N`, `-ot "regex=CPU"`. Gain immédiat dès que
   le pilote marche.
2. **Les experts chauds sur le GPU** : un outil mesure l'usage des 128 experts de chaque couche sur des textes
   typiques (un compteur dans le routage de ggml) ; un patch de ggml découpe le tenseur des experts d'une couche
   (aujourd'hui un seul tenseur 3D `ffn_*_exps`) pour en placer les plus utilisés dans la VRAM libre, les autres en
   RAM ; le routage envoie chaque expert là où il est. Un mot dont les experts sont tous chauds ne lit presque rien
   en RAM.
3. **Un cache dynamique** VRAM → RAM → NVMe : les experts montent selon l'usage récent. Le bus (PCIe 3) coûte cher :
   des déplacements rares (par conversation, par sujet), jamais par mot.

Les niveaux 2 et 3 sont un chantier à part, après le pilote ; ils servent aussi sans GPU (RAM → NVMe).

## 9. Étapes

| Étape | Quoi | Vérifié où |
|---|---|---|
| 0 | Relevé sur le ZBook : pcid (BAR, état d'énergie, MSI), `PMC_BOOT_0` (identité de la puce) lu par une sonde | ZBook |
| 1 | Sonde `nvgpu probe` : allumage (D0), BAR0, lecture du VBIOS, extraction de FWSEC, tailles ; rien d'écrit | ZBook |
| 2 | Démarrage GSP : WPR2, FWSEC-FRTS, booter sur SEC2, files de messages, `GET_GSP_STATIC_INFO` (taille de la VRAM au journal) ; puis l'arrêt propre (`booter_unload`) | ZBook (le plus risqué ; nouveau ligne à ligne) |
| 3 | Mémoire et canaux : client, espace d'adresses, BAR1, un canal GPFIFO, **une copie par le moteur de copie** (VRAM ↔ RAM) vérifiée | ZBook |
| 4 | Le service `nvgpu` (protocole calqué sur `nvkmd`, `nvgpu_proto.h`), contexte doré du GR, canaux de calcul, limbes DMA | banc d'essai (faux GSP-RM, faux GPU) ; ZBook |
| 5 | Mesa : NVK + NAK pour Korin, backend `nvkmd_korin` ; VkKit avec deux GPU ; `vktest` sur la NVIDIA | NVK réussi sur le ZBook (30/11) ; VkKit à deux GPU écrit le 30/11, QEMU seulement |
| 6 | llama.cpp avec `GGML_VULKAN` (construction croisée dans WSL, `tools/llamacpp/build-cross.sh`) ; gpt-oss-20b, Gemma 4 E4B puis 26B-A4B | paquet llamacpp 1.0.1 (30/11) : QEMU et faux service seulement ; ZBook à faire |
| 7 | Colibri, niveau 2 (§ 8) | ZBook |

**Étape 1, la sonde (écrite le 29/11, `src/svc/nvgpu/nvgpu.c`)** : `sudo nvgpu probe` au Terminal (un compte ne fait
pas lancer un service de `/sys/svc`, E33). En lecture seule : la fonction PCI (identité, BAR, ROM d'extension, MSI,
lien PCIe, état d'énergie : hors de D0, elle s'arrête sans rien toucher), `PMC_BOOT_0` et la VRAM vue du GPU, WPR2,
les falcons GSP, SEC2 et PMU, la table des moteurs (PTOP) ; le VBIOS lu par la fenêtre PROM (BAR0 + 0x300000) : ses
images, la table BIT et ses entrées, et une copie dans `/home/public/nvgpu-vbios.rom` (à envoyer avec le journal :
l'étape 2 y cherche FWSEC). Si la fenêtre PROM est vide : `sudo nvgpu probe rom` coupe le reflet de la ROM (bit 0 de
la configuration 0x50, comme nouveau) le temps de la lire, puis le remet. Essayée sous QEMU (pas de NVIDIA :
« pas de GPU NVIDIA », la carte VGA de QEMU laissée) ; sa ligne dans la table des capacités de vfs (`G_PCI`) est
dans pc à partir de la version qui la porte.

**Premier journal du ZBook (29/11, pc 2026.11.141)** : `01:00.0`, `10de:1fbc` rév. a1, sous-système `103c:886d`,
classe 030000 ; BAR0 `0x6d000000` (registres), BAR1 `0x60_4000_0000` et BAR3 `0x60_5000_0000` (64 bits,
préchargeables), BAR5 E/S `0x3000` (tailles non mesurées par pcid pour un affichage) ; MSI (1 vecteur, 64 bits), pas
de MSI-X ; lien PCIe 4 x8 (16 GT/s) ; **D0** ; `PMC_BOOT_0 = 167000a1` (TU117, rév. a1), `PMC_ENABLE = 40000101` ;
**VRAM 4096 Mo** ; WPR2 pas en place (FWSEC-FRTS à faire) ; falcons GSP et SEC2 arrêtés (CPUCTL `0x10` : HALTED),
prêts pour le booter ; VBIOS lisible par la fenêtre PROM sans rien couper : image x86 (60 Ko), image EFI (71 Ko,
« dernière »), table BIT à `0x1b0` (17 entrées). L'entrée `p` pointe la table des falcons à `0xf154`, au-delà de
l'image 0 : comme nouveau (`nvbios_addr`), dans l'**image de données de NVIDIA** (type 0xe0) qui suit l'image EFI ;
la première sonde arrêtait sa copie à l'image « dernière » : la seconde copie toute la fenêtre, cherche cette image,
et lit la table des falcons (l'entrée de FWSEC, type 0x85).

**Le VBIOS du ZBook, lu en entier (second journal, 29/11)** : la fenêtre PROM rend 356 Ko, cinq images enchaînées
(la structure NPDE, alignée sur 16 octets de l'adresse absolue, dit la taille et la dernière ; nouveau `image.c`,
`npde.c`) : x86 (`0x00000`, 60 Ko), EFI (`0x0f000`, 71 Ko, « dernière » pour le PCIR, pas pour le NPDE), **deux images
de données de NVIDIA** (type `0xe0`, en-tête « VN » `0x4E56`) à `0x20e00` (48 Ko) et `0x2d000` (167 Ko), puis l'IFR
(type `0x70`, `0x56c00`, la dernière). Adresses au-delà de l'image 0 : `a − 0xf000 + 0x20e00` (`nvbios_addr`). La
table des falcons (BIT `p` → `0xf154` → `0x20f54`) : version 1, 16 entrées de 6 octets ; **FWSEC (type `0x85`,
« prod ») à `0x44838`** dans la copie : descripteur version 2 (`0x003c0201` : en-tête de 60 octets, image de 40 432
octets) ; aussi `0x45` (FWSEC de débogage), `0x42/0x82`, `0x43/0x83`, `0x49/0x89`, `0x01`, `0x08`. Tout ce que
l'étape 2 demande au VBIOS est là, lisible sans rien écrire. La sonde suit maintenant cette chaîne elle-même.

**Mesa NVK et NAK pour Korin (étape 5, commencée le 29/11)** : `sh tools/mesa/configure-nvk.sh` (après
`configure-iris.sh`), dossier `~/armpi-mesa/out-x86_64/build-nvk`. NVK, NAK (Rust), NIL et le runtime de Vulkan
compilent pour Korin PC. Ce qu'il a fallu : la std Rust de la cible construite par `cargo -Zbuild-std` et rangée en
sysroot, la cible **nommée** (`RUST_TARGET_PATH`, un enrobage `korin-rustc`) car meson passe la cible de rustc à
clang pour bindgen ; un éditeur de liens dont le nom ne contient pas « ld » (rustc en déduirait la saveur ld) ; les
en-têtes de la libposix pour bindgen (`bindgen_clang_arguments`) ; bindgen 0.71.1 et cbindgen de l'hôte ; une
libelf minimale à nous (`tools/mesa/nvk/libelf`, lecture d'un ELF en mémoire, pour les cubins). Seul le backend
noyau de nouveau (`nvkmd/nouveau`, DRM) ne compile pas : `nvkmd_korin` le remplace.

**NVK à blanc sous QEMU (29/11)** : `sh tools/mesa/build-nvk.sh` relie vktest en statique avec NVK, NAK et le
backend `nvkmd_korin` (`tools/mesa/nvk/nvkmd_korin`, 18 Mo). Le backend remplace `nvkmd/nouveau` (DRM de Linux) :
un TU117 décrit (celui du ZBook : 10de:1fbc, 4 Go, SM 7.5, classes de Turing), la mémoire en RAM, les adresses du GPU
tenues par deux tas (comme nouveau), des contextes qui finissent tout à la soumission, et une synchro à lui (valeur de
64 bits, binaire ou chronologique) ; seulement avec `NVK_KORIN_DRY=1` (`vktest --dry`), pour qu'aucune app ne voie un
faux GPU. `korin-nvk.patch` : le backend choisi sous `__armpi__`, l'énumération sans DRM
(`nvk_korin_enumerate_physical_devices`), l'identité du pilote `korin_nvk_id` (pas de build-id, comme anv) ; NVK
seul se relie avec un libdrm vide (`tools/mesa/nvk/korin_nodrm.c`). vktest a maintenant un **shader de calcul**
(`vktest_comp.comp` : v[i] = 3i + 7, constantes poussées), le chemin de llama.cpp. Résultat dans Korin PC (QEMU,
`/bin/vktest --dry`) : instance 1.4, « NVIDIA T1200 Laptop GPU (a blanc) », 177 extensions, périphérique, tampons,
lot et barrière chronologique, **shader compilé par NAK en 466 ms**, RÉUSSI. Reste : le service nvgpu (étape 4) à la
place du mode à blanc, et VkKit avec deux GPU.

**Étape 2a, FWSEC-FRTS (écrite le 29/11, `src/svc/nvgpu/frts.h`)** : `sudo nvgpu frts` (avec `rom` si la fenêtre
PROM est vide, `-v` pour chaque registre). La première commande qui écrit dans le GPU ; ligne à ligne d'après nouveau
(`gsp/tu102.c`, `gsp/fwsec.c`, `falcon/gm200.c`, `falcon/gp102.c`, `devinit/tu102.c`). Avant d'écrire, elle vérifie : un
Turing, en D0, le démarrage du GPU fini (GFW : `0x118128` bit 0 et `0x118234 = 0xff`), WPR2 pas en place, le falcon GSP
arrêté et pas en RISC-V, la maîtrise du bus. Puis : la disposition du haut de la VRAM (l'espace de travail du VBIOS par
`0x625f04`, FRTS = 1 Mo dessous, aligné sur 128 Ko) ; FWSEC pris dans le VBIOS (entrée 0x85, descripteur v2), copié en
mémoire DMA et patché (DMEMMAPPER : commande 0x15 ; tampon de commande : `read_vbios` {1, 24, 0, 0, 2} et
`frts_region` {1, 20, adresse >> 12, 0x100, 2}) ; le falcon GSP remis à zéro (0x048, 0x014, 0x3c0, effacement 0x10c,
0x084), le chargeur `acr/bl.bin` en IMEM (en haut, étiquette 0xfd), son descripteur `flcn_bl_dmem_desc_v2` en DMEM
(contexte DMA 4, `PHYS_SYS_NCOH`, 0x610 = 5), lancement (boîte 0 = 0, vecteur 0xfd00, CPUCTL = 2), attente de l'arrêt
(2 s) ; le témoin : `0x001438 >> 16 == 0` et WPR2 (`0x1fa824/828`) posé. Le chargeur vient de linux-firmware
(`nvidia/tu116/acr/bl.bin`, 1 280 octets, redistribuable : `firmware/pc/nvidia`, dans `/lib/firmware/nvidia`).
Essayée contre le VBIOS du ZBook dans un faux GPU sur le PC du cloud : FWSEC à `0x44838`, IMEM 0x9a00 (0x400 non
sûr), DMEM 0x3f0, DMEMMAPPER à +0x360, tampon de commande à +0x3b0, patch conforme ; sous QEMU (pas de NVIDIA) : arrêt
propre. WPR2 reste en place jusqu'à l'extinction : après l'essai, **éteindre** le PC (pas redémarrer).

**Étape 2a RÉUSSIE sur le ZBook (29/11, pc 2026.11.143)** : `sudo nvgpu frts` : GFW fini (`0x118128 = ffffff8f`,
`0x118234 = 3ff`), falcon GSP arrêté, pas en RISC-V ; `0x625f04 = 1` (bit 3 nul : l'espace de travail est en haut,
`0xfff00000`), FRTS à `0xffe00000` (1 Mo) ; FWSEC copié en DMA (`0x82eb000`), chargeur à `0xfe00` ; le falcon s'arrête
aussitôt, boîtes `0 0`, erreur de FWSEC `0000`, **WPR2 `00ffe000 .. 00ffee00`**, soit `0xffe00000 .. 0xffee0000` +
128 Ko : exactement la région FRTS demandée. Le premier micrologiciel signé de NVIDIA lancé par Korin. Suite : 2b,
booter sur SEC2 et GSP-RM.

**Étape 2b, GSP-RM (écrite le 29/11, `src/svc/nvgpu/gsp.h`)** : `sudo nvgpu gsp`, sur un GPU tout juste allumé (WPR2
absent). Ligne à ligne d'après nouveau (`tu102.c`, `tu116.c`, `rm/r535/gsp.c`, `rpc.c`, `falcon/*`, `sec2/tu102.c`),
avec le paquet `nvidia-gsp` (GSP-RM 535.113.01 de linux-firmware : `tools/nvidia/fetch-gsp.sh`). 16 étapes numérotées :
micrologiciels (ELF de GSP-RM lu droit en mémoire DMA, 24 Mo contigus ; chargeur RISC-V, descripteur v4 sans
moniteur ; booter_load et booter_unload, signature de production choisie par le registre de débogage du SEC2), FWSEC
FRTS et SB, table radix3, libos (journaux, RMARGS, files de commandes et de messages), GSP_SET_SYSTEM_INFO et
SET_REGISTRY en file avant le démarrage (sans ACPI : `bValid = 0`), disposition de WPR2 et `GspFwWprMeta`, FRTS, GSP
remis à zéro (RISC-V), booter_load sur SEC2, attente de GSP_INIT_DONE (10 s ; le séquenceur traité), GET_GSP_STATIC_INFO,
puis l'arrêt : UNLOADING_GUEST_DRIVER, GSP remis à zéro, FWSEC-SB, booter_unload, **WPR2 levé** (plus besoin
d'éteindre si tout va bien). Le journal complet est copié dans `/home/public/nvgpu-gsp.log`, les journaux de libos
dans `/home/public/nvgpu-gsp-log*.bin` en cas d'échec. 72 tailles et décalages des structures de RM vérifiés contre
les en-têtes de nouveau ; banc d'essai (faux GSP et faux SEC2, vrais VBIOS et micrologiciels) : la table radix3 relit
l'image exacte, files et sommes de contrôle bonnes, séquenceur, messages à cheval sur la fin de la file, pannes
simulées.

**Étape 2b RÉUSSIE sur le ZBook (29/11, pc 2026.11.144 + nvidia-gsp 1.0.0)** : `sudo nvgpu gsp`, 2,2 s en tout.
`.fwimage` (23,7 Mo) lu en 107 ms en DMA contiguë (`0xbd33000`) ; FWSEC-FRTS : WPR2 `0xffe00000` ; booter_load sur
SEC2 : arrêté en 97 ms, boîte 0 = 0, WPR2 étendu à `0xf7d00000 .. 0xfff00000` (la disposition calculée), RISC-V du GSP
actif (`0x35`) ; GSP-RM envoie `GSP_SEND_USER_SHARED_DATA`, puis `GSP_RUN_CPU_SEQUENCER` (165 commandes : remise à zéro
du cœur, un petit programme chargé par PIO, CORE_RESUME qui relance SEC2), puis **GSP_INIT_DONE en 1307 ms**.
GET_GSP_STATIC_INFO : « NVIDIA T1200 Laptop GPU » (« TU117GL-A »), **2 GPC, 8 TPC** (16 SM), bus mémoire 128 bits, L2
1 Mo, VRAM 4096 Mo, 5 régions FB (utilisable : `0xf80000 .. 0xf7bbffff`, compressible), poignées internes (client
`c2000005`, appareil `abcd0080`, sous-appareil `abcd2080`), PDE de BAR1 `0xf7b30000` et de BAR2 `0xf7bc3000`. Arrêt :
UNLOADING_GUEST_DRIVER (réponse en 227 ms, boîte 0x80000000), GSP remis à zéro, FWSEC-SB (erreur 0), booter_unload :
**WPR2 levé**, GPU rendu dans l'état de départ. Les étapes 0 à 2 sont faites ; suite : étape 3, mémoire et canaux (une
copie par le moteur de copie, vérifiée).

**Étape 3, écrite le 29/11 (pas encore essayée sur le ZBook)** : `sudo nvgpu copy` (`copy.h`, avec `rmobj.h` : les
objets de RM, `mmu.h` : PRAMIN et tables de pages, `chan.h` : le canal ; `gsp.h` coupé en `gsp_boot` /
`gsp_shutdown`, `nvgpu gsp` inchangé). Après le démarrage de GSP-RM, comme nouveau en client de GSP (`rm/r535`) :
`FIFO_GET_DEVICE_INFO_TABLE` et `CE_GET_FAULT_METHOD_BUFFER_SIZE` sur le sous-appareil interne, une liste de copie sans
moteur graphique ; un client, son appareil et son sous-appareil ; `FERMI_VASPACE_A` **externe** puis
`DMA_SET_PAGE_DIRECTORY` (le chemin de nouveau pour ses propres canaux ; `COPY_SERVER_RESERVED_PDES` ne lui sert que pour
le contexte doré) ; nos tables GP100 (pages de 4 Ko) en VRAM écrites par PRAMIN (`ptsys` : en mémoire du PC) ;
l'invalidation du TLB par `0xb830a0..b0` ; le canal `TURING_CHANNEL_GPFIFO_A` (bloc d'instance et USERD en VRAM,
paramètres de `r535_chan_alloc`), `BIND`, `GPFIFO_SCHEDULE`, le jeton (`(liste << 16) | canal`, comparé à
`GET_WORK_SUBMIT_TOKEN`), `TURING_DMA_COPY_A` ; la copie A → B (VRAM, au début du tas de nouveau, 16 Mo) → C de 1 Mo,
sémaphores de la copie et de l'hôte, sonnette `0xbb0090`, C et B (relue par PRAMIN) comparés à A, le débit
(64 × 1 Mo dans chaque sens, heures du GPU) ; tout libéré dans l'ordre inverse, puis l'arrêt de « gsp ». BAR1 pas faite
(sa table est à RM). Journal : `/home/public/nvgpu-copy.log`. Banc d'essai : faux RM (chaque paramètre vérifié contre
r535), fausse VRAM derrière PRAMIN, fausse MMU (format ver2 de NVIDIA), faux hôte et faux moteur de copie qui exécutent
la GPFIFO ; tailles des structures vérifiées contre les en-têtes de nouveau.

**Étape 3 RÉUSSIE sur le ZBook (29/11, pc 2026.11.145)** : `sudo nvgpu copy`, 2,6 s en tout. La table des moteurs
de RM : GR0, CE0 à CE4, NVDEC0, SEC2, NVENC0 ; copie sans graphique sur les listes 8 à 10 : **CE2** choisi (liste 8,
PBDMA 9). Client, appareil, sous-appareil, `FERMI_VASPACE_A` externe et `DMA_SET_PAGE_DIRECTORY` avec nos tables GP100
en VRAM (par PRAMIN, sans souci), canal 0 alloué, BIND, SCHEDULE, jeton `0x00080000` (le nôtre = celui de RM), objet
`TURING_DMA_COPY_A`, sonnette `0xbb0090` (`0xb65000` déjà mis par RM). **La copie A -> B (VRAM) -> C, 1 Mo, est
identique octet pour octet, B relue par PRAMIN aussi** ; débit mesuré à l'heure du GPU : **12,1 Go/s vers la VRAM,
12,8 Go/s depuis** (PCIe 4 x8 : ~15,75 Go/s en théorie). Pas de contexte graphique doré, pas de faute, tout libéré, GSP
arrêté, WPR2 levé. Les étapes 0 à 3 sont faites : le GPU exécute ce que Korin lui donne. Suite : étape 4, le service
`nvgpu` (GSP-RM démarré une fois, objets et canaux à la demande) et le calcul (canal GR avec contexte doré, objet
`TURING_COMPUTE_A`), puis `nvkmd_korin` branché dessus (étape 5).

**Étape 4, le service (écrite le 30/11, pas encore essayée sur le ZBook)** : `sudo nvgpu start` au Terminal (la
commande de `/bin` fait lancer `/sys/svc/nvgpu` par init2 et recopie ses lignes jusqu'à « PRÊT ») ; `nvgpu test`
depuis n'importe quel compte (un client : il ne demande aucun droit) ; `nvgpu status` ; `sudo nvgpu stop` (droits de
`/sys` ou uid 0). Pas au démarrage : la ligne `pci:10de:1fbc = /sys/svc/nvgpu serve` de `/etc/drivers.txt` reste en
commentaire tant que ce n'est pas validé. Tant que le service tourne, `probe`, `frts`, `gsp` et `copy` refusent, et le
service refuse de démarrer si l'une d'elles tient le GPU (pcid le refuserait de toute façon). Journaux :
`/home/public/nvgpu-service.log` (récrit toutes les 5 s au plus, le démarrage gardé) et `/home/public/nvgpu-test.log`.
Fichiers : `svc.h` (le service), `vram.h` (tas de VRAM, plages, réserve DMA), `pgt.h` (un espace d'adressage complet
du GPU), `gr.h` (le contexte doré), `test.h` (l'essai), `nvgpu_proto.h` (le protocole, à inclure tel quel par
`nvkmd_korin` à l'étape 5).

* **Démarrage** : `gsp_boot` (comme « gsp »), la table des moteurs (GR0 sur la liste 0 avec CE0 et CE1, la copie seule
  sur CE2 comme l'étape 3), `CE_GET_FAULT_METHOD_BUFFER_SIZE`, le tas de VRAM (les régions de `GET_GSP_STATIC_INFO`
  que nouveau garde : ni réservées ni protégées, avec compression et ISO : ~3,9 Go), un tableau d'USERD de
  2048 × 0x200 octets (comme `fifo->userd` : l'USERD du canal n à `n × 0x200`, d'accord avec les drapeaux
  `USERD_INDEX`), la page de vidage (`0x100c10`, remise à la fin), puis **le contexte doré, ligne à ligne d'après
  `r535_gr_oneinit`** : un client RM, un `FERMI_VASPACE_A` **non externe** sur nos tables, la plage de 512 Mo à 4 Go
  laissée à RM (`VASPACE_COPY_SERVER_RESERVED_PDES` : PD3, PD2, PD1 et leurs tailles 32, 4096, 4096 octets, pages
  2^47, 2^38, 2^29), un canal GR (numéro 0, privilégié, instance de 0x12000 octets à zéro, USERD à +0x1000, ni BIND
  ni SCHEDULE, la PDB écrite par RM), `INTERNAL_STATIC_KGR_GET_CONTEXT_BUFFERS_INFO` (la table de
  `r535_gr_get_ctxbuf_info` : MAIN + 64 pages d'en-têtes de sous-contextes, PATCH, et les globaux BUNDLE_CB,
  PAGEPOOL, ATTRIBUTE_CB, RTV_CB_GLOBAL, FECS_EVENT, PRIV_ACCESS_MAP et sa copie UNRESTRICTED ; pages 2^12, 2^16 ou
  2^21 selon la taille, alignement d'ATTRIBUTE_CB sur sa taille), `GPU_PROMOTE_CTX` de tous (en VRAM, à zéro ceux
  qu'on initialise, projetés en accès privilégié, lecture seule pour les cartes d'accès, PRIV_ACCESS_MAP non projeté),
  l'objet 3D `TURING_A` qui fait construire le contexte doré par RM, puis tout est rendu sauf les tampons globaux.
  **Un seul écart** : le tampon des méthodes du canal doré est une vraie page DMA (nouveau y passe une adresse de VRAM
  sous l'ouverture « mémoire du PC » ; le canal doré ne tourne jamais). Enfin le canal de copie du service
  (privilégié, sur CE2) : il remet la VRAM à zéro en **adresses physiques** (`SET_DST_PHYS_MODE` LOCAL_FB, la
  constante de REMAP comme `nvk_upload_queue_fill`), essayé sur 1 Mo relu par PRAMIN au démarrage ; s'il échoue,
  PRAMIN sert (~25 Mo/s : lent pour de grosses allocations).
* **Le protocole** (`nvgpu_proto.h`, message de 512 o comme intelgpu) et ce qu'il donne à `nvkmd` :

| Opération | nvkmd | Ce que fait le service |
|---|---|---|
| `INFO`, `VRAM_USED`, `TIMESTAMP` | `pdev` (dev_info), `get_vram_used`, `get_gpu_timestamp` | l'identité, les GPC/TPC de GSP-RM, les classes, VRAM, `bar_size` 0, les adresses du client ; PTIMER |
| `DEV_CREATE` / `DESTROY` | `create_dev` / `destroy` | client RM, appareil, sous-appareil, `FERMI_VASPACE_A` externe et `DMA_SET_PAGE_DIRECTORY` sur nos tables (comme l'étape 3) |
| `CHUNK` / `CHUNK_FREE` | (la mémoire GART) | un tampon partagé du client (`BUF_CREATE` ≤ 64 Mo, `BUF_GRANT` au service) ; le client y découpe ses BO GART, comme `korin_i915` |
| `VRAM_ALLOC` / `VRAM_FREE` | `alloc_mem(VRAM)` / `free` | la VRAM remise à zéro ; rendue au tas quand les lots déjà donnés sont finis |
| `BIND` (11 par appel) | `va_bind_mem`, `va_unbind`, `ctx_bind` | PTE de 4 Ko (VRAM avec `pte_kind`, ou GART), lecture seule possible, vidage du TLB en fin de lot |
| `CTX_CREATE` / `DESTROY` | `create_ctx(engines)` / `destroy` | COPY seul : canal sur CE2 ; sinon canal GR (`priv = false` comme abi16) avec les objets de `nouveau_ws_context_create` (copie du GR = CE0, 2D, 3D, M2MF, calcul) et `PROMOTE_CTX` avant le premier objet graphique |
| `EXEC` (29 par appel, `MORE`) | `ctx_exec` (`incomplete`, `no_prefetch`) | les entrées GPFIFO du client, puis une barrière à nous (sémaphore de l'hôte en 64 bits, avec WFI, puis SYS_MEMBAR), GP_PUT, sonnette ; rend la valeur |
| `WAIT`, `CTX_STATUS` | `ctx_wait`, `ctx_sync`, synchros chronologiques | la barrière : le client la lit lui-même dans son morceau (16 o : valeur, raison d'une perte), `WAIT` attend sans tourner |
| `STATUS`, `STOP` | — | l'état ; l'arrêt propre (sudo) |

* **Ce qui reste au client** : BIND n'est pas un canal (le client fait ses liaisons par `BIND`). Les synchros (`vk_sync`) restent dans le client :
  une synchro signalée par un contexte est atteinte quand sa barrière atteint la valeur de ce lot. **Pas de
  projection de la VRAM pour le processeur** (`bar_size` 0) : il faudrait un appel du noyau qui donne à un client une
  projection d'une plage de BAR (Korin n'a que des tampons de RAM), et les tables de la BAR1 de RM (comme
  `r535_bar_bar1_init`) ; NVK annonce quand même un type « VRAM visible de l'hôte » dès Maxwell
  (`nvk_physical_device.c`) : retiré dans `korin-nvk.patch` quand `bar_size_B` vaut 0 (étape 5, fait le 30/11).
* **Adresses** : le client a `[4 Ko, 2^39)` (comme NVK sur nouveau, `NOUVEAU_WS_DEVICE_KERNEL_RESERVATION_START`), le
  service garde `[2^39, 2^39 + 64 Go)` dans chaque appareil (GPFIFO et commandes du service en lecture seule pour le
  GPU, la page de la barrière, les tampons de contexte en accès privilégié) : sous 2^40, car une entrée GPFIFO et un
  sémaphore de l'hôte n'ont que 8 bits d'adresse haute. Tables GP100 complètes (PD3 à PT), créées à la demande,
  pages de 4 Ko seulement (les grandes pages de 64 Ko viendront si le TLB coûte), avec une copie en RAM de chaque PT
  pour retrouver les PTE d'une mémoire rendue.
* **Pertes** : `RC_TRIGGERED` d'un de nos canaux, une faute de la MMU dont l'instance est la nôtre, ou un lot sans fin
  (20 s, `hang=ms`) : le contexte est perdu (raison dans sa barrière, `WAIT` et `EXEC` rendent `E_IO`) ; un lot sans
  fin libère aussi le canal chez RM (comme `nouveau_channel_kill`). **Un client qui finit** (avis `SVC_OP_END`) : ses
  canaux sont libérés chez RM (le GPU n'y touche plus), puis sa VRAM, ses tables, ses morceaux.
* **Sécurité** : poignées = indice + génération + pid du propriétaire ; tailles et décalages vérifiés avant d'écrire
  la moindre PTE ; aucune adresse physique ne sort ; canaux des clients non privilégiés (ceux de nouveau aussi) ; le
  service garde la table des capacités de la sonde (`G_PCI` : MMIO, DMA dont l'adresse physique d'un tampon, IRQ,
  SVC) : rien à ajouter. **Limbes DMA** : le noyau garde 10 s les pages DMA d'un pilote fini, jusqu'à ce que pcid
  coupe le maître du bus de ses fonctions puis dise `DMA_RELEASE` ; pcid épargnait toute fonction d'affichage (le
  framebuffer du GOP de l'Intel) : **il coupe maintenant aussi celui d'une NVIDIA** (`10de`, `src/svc/pcid/pcid.c`),
  car un GSP-RM laissé en marche (service tué sans `stop`) lit et écrit nos pages DMA. Le service ne rend sa mémoire
  DMA qu'à sa fin (pas d'appel pour la rendre avant) : il la réutilise (réserve par taille). Tué sans arrêt
  propre : WPR2 reste, GSP-RM coupé du bus ; **éteindre le PC** (pas redémarrer).
* **Vérifié hors ligne** (banc d'essai : le service et `nvgpu test` dans le même process, faux GSP-RM, faux GPU à
  plusieurs canaux ; ASan et UBSan propres) : tout va bien (deux clients l'un après l'autre : 31 vérifications
  chacun, puis un client qui finit au milieu de ses lots) ; RC sur le canal GR ; canal GR bloqué (perdu au délai,
  libéré) ; contexte doré refusé (arrêt propre) ; copie physique sans effet (PRAMIN prend le relais) ; faute de la
  MMU rendue au client ; canal GR refusé. Le faux RM vérifie chaque paramètre contre r535 (l'ordre du doré, les niveaux
  de `COPY_SERVER_RESERVED_PDES` relus dans nos tables, chaque entrée de `PROMOTE_CTX` relue dans les tables du canal :
  PRIV, lecture seule, contiguïté, mise à zéro, mêmes globaux que le doré ; la PDE de RM pas écrasée ; les tampons de
  contexte encore projetés quand le canal est libéré ; les drapeaux des canaux) ; la fin rend tout (objets RM, VRAM,
  tampons, numéros de canal, fenêtre PRAMIN, page de vidage, WPR2 levé). 13 tailles et décalages de plus vérifiés
  contre les en-têtes de nouveau, et les drapeaux des 2048 numéros de canal (privilégiés ou non) contre son `drf.h`.
  `nvgpu copy` et `gsp` donnent le même journal qu'avant. **Ce que le banc ne prouve pas** : que RM accepte le doré
  et nos tampons (c'est le pas de nouveau, qui marche sur TU117), que le GR exécute (le faux GR ne fait que les
  sémaphores et M2MF), la copie en adresses physiques sur le vrai CE.
* **À essayer sur le ZBook** (après un démarrage à froid) : `sudo nvgpu start` (attendre « PRÊT ») ; `nvgpu test`
  (attendu : « RÉUSSI : 31 vérifications ») ; `nvgpu status` ; `sudo nvgpu stop` (attendu : « ARRÊTÉ proprement »,
  WPR2 levé). Envoyer `/home/public/nvgpu-service.log` et `/home/public/nvgpu-test.log`. En cas d'échec au doré :
  le journal dit l'étape ; `-v` donne tous les RPC.

**Étape 4 RÉUSSIE sur le ZBook (30/11, pc 2026.11.146)** : `sudo nvgpu start` -> PRÊT (GSP-RM, **contexte doré accepté
par RM** : 9 tampons, globaux gardés, 11,8 Mo de VRAM ; zéro de la VRAM par le moteur de copie ; tas de VRAM de 3900
Mo) ; `nvgpu test` depuis un compte ordinaire : **RÉUSSI, 32 vérifications** : contexte COPY (canal 1, CE2) : VRAM neuve
à zéro, A -> B -> C identique, 12,2 / 12,7 Go/s ; contexte comme NVK sur le canal GR (canal 2 : copie, 2D, 3D, M2MF,
calcul) : le lot s'exécute, sémaphores de `TURING_COMPUTE_A` et `TURING_A` écrits, 64 octets par
`KEPLER_INLINE_TO_MEMORY_B`, 4 Ko copiés par la copie du canal GR ; barrière 64 bits de l'hôte lue sans appel ; refus
attendus (poignées, adresses, STOP d'un compte) ; tout rendu. `sudo nvgpu stop` : « ARRÊTÉ proprement : 7 lots en 23 s,
0 contexte perdu », WPR2 levé. Suite : étape 5, `nvkmd_korin` sur le service (NVK et NAK sur le vrai GPU, vktest).

**Étape 5, NVK sur le service (écrite le 30/11, essayée sous QEMU seulement)** : `nvkmd_korin`
(`tools/mesa/nvk/nvkmd_korin`) a maintenant deux modes : le **service nvgpu** s'il tourne (sinon pas de GPU, une liste
vide : « pas de GPU NVIDIA »), et le mode à blanc sur demande (`NVK_KORIN_DRY=1`). Avec le service :

* **pdev** : `NVG_OP_INFO` (version, état, puce de Turing, adresses `[4 Ko, 2^39)` et pages de 4 Ko vérifiées) ->
  `nv_device_info` : nom, identité PCI, GPC/TPC/warps de GSP-RM, classes, VRAM = le tas du service, `bar_size` 0.
  `kmd_info` : `get_vram_used` (toute la VRAM prise, par `VRAM_USED`), ni dma-buf, ni mémoire pavée à l'allocation
  (`has_alloc_tiled` : pas de modificateurs à partager), ni projection fixe, ni compression. Le mode à blanc a aussi
  `bar_size` 0 maintenant : mêmes types de mémoire que le vrai.
* **Mémoire** : tout ce qui doit être vu du processeur (`CAN_MAP`) ou demandé en GART va en **GART** : des tranches de
  morceaux communs de 16 Mo (tas `util_vma` par morceau ; au-delà de 4 Mo, un morceau à soi ; plus de 64 Mo : des
  tampons de numéros consécutifs, projetés bout à bout, comme `korin_i915`) ; un morceau commun vide est rendu
  (`CHUNK_FREE`, et s'il est encore pris, `E_BUSY`, réessayé plus tard). Le reste (`LOCAL`, `VRAM`) en **VRAM**
  (`VRAM_ALLOC` ; VRAM pleine et `LOCAL` sans sorte de PTE : la GART). La VRAM n'est pas projetable (`map` refusé) :
  NVK, sans grande BAR, envoie déjà ses shaders par sa file d'envoi (moteur de copie) ; le type « VRAM visible »
  est retiré (`korin-nvk.patch`). **Limites** : 64 morceaux par client au service, 128 tampons partagés dans tout le
  noyau (`BUF_MAX` ; 2 688 depuis le 27/12/2026).
* **Adresses et liaisons** : deux tas d'adresses comme nouveau ; `bind`/`unbind` par `NVG_OP_BIND` (11 par appel,
  deux liaisons qui se suivent fusionnées), VRAM avec la `pte_kind` de l'adresse ; libérer une adresse la délie.
  **La GART est liée en sorte 0** : le service refuse une sorte en mémoire du PC ; une image pavée (Z24S8,
  GENERIC_MEMORY...) n'y va que si l'application choisit un type visible de l'hôte (copie d'image par l'hôte) — sous
  Linux, nouveau y met la sorte (sans compression) ; un avertissement le dit. Pas de PTE « éparses » : une adresse
  `SPARSE` jamais liée fait une faute, pas un zéro (résidence éparse : pas pour llama.cpp).
* **Contextes** : `CTX_CREATE` avec les moteurs de NVK (`COPY` seul : un canal de copie sur CE2 — la file d'envoi de
  NVK, et les **deux files de copie seule** que NVK montre maintenant, `has_transfer_queue` : sans elles, NVK copie
  et remplit par des shaders ; llama.cpp y fait ses envois — ; sinon le canal GR) et la barrière dans une page GART de l'appareil (256 places). **Le backend lie lui-même
  les sous-canaux** (copie 4, 2D 3, M2MF 2, plus 3D 0 et calcul 1) par un premier lot à lui : NVK ne fait
  `SET_OBJECT` que pour la 3D et le calcul (sous Linux, le reste est lié sans lui) ; c'est ce que `nvgpu test` a
  fait sur le ZBook. `BIND` (file éparse) : pas de canal, liaisons tout de suite.
* **Lots** : `exec` -> `NVG_OP_EXEC`, 29 entrées par appel, `NVG_EXEC_MORE` entre deux appels d'une même soumission
  (une méthode coupée, `incomplete`, reste dans la même suite), `NO_PREFETCH` ; une barrière forcée entre deux entrées
  complètes toutes les 256 entrées (la GPFIFO du service a 1024 places) ; `E_AGAIN` (GPFIFO pleine) : attendre un lot
  de plus, redonner ; `E_IO` : contexte perdu -> `VK_ERROR_DEVICE_LOST`.
* **Synchros** (`nvkmd_korin_sync`, un verrou commun) : une valeur atteinte, et des **points** (valeur, contexte,
  barrière N). `signal` d'un contexte : un point pour la dernière barrière donnée (ou tout de suite si elle est déjà
  passée) ; une valeur est atteinte quand la barrière, **lue dans le morceau sans appel**, arrive à N. Les attentes
  du processeur relisent les barrières, tournent un peu, puis dorment dans le service (`NVG_OP_WAIT`, par tranches
  de 50 ms, 2 ms si l'on attend « n'importe laquelle ») ; sans point (signal du processeur attendu), sur une
  condition que chaque changement réveille. `WAIT_PENDING` : soumis = un point existe ; le runtime de Vulkan
  (« assisted », fil de soumission à la demande) ne donne donc à NVK que des attentes déjà soumises.
  **L'attente d'un lot sur un autre contexte** (`ctx_wait`, par exemple la file principale qui attend la file
  d'envoi des shaders) : **par le GPU**, un sémaphore de l'hôte `ACQ_STRICT_GEQ` 64 bits (avec
  `ACQUIRE_SWITCH_TSG`) sur la barrière de l'autre canal, mis dans un lot à nous juste avant les commandes suivantes
  (ou seul, avant un `signal` sans lot) ; même canal : rien (la barrière attend l'inactivité du moteur). Pour un
  autre appareil, le contexte `BIND`, ou `NVK_KORIN_CPU_WAIT=1` : le processeur attend avant de soumettre. Un
  contexte détruit garde sa chronologie (comptée) : ses points tombent à sa valeur finale ; des lots jamais finis la
  rendent perdue (`DEVICE_LOST` aux attentes).
* `get_gpu_timestamp` : `NVG_OP_TIMESTAMP` (PTIMER, ns). `NVK_KORIN_TRACE=1` : morceaux, contextes, et à la fin de
  chaque contexte ses lots et ses attentes (par le GPU, par le processeur).
* **`korin-nvk.patch`** : en plus d'avant, une seule retouche : pas de type de mémoire « VRAM visible de l'hôte »
  quand `bar_size_B` vaut 0. Le protocole (`src/svc/nvgpu/nvgpu_proto.h`) est copié à côté du backend
  (`configure-nvk.sh`, `build-nvk.sh`).
* **vktest** (`tools/mesa/anv/vktest.c`) dit son mode (le GPU, à blanc, faux service), puis en plus de remplir, copier
  et calculer sur la file de dessin : **des synchros sur les deux files de copie seule** (deux canaux du moteur de
  copie : un remplissage sur la première, qui signale un sémaphore binaire, que la seconde attend — **une attente
  entre deux canaux, par le GPU** — avant de copier ; une `VkFence` ; une attente avant le signal : un lot attend la
  valeur 5 d'une chronologique que le processeur donne 100 ms plus tard, rien ne doit partir avant), remplissage et
  copies vérifiés. Sans service : « pas de GPU NVIDIA : service nvgpu absent ? ».
* **Le faux service** `nvgpufake` (`tools/nvidia/fake/nvgpufake.c`, construit par `build-nvk.sh`) : un service
  « nvgpu » de compte (sans droits) qui lance la commande donnée et la sert, avec les vérifications du vrai service
  (poignées, bornes, sorte refusée en GART, `CHUNK_FREE` occupé, GPFIFO pleine) et un « GPU » qui lit vraiment les
  commandes de chaque canal, dans l'ordre, 2 ms après leur envoi : `SET_OBJECT` (une méthode d'un sous-canal non lié
  est une faute), sémaphores de l'hôte (écritures, et **attentes ACQ_* qui bloquent vraiment le canal**), la copie
  (pitch, lignes, remap et constantes, son sémaphore), l'écriture en ligne (M2MF/3D/calcul), les sémaphores de rapport ;
  toute adresse doit être liée (sinon faute de la MMU, contexte perdu). Les shaders (calcul, dessin) ne sont pas
  exécutés : vktest le sait (le nom du GPU) et ne vérifie que ce que la copie écrit.

**Vérifié sous QEMU (30/11, image PC, vktest et nvgpufake dans `/bin`)** :
* `vktest --dry` : **RÉUSSI** (mode « à blanc », deux types de mémoire : VRAM 4096 Mo et mémoire du PC ; file de
  dessin et deux files de copie ; lot et barrière chronologique ; sémaphore binaire entre deux files et `VkFence` ;
  attente avant le signal ; shader compilé par NAK) ;
* `vktest` sans service : « pas de GPU NVIDIA (VkResult 0, 0 GPU) : service nvgpu absent ? », code 1, rien d'autre ;
* `nvgpufake /bin/vktest` : **RÉUSSI**, tout le chemin du protocole : appareil physique par `INFO` (« NVIDIA T1200
  Laptop GPU (faux service) », 3900 Mo), 4 contextes (la file d'envoi et les deux files de copie : canaux de copie ;
  la file de dessin : canal GR, moteurs `0x15` = copie, 3D, calcul), 13 lots, 46 liaisons, 4 VRAM, un morceau,
  **sous-canaux tous liés** (aucune méthode d'un sous-canal non lié : le premier lot du backend fait son travail),
  aucune faute de la MMU (toute adresse que NVK donne au GPU est liée), 5 copies et 4 remplissages par le moteur de
  copie (dont les shaders envoyés en VRAM par la file d'envoi), **remplissage et copie vérifiés** à travers un
  sémaphore binaire entre deux canaux, attente avant le signal vérifiée ; 3 attentes entre canaux par le GPU ;
* `nvgpufake -r -d 20` (canaux pris du dernier au premier, lots finis 20 ms après l'envoi) : RÉUSSI, et **2 des 3
  attentes par le GPU ont vraiment bloqué** leur canal avant de passer (le sémaphore ACQ_STRICT_GEQ 64 bits sur la
  barrière de l'autre canal est bien formé, et placé avant les commandes qui en dépendent) ;
* `nvgpufake -g 5 -d 30` (GPFIFO de 5 entrées, lots lents) : RÉUSSI, la GPFIFO pleine une fois (`E_AGAIN` : le
  backend attend un lot de plus et redonne).
* Ce que QEMU ne montre pas : que le vrai GPU exécute les shaders de NVK (le remplissage et la copie de la file de
  dessin, le calcul), et que le sémaphore d'attente de l'hôte se comporte sur le TU117 comme dans le faux service.

**À essayer sur le ZBook** (démarrage à froid) : le vktest de NVK (`~/armpi-mesa/out-x86_64/nvk/vktest`, 18 Mo,
statique) copié en **`/bin/nvktest`** (le `/bin/vktest` du paquet est celui d'anv, lié à VkKit ; hors de `/bin`, la
règle d'exécution le refuse) ; `sudo nvgpu start` (PRÊT) ; `nvktest` depuis un compte ordinaire, attendu : « mode : le
GPU (NVK, service nvgpu) », tampons vérifiés (A rempli par un shader de NVK, sa moitié copiée), sémaphore binaire et
attente avant le signal avec copies vérifiées, shader compilé par NAK, **calcul vérifié (v[i] = 3i + 7)**, « RÉUSSI »
; puis `nvktest --cpu-wait` (`NVK_KORIN_CPU_WAIT=1` : les attentes entre canaux par le processeur : si seul celui-ci
passe, l'attente par le GPU est en cause) ; `nvktest --trace -d` pour le détail ; `sudo nvgpu stop`. Envoyer la sortie
de vktest et `/home/public/nvgpu-service.log`.

**VkKit avec deux GPU (proposé le 30/11 ; fait le même jour, plus bas : « VkKit à deux GPU »)** : `/lib/vkkit.so` est anv seul, et son chargeur (`vkkit_loader.c`) n'en
est pas un : il rend les fonctions d'anv telles quelles (les objets d'anv portent la marque du chargeur). Relier NVK
dans le même kit ne marche pas : les deux pilotes contiennent chacun le runtime de Vulkan de Mesa (relié en entier :
`vk_*` en double), `vk_icdGetInstanceProcAddr` en double, et des copies de `libmesa_util`, NIR, `libcompiler`
construites avec deux configurations meson différentes (`build-vk` et `build-nvk`) ; les deux faux libdrm
(`korin_i915.c`, `korin_nodrm.c`) aussi. La voie proposée : **un second kit `/lib/vkkit-nv.so`** (NVK, construit
comme vkkit par `build-vkkit-pc.sh` avec `VKKIT_DRIVER=nvk`, ses symboles renommés comme GlKit et VkKit le sont déjà
l'un de l'autre, sa zone par thread mesurée), et **un vrai chargeur dans `libvkkit.a`** : deux ICD, une instance dans
chacun, `vkEnumeratePhysicalDevices` qui met bout à bout leurs GPU, des trampolines pour les fonctions d'instance qui
prennent un `VkPhysicalDevice` (le pilote de ce GPU), `vkCreateDevice` vers le bon ICD puis `vkGetDeviceProcAddr`
du pilote (les fonctions d'appareil restent directes) ; les surfaces (`VkSurfaceKHR`) enveloppées par le chargeur,
une par ICD. llama.cpp choisira alors par `GGML_VK_VISIBLE_DEVICES`. En attendant, une application liée en statique
(comme vktest) a NVK seul.

**Étape 5 RÉUSSIE sur le ZBook (30/11, nvktest 1.0.0)** : `sudo nvgpu start`, puis `nvktest` : **RÉUSSI**. NVK (Mesa
26.2) sur le vrai TU117 par le service : 4 contextes (deux files de copie et un canal de copie sur CE2, le canal GR avec
copie, 3D et calcul), tampons, sémaphores entre files, attente avant le signal, et **le shader de calcul compilé par NAK
exécuté par le GPU et vérifié** (v[i] = 3i + 7, 262 144 mots en 2,8 ms ; compilation 238 ms) ; Vulkan 1.4.354, 177 extensions, 3900 Mo de VRAM et 24 Go de mémoire du PC annoncés, appareil créé en 69 ms, sémaphore entre files en 0,05 ms ; aucune faute ni perte au service, client rendu proprement. Vulkan
tourne sur la NVIDIA de Korin. Suite : VkKit à deux GPU (un second kit pour NVK et un vrai chargeur), puis llama.cpp
avec `GGML_VULKAN` (étape 6).

**VkKit à deux GPU (écrit le 30/11, essayé sous QEMU seulement)** : la proposition ci-dessus, avec une différence :
**le chargeur est dans `/lib/vkkit.so`**, pas dans `libvkkit.a`, pour que Godot et Blender, déjà reliés, aient les
deux GPU sans être reliés à nouveau. Le détail : [VULKAN.md](VULKAN.md) § 5. En bref :

* `/lib/vkkitnv.so` (16 Mo) : NVK, NAK et `nvkmd_korin` en kit (`build-vkkit-pc.sh`, appelé par `build-nvk.sh`),
  ses `vk_icd*` tels quels ; `/lib/vkkit.so` : anv (ses `vk_icd*` renommés `anv_icd*`) et le chargeur
  (`tools/mesa/vkkit/vkloader.c`), qui lie `vkkitnv.so` au process à la première commande globale (la table de
  symboles du programme, la fin de sa zone par thread). Deux runtimes de Mesa côte à côte dans un process : chaque
  kit se lie à lui-même d'abord, tout le reste est caché.
* Un pilote seul (pas de `vkkitnv.so`, service nvgpu arrêté, `KORIN_VK_GPU=intel`) : l'instance d'anv telle quelle,
  comme avant. Deux pilotes : une instance par pilote, les GPU mis bout à bout (**la NVIDIA en 0**, les GPU séparés
  d'abord comme Vulkan-Loader sous Linux), trampolines pour les fonctions d'appareil physique, la table du chargeur
  dans le premier mot des appareils, files et tampons de commandes, surfaces par pilote (NVK de Korin n'en avait pas
  au 30/11 ; depuis le 07/12, la WSI de Korin : VULKAN.md § 6).
* Choix : `KORIN_VK_GPU=nvidia`, `intel`, `intel,nvidia` ; llama.cpp : `GGML_VK_VISIBLE_DEVICES`.
  `VK_LOADER_DEBUG=1` : ce que fait le chargeur.
* Un programme relié à une `libvkkit.a` d'avant (Godot, Blender des paquets actuels) garde l'Intel seul : il ne donne
  pas au kit ce dont NVK a besoin (20 symboles de plus : `_Unwind_*` de Rust, `pthread_key_*`…) ; le relier à
  nouveau pour la NVIDIA.
* `vktest` : la liste des GPU, puis les essais sur le premier ; `--all` sur chacun, `--gpu N`, `--dry-intel`,
  `--dry-nvidia`.

**À essayer sur le ZBook** (paquets `pc`, `vktest`, `vkkitnv`) : `sudo nvgpu start`, puis `export VK_LOADER_DEBUG=1` et `vktest
--all` (attendu : deux GPU, « 0 : NVIDIA T1200 Laptop GPU (GPU séparé, NVK) », « 1 : Intel(R) UHD Graphics (TGL GT1)
(GPU intégré, anv) », puis RÉUSSI pour chacun, calcul vérifié sur les deux) ; `vktest --win` (la fenêtre sur l'Intel,
le premier GPU qui sait montrer) ; `sudo nvgpu stop`, puis `vktest` (l'Intel seul, comme avant) ;
`sudo nvgpu start`, `export KORIN_VK_GPU=intel`, `vktest` (l'Intel seul, NVK pas chargé), `unset KORIN_VK_GPU`. Envoyer les sorties et `/home/public/nvgpu-service.log`.

**Étape 6, llama.cpp sur Vulkan (30/11, QEMU seulement)** : llama.cpp `af5c583` construit en croisé dans WSL avec
`GGML_VULKAN` sur libvkkit.a (`tools/llamacpp/build-cross.sh`, `korin-cross.cmake` ; glslc de l'hôte, Vulkan-Headers
à la version de Mesa) ; paquet **llamacpp 1.0.1** : `llama-run` (le lanceur : le modèle en paramètre, la NVIDIA si le
service tourne ; `--moe` = `--cpu-moe --no-host`), `llama-server`, `llama-cli`, `llama-bench`, `test-backend-ops`.
Avec, publiés le même jour : pc 2026.11.148 (vkkit.so : le correctif des syncobj sans lot, VULKAN.md § 5), vkkitnv
1.0.1, vktest 1.0.6 (la VkKit à deux GPU reconstruite sur la machine de l'utilisateur ; libvkkit.a retient l'instance
que vulkan.hpp crée par `vkGetInstanceProcAddr`). Vérifié sous QEMU (`tools/llamacpp/pctest.py`, KVM) : le processeur
(llama-bench, stories260K) ; sous `nvgpufake` : `llama-cli --list-devices` voit « Vulkan0: NVIDIA T1200 Laptop GPU »,
`test-backend-ops -b Vulkan0 -o ADD` va au bout (5 668 lots, 0 faute ; comparaisons fausses : shaders pas exécutés),
le modèle entier chargé sur la NVIDIA (`-ngl 99`) et la génération lancée. **À faire sur le ZBook** : les commandes
de `tools/llamacpp/README.md` (« Premier essai sur le ZBook ») : `test-backend-ops` d'abord, puis `llama-bench`
processeur / NVIDIA, puis gpt-oss-20b par `llama-run … --moe` et Vibe.

Les étapes 0 à 3 décident de tout : si GSP démarre et qu'une copie passe, le reste est du travail connu (le même
chemin que pour l'Intel, plus NVK).

## 9 bis. Plus tard : le second écran par le HDMI

La table des sorties (DCB 4.1) du VBIOS du ZBook déclare le **HDMI sur la NVIDIA** (connecteur 4, type `0x61`,
TMDS, SOR 4), avec l'eDP de l'écran interne (connecteur 3, `0x47` : il y a sans doute un commutateur, le mode « GPU
dédié » du BIOS), deux DisplayPort (`0x46`, sans doute les USB-C) et un mini-DP (`0x48`). Le double écran par le
HDMI demande donc un pilote d'affichage NVIDIA : le moteur d'affichage (classe `C57D` de Turing) par GSP-RM, le mode
et la liaison TMDS, et un tampon de l'écran que la NVIDIA lit, Elegant composant toujours sur l'Intel. Après le calcul
(il reprend GSP, canaux et mémoire des étapes 2 à 4). À vérifier d'abord : si un USB-C sort par l'Intel (sa VBT),
un adaptateur USB-C vers HDMI donnerait le second écran sans la NVIDIA, si le pilote d'affichage Intel de Korin
sait mener une deuxième sortie.

## 10. Risques

* **GSP ne démarre pas** (ordre des étapes, version du micrologiciel, signatures TU11x) : on suit nouveau à la lettre,
  avec ses deux versions (570.144, puis 535.113.01) ; chaque étape a un témoin (WPR2_HI, boîtes aux lettres de SEC2).
* **Un mauvais registre bloque la machine** : sonde en lecture seule d'abord ; écritures seulement aux étapes 2-3,
  journal du noyau avant chaque pas.
* **NVK lent** : il progresse vite mais reste derrière le pilote propriétaire ; sans cœurs tensoriels, TU117 n'a que
  les chemins scalaires et DP4A.
* **4 Go** : le 26B-A4B ne tient pas en entier, et sa génération reste liée à la RAM : le vrai gain est sur E4B et sur
  la lecture du prompt, puis avec Colibri.
* **Énergie** : un GPU allumé en permanence vide la batterie ; la gestion D3cold (et son piège Turing) viendra après.

## Sources (lues le 29/11/2026)

* nouveau, GSP de Turing : `drivers/gpu/drm/nouveau/nvkm/subdev/gsp/{tu102.c,tu116.c,fwsec.c}`, `rm/r535/`
  (Linux v7.4-rc4) ; GSP par défaut sur Turing depuis 6.18 ; prise en charge de r570.144 (série de Ben Skeggs,
  avril-mai 2025).
* linux-firmware, `WHENCE` : `nvidia/tu117/gsp` → `tu116/gsp` ; `LICENCE.nvidia`.
* Mesa : `docs.mesa3d.org/drivers/nvk.html` ; `src/nouveau/vulkan/nvkmd/nvkmd.h` ; `nvk_physical_device.c`
  (`is_tu11x`, pas de cooperative matrix) ; `meson.build` (rustc, bindgen).
* NVIDIA open-gpu-kernel-modules (T1200 `1FBC` dans la liste) ; nova-core (Linux, Rust) : en cours.
* llama.cpp : `common/arg.cpp` (`--cpu-moe`, `--n-cpu-moe`, `-ot`, `--fit`), `ggml/src/ggml-vulkan` ; discussion
  #10879 (mesures Vulkan) ; billet de Dave Airlie (juillet 2025) sur llama.cpp et NVK.
* Gemma 4 : la fiche du modèle (gemma.ai), `config.json` de `google/gemma-4-26B-A4B-it` ; tailles GGUF (unsloth,
  bartowski).
