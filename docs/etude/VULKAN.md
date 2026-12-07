# Vulkan sur Korin PC

Étude et état du chantier commencé le 16/11/2026 à la demande de l'utilisateur, après le port de Godot
([GODOT.md](../GODOT.md)) : avoir Vulkan sur le PC, d'abord sur le GPU Intel du ZBook (anv, le pilote Vulkan
d'Intel de Mesa), puis sur la NVIDIA (NVK), en réutilisant le même travail. Le GPU Intel et son service :
[GPU-INTEL.md](GPU-INTEL.md).

## 0. En bref

| Étape | Quoi | État |
|---|---|---|
| 1 | anv construit pour Korin, `vktest` sans affichage : instance, GPU, périphérique, un lot vérifié | **validé sur le ZBook (16/11)** : `vktest` RÉUSSI sur le vrai GPU (paquet vktest 1.0.0) ; à blanc sous QEMU aussi |
| 2 | anv en kit partagé (VkKit, comme GlKit), un chargeur minimal (`vkGetInstanceProcAddr`) | publié (pc 2026.11.29, vktest 1.0.1), à essayer sur le ZBook |
| 3 | la WSI de Korin : une surface headless montrée dans une fenêtre d'Elegant | publiée (vktest 1.0.1 : `vktest --win`), à essayer sur le ZBook |
| 4 | Godot : la plateforme `korin` sur Vulkan (Forward+, Mobile) | publié (godot, godot-templates 4.7.2-2.2), à essayer sur le ZBook |
| 5 | NVIDIA : service du GPU (GSP), backend `nvkmd` de NVK (plutôt qu'un faux libdrm), NVK ; GL par zink | NVK **validé sur le ZBook (30/11)** : [NVIDIA-T1200.md](NVIDIA-T1200.md) |
| 6 | VkKit à deux GPU : NVK en second kit (`/lib/vkkitnv.so`), un vrai chargeur dans `/lib/vkkit.so` | écrit le 30/11 ; `vktest --win` sur la NVIDIA **validé sur le ZBook (07/12)** (§ 5, § 6) |

Ce que Vulkan apporte sur l'Intel UHD du ZBook : les rendus Forward+ et Mobile de Godot (fonctions), pas de la
vitesse (Forward+ y est en général plus lent que Compatibility). Les étapes 2 à 4 servent telles quelles à NVK.

## 1. anv sur le service intelgpu

anv parle au noyau i915 comme iris : BO créés par `GEM_CREATE_EXT`, adresses choisies par le pilote (softpin),
contextes avec moteurs, espaces d'adresses, lots par `EXECBUFFER2` avec barrières chronologiques en extension,
syncobj. Le faux libdrm du PC (`tools/mesa/libdrm-pc/korin_i915.c`) sert déjà tout cela pour iris. Ce qu'anv
demande en plus :

| Besoin | Réponse |
|---|---|
| Trouver le GPU par `drmGetDevices2`, un nœud de rendu, puis `open("/dev/dri/renderD128")` | `drmGetDevice2` annonce un nœud de rendu ; `korin-pc.patch` remplace `open` par `korin_anv_open` (le service, ou à blanc par `KORIN_VK_DRY`) |
| `HAS_WAIT_TIMEOUT`, `HAS_EXECBUF2`, `HAS_EXEC_ASYNC`, `HAS_EXEC_CAPTURE` | rendus à 1 (la capture d'un BO au journal d'un blocage : sans effet) |
| La vue processeur d'un BO par `mmap` du descripteur | `korin_i915_bo_map`, comme iris ; pas de placement (`VK_EXT_map_memory_placed` : refusé) |
| `munmap` de ces vues | jamais : elles appartiennent au faux libdrm (`anv_device_unmap_bo`) |
| Les « sync files » des dma-buf (contrôle au lancement) | tenus pour présents : ils ne servent qu'au partage avec un autre programme |
| Le descripteur fermé par anv à la fin d'une instance | `open_fd` en refait un |
| Le périphérique logique rouvre le GPU (`open` dans `anv_CreateDevice`) | `korin_anv_open` aussi |
| Un build-id lisible (UUID du pilote, cache de shaders) | `korin_vk_id` : le sha1 des archives d'anv, écrit par `build-anv.sh` |
| `drmGetCap` : `DRM_CAP_SYNCOBJ`, `DRM_CAP_SYNCOBJ_TIMELINE` | 1 (sans eux, pas de sémaphore chronologique) |
| La table d'états : un `memfd` de 1 Go | 256 Mo sous `__armpi__` (`SHM_MAX` du noyau : 1008 Mo ; pages prises à l'usage) |
| Les futex (`anv_allocator.c`) | ceux du noyau (`SYS_FUTEX_WAIT`, `SYS_FUTEX_WAKE`), pour anv seulement |
| `drm_format_mod` de `vk_image` (`DETECT_OS_LINUX`) | aussi pour `DETECT_OS_ARMPI` |
| L'affichage KMS (`VK_KHR_display`, `wsi_common_display.c`) | écarté : propriété `korin` du fichier croisé |
| `drmDevicesEqual` (WSI) | dans le faux libdrm |
| `regcomp` et compagnie (`INTEL_DEBUG=attach`) | remplaçants « pas de correspondance » |

Piège de l'édition de liens statique : les tables d'entrées de Vulkan citent leurs fonctions par des références
faibles, qui ne tirent pas un membre d'archive. anv et le runtime de Vulkan sont donc pris en entier
(`--whole-archive`, comme `link_whole` pour `libvulkan_intel.so`) ; sans cela, une entrée reste à 0 (faute à
l'adresse 0 dans `wsi_device_init`).

Essai à blanc (16/11, QEMU, moniteur du noyau, `vktest` mis dans l'initrd) : `vktest --dry -d` réussit ; le GPU
annoncé est « Intel(R) UHD Graphics (TGL GT1) », Vulkan 1.4, 183 extensions, géométrie, pavage, rendu dynamique,
synchronization2, sémaphores chronologiques. Sous QEMU sans KVM, la découverte prend 30 s et le périphérique 5 s
(les shaders internes d'anv compilés par un processeur émulé). `vktest -d` : les messages du pilote (par
`VK_EXT_debug_utils`), le journal du faux libdrm, et une faute dit son adresse et le haut de la pile.

Les barrières chronologiques gardent la simplification d'iris : un syncobj garde le numéro du dernier lot qui le
signale, la valeur d'un point n'est pas suivie. Avec une seule file qui exécute dans l'ordre, attendre le dernier
lot suffit ; à revoir si Godot attend des points en avance (attente avant soumission).

Construction (dans WSL), à part du Mesa de GlKit (`out-x86_64/build-vk`, même source, même fichier croisé, même
zlib) :

```
sh tools/mesa/configure-iris.sh     # (une fois : fichier croisé, zlib, faux libdrm)
sh tools/mesa/configure-anv.sh
sh tools/mesa/build-anv.sh          # -> build/pc/mesa/sdroot/bin/vktest
```

`vktest` est relié en statique à anv (pas de chargeur : `vk_icdGetInstanceProcAddr` directement). Sur le ZBook,
le service intelgpu en marche : `vktest` (ou `vktest -v` pour toutes les extensions) ; il dit chaque étape
(`[ok]`, `[ÉCHEC]`) et finit par `RÉUSSI` si le GPU a rempli et copié le tampon. `vktest --dry` : à blanc, sans
service (sous QEMU), les lots sont comptés et ne partent pas.

## 2. VkKit : anv en kit partagé

`tools/mesa/build-vkkit-pc.sh` (appelé à la fin de `build-anv.sh`) fait de anv, de sa WSI de Korin et du faux
libdrm un kit, comme GlKit : le noyau projette le code une fois pour tous les process, chaque process le lie à lui
(le chargeur de GlKit, `tools/mesa/glkit/glkit.c`, sans sa ligne propre à GL : `KIT_NO_GLAPI`). Les sources de
GlKit (chargeur, script d'édition de liens, `finish.py`, côté programme) sont copiées et renommées `vkkit` : un
programme peut avoir les deux kits. La zone par thread du programme pour le kit : 1 Ko.

| Sortie | Quoi |
|---|---|
| `build/pc/mesa/sdroot/lib/vkkit.so` | le kit (`/lib/vkkit.so`), 26 Mo ; table : `src/kits/vkkit/vkkit.abi` |
| `build/pc/mesa/lib/libvkkit.a` | ce qu'un programme lie : relais de `vk_icd*`, chargeur du kit, imports, et le chargeur Vulkan minimal (`tools/mesa/vkkit/vkkit_loader.c`) |
| `build/pc/mesa/include/vulkan/` | les en-têtes de Vulkan (ceux de Mesa) et `vulkan_korin.h` |
| `build/pc/mesa/sdroot/bin/vktest` | `vktest` lié au kit (427 Ko) |

Le kit n'exporte que l'interface d'un pilote (`vk_icdGetInstanceProcAddr`, `vk_icdNegotiateLoaderICDInterfaceVersion`,
`vk_icdGetPhysicalDeviceProcAddr`). Le chargeur minimal donne `vkGetInstanceProcAddr` (tout le reste en vient :
volk, Godot) et les commandes globales (`vkCreateInstance`, `vkEnumerateInstance*`) ; pas de couches. Les objets
d'anv portent déjà la marque du chargeur : ses fonctions s'appellent directement.

## 3. La WSI de Korin

Pas d'extension à part : une surface de `VK_EXT_headless_surface` (annoncée par anv), avec `VkKorinSurfaceInfo`
(`vulkan_korin.h` : fenêtre d'Elegant, coin de la zone) dans son `pNext`. La retouche de `wsi_common_headless.c`
renvoie une telle surface à `tools/mesa/wsi/wsi_common_korin.c` (copié dans la source par `configure-anv.sh`) ;
sans la structure, une surface headless ordinaire.

* Images : de type « processeur avec copie dans un tampon » de la WSI de Mesa : le programme dessine dans une
  image tuilée, la WSI la fait copier par le GPU dans un tampon linéaire visible du processeur à chaque
  `vkQueuePresentKHR`. Ce tampon est un BO du faux libdrm, donc une tranche d'un tampon partagé du noyau :
  Elegant compose directement depuis lui (`korin_wsi_present` : attache du morceau à son décalage), sans recopie
  par le processeur.
* Un thread par chaîne d'échange attend le fence de l'image, puis l'attache : `vkQueuePresentKHR` rend la main
  tout de suite. L'image à l'écran reste intouchable jusqu'à la suivante ; `vkAcquireNextImageKHR` ne rend
  qu'une image libre.
* Formats : B8G8R8A8 d'abord (l'ordre d'Elegant). La taille de la zone est celle de la chaîne d'échange : une
  fenêtre redimensionnée refait sa chaîne.

`vktest --win` : une fenêtre, un fond qui change de teinte et un carré blanc qui rebondit (aucun shader :
effacement et copie depuis un tampon), les images par seconde au Terminal.

## 4. Godot sur Vulkan

La plateforme `korin` de Godot (`tools/godot/platform/korin`) a Vulkan quand `libvkkit.a` existe
(`tools/godot/build.sh` exporte `KORIN_VK`, `detect.py` met `vulkan` et lie l'archive) :

* `RenderingContextDriverVulkanKorin` (comme celui de X11) : extension de surface `VK_EXT_headless_surface`, la
  surface créée avec la structure de Korin (la fenêtre d'Elegant).
* `DisplayServerKorin` : pour le pilote `vulkan` (Forward+, Mobile), contexte, surface de la fenêtre,
  `RenderingDevice`, `RendererCompositorRD` ; la taille de la fenêtre suit (`window_set_size`), le plein écran
  (une autre fenêtre chez Elegant) refait la surface ; la synchro verticale va au contexte. Sans VkKit, ou si
  Vulkan échoue, le repli en Compatibility (GL ES 3.0), comme avant.
* `korin.patch` : volk n'ouvre pas `libvulkan.so.1` ; il prend `vk_icdGetInstanceProcAddr` de `libvkkit.a`, après
  avoir vérifié que `/lib/vkkit.so` est là (`armpi_kit_open`) : sans le kit, un échec propre (repli en
  Compatibility) plutôt que la fin du programme au premier appel.

## 5. Deux GPU : le chargeur de VkKit (étape 6, 30/11)

Le ZBook a deux GPU : l'Intel (anv, service intelgpu) et la NVIDIA (NVK, service nvgpu,
[NVIDIA-T1200.md](NVIDIA-T1200.md)). VkKit les montre tous les deux à tout programme qui passe par lui (Godot,
Blender, vktest, bientôt llama.cpp), comme le chargeur de Khronos (Vulkan-Loader) le fait sous Linux.

**Deux kits.** Relier anv et NVK dans un seul objet ne marche pas (le runtime de Vulkan de Mesa, `libmesa_util`, NIR
et le compilateur en double, construits par deux configurations de meson ; deux faux libdrm). Donc :

| Kit | Contenu | Exporte |
|---|---|---|
| `/lib/vkkit.so` (26 Mo) | anv, sa WSI de Korin, le faux libdrm, **et le chargeur** (`tools/mesa/vkkit/vkloader.c`) | les `vk_icd*` du chargeur ; ceux d'anv sont renommés `anv_icd*` (`objcopy --redefine-sym` sur des copies des archives qui les nomment, `build-vkkit-pc.sh`) |
| `/lib/vkkitnv.so` (16 Mo) | NVK, NAK (Rust), `nvkmd_korin`, le libdrm vide | les `vk_icd*` de NVK : un pilote ordinaire |

Les deux exportent les mêmes noms : ce n'est pas un conflit, un kit de Korin n'a pas d'espace de noms commun avec un
autre. Chaque kit se lie lui-même (`glkit.c`, renommé) : ses propres symboles d'abord, puis ceux que le programme lui
donne par nom (libc, libstdc++, libgcc) ; tout le reste est caché (`-fvisibility=hidden`, script de version :
`kit_table` et les trois `vk_icd*` seuls dans `.dynsym`, vérifié par `readelf --dyn-syms`). Les deux runtimes de
Mesa, leurs `vk_*` et leurs variables vivent donc côte à côte dans un process sans se voir.

**Le chargeur est dans le kit**, pas dans `libvkkit.a` : un programme déjà relié (Godot par volk et
`vk_icdGetInstanceProcAddr`, Blender par `vkkit_protos.c`) a les deux GPU sans être relié à nouveau. Il lie lui-même
`vkkitnv.so` au process à la première commande globale : `armpi_kit_open("vkkitnv")` (pris au programme, symbole
faible), puis `vkkitnv_init` avec **la même table de symboles du programme** et **la fin de la zone par thread** du
programme (après celle de vkkit, alignée sur 64 octets : `vkkit_sub_area` dans `glkit.c`). La `libvkkit.a` nouvelle
donne au programme les imports des deux kits (`finish.py` avec un second kit : 214 au lieu de 192) et une zone de 1 Ko
(vkkit en prend 16 octets, NVK 100). Un programme relié à une `libvkkit.a` d'avant ne donne ni `armpi_kit_open` ni ce
que seul NVK prend (`_Unwind_*` de Rust, `pthread_key_*`, `realpath`, `writev`…) : il garde **anv seul**, comme avant
(relier à nouveau pour avoir la NVIDIA). Le kit absent, le service nvgpu arrêté, un kit qui ne se lie pas : un GPU de
moins, jamais une erreur.

**Un seul pilote : le chargeur s'efface.** Quand anv est le seul (pas de `vkkitnv.so`, `KORIN_VK_GPU=intel`, ou NVK
sans GPU : son instance est créée, ses GPU comptés, puis elle est détruite), l'instance rendue est celle d'anv et
toutes les fonctions sont celles d'anv, telles quelles : ce que faisait VkKit avant (pas un trampoline de plus).

**Deux pilotes : le contrat du chargeur** (celui de Vulkan-Loader, interface des pilotes version 7, négociée avec
chacun) :

* **Instance** : une instance dans chaque pilote, avec les extensions demandées qu'il a (une extension qu'aucun n'a :
  `VK_ERROR_EXTENSION_NOT_PRESENT`) ; `vkEnumerateInstanceExtensionProperties` rend l'union ; pas de couches (celles
  demandées sont ignorées, comme avant). L'objet rendu est au chargeur.
* **GPU** : `vkEnumeratePhysicalDevices` met bout à bout les GPU des pilotes, en objets du chargeur (le pilote, son
  `VkPhysicalDevice`) ; **ordre** : celui de Vulkan-Loader sous Linux, les GPU séparés d'abord, puis les intégrés —
  la NVIDIA en 0, l'Intel en 1. Raison : les programmes simples prennent le GPU 0, et pour le calcul (llama.cpp) c'est
  la NVIDIA qu'il faut ; Godot et Blender choisissent eux-mêmes (le GPU séparé s'il sait montrer, ci-dessous).
  `vkEnumeratePhysicalDeviceGroups` : les groupes de chaque pilote, traduits, dans le même ordre. Les fonctions qui
  prennent un `VkPhysicalDevice` passent par un trampoline (`vkloader_gen.h`, produit par `gen_loader.py` depuis
  `vulkan_core.h` : 77 fonctions) vers la fonction du pilote de ce GPU, prise à la création de l'instance.
* **Appareil** : `vkCreateDevice` va au pilote du GPU (un `VkDeviceGroupDeviceCreateInfo` traduit le temps de
  l'appel) ; le chargeur met **sa table** (`struct vkl_device` : les 671 fonctions d'appareil du pilote) **dans le
  premier mot** de l'appareil, de ses files (`vkGetDeviceQueue`, `vkGetDeviceQueue2`) et de ses tampons de commandes
  (`vkAllocateCommandBuffers`) : le mot `VK_LOADER_DATA` que les pilotes laissent au chargeur (Mesa n'y relit jamais
  rien : `vk_object_base_init` l'écrit, un tampon recyclé est réécrit à son allocation). `vkGetDeviceProcAddr` rend
  les fonctions **du pilote, directement**, sauf celles qui créent ces objets, prennent une surface (chaînes
  d'échange) ou nomment un objet du chargeur (`vkSetDebugUtilsObjectNameEXT`…) ; `vkGetInstanceProcAddr` d'une
  fonction d'appareil rend un trampoline qui lit ce premier mot (Blender, volk avant `volkLoadDevice`).
* **Surfaces** (`VK_EXT_headless_surface` avec `VkKorinSurfaceInfo`, § 3) : un objet du chargeur, une surface dans
  chaque pilote qui a `VK_KHR_surface` ; `vkGetPhysicalDeviceSurface*` et `vkCreateSwapchainKHR` prennent celle du
  pilote du GPU. NVK de Korin n'a pas de WSI (pas de plateforme de fenêtres : ni `VK_KHR_surface`, ni
  `VK_KHR_swapchain`) : ses GPU répondent `VK_FALSE` à `vkGetPhysicalDeviceSurfaceSupportKHR`. Montrer une image de
  la NVIDIA dans une fenêtre d'Elegant demandera une WSI pour NVK (un tampon de la GART vu par Elegant).
* **Messagers** de `VK_EXT_debug_utils` et `VK_EXT_debug_report` : un par pilote.

**Choisir le GPU.** `KORIN_VK_GPU` : les pilotes à prendre, dans l'ordre où leurs GPU sont rendus (`intel` ou `anv`,
`nvidia` ou `nvk`, séparés par des virgules). `KORIN_VK_GPU=intel` : anv seul, comme avant (NVK pas même chargé) ;
`KORIN_VK_GPU=nvidia` : la NVIDIA seule ; `KORIN_VK_GPU=intel,nvidia` : les deux, l'Intel en 0. llama.cpp a aussi
`GGML_VK_VISIBLE_DEVICES` (les numéros de la liste). `VK_LOADER_DEBUG=1` : ce que fait le chargeur (pilotes, GPU,
ordre), sur la sortie d'erreur.

**vktest** dit maintenant la liste des GPU, puis essaie le premier (avec `--win`, le premier qui sait montrer) ;
`vktest --all` : chacun l'un après l'autre et le résultat de chacun ; `vktest --gpu N` : le GPU N ; `--dry-intel`,
`--dry-nvidia` : un seul pilote à blanc.

**Limites.** Les kits de Korin tiennent dans 16 places (`KIT_MAX` du noyau) : avec glkit, vkkit, vkkitnv et mediakit,
le ZBook en prend 16 ; un kit de plus demandera d'agrandir la table (`src/kernel/core/kits.c`, et la zone des kits de
`mm.h`). La zone par thread d'un kit est mise à zéro (pas de `.tdata` recopié) : NVK en a 32 octets (la liste des
destructeurs par thread de la std de Rust, un `Vec` vide dont le pointeur « pendant » devient nul : sans effet, un
`Vec` de capacité 0 n'est jamais lu ni rendu).

Construction (dans WSL) : `sh tools/mesa/build-nvk.sh` (NVK, puis les kits) ou `sh tools/mesa/build-vkkit-pc.sh`
(seul : `vkkitnv.so` si NVK est construit, `vkkit.so`, `libvkkit.a`, `vktest`) ; `VKKIT_NO_NVK=1` : sans NVK.
`tools/pc/sysroot.sh` met `vkkitnv.so` dans `/lib` (paquet `vkkitnv`, à part de `pc` comme `nvidia-gsp`).

**Vérifié sous QEMU (30/11, image PC q35 sans GPU ; `vktest`, `vktestold` — le vktest d'avant, relié à l'ancienne
`libvkkit.a` — et `nvgpufake` dans `/bin`, `VK_LOADER_DEBUG=1`)** :

* `nvgpufake /bin/vktest --all --dry-intel` : deux pilotes, **deux GPU** : « 0 : NVIDIA T1200 Laptop GPU (faux
  service) (GPU séparé, NVK) ; sans fenêtres », « 1 : Intel(R) UHD Graphics (TGL GT1) (GPU intégré, anv, à blanc) ».
  GPU 0 : tout le chemin de NVK à travers le chargeur (4 contextes, 13 lots, 46 liaisons, aucune faute au faux
  service ; sémaphore entre deux files et attente avant le signal, copies vérifiées ; shader compilé par NAK ; les
  fonctions de file et d'appareil prises par `vkGetInstanceProcAddr`, donc par les trampolines du premier mot) ;
  GPU 1 : anv à blanc par le chargeur, jusqu'au calcul (ci-dessous). Les deux runtimes de Mesa dans un process.
* `vktest --all --dry` (NVK et anv à blanc) : les deux ; `vktest --all --dry-nvidia` (anv sans GPU, NVK à blanc) :
  « instance à 2 pilotes, 1 GPU », **RÉUSSI**.
* `vktest --dry-intel` sans service nvgpu : NVK chargé, « pas de GPU NVIDIA », puis « l'instance d'anv seule » : le
  chemin d'un pilote, 1 GPU.
* `KORIN_VK_GPU=nvidia,intel … vktest --gpu 1` : l'ordre suit la variable, le GPU 1 est l'Intel ;
  `KORIN_VK_GPU=intel` : « 1 pilote (anv seul) », NVK pas chargé.
* `vktestold --dry` (programme d'avant, kit nouveau) : « programme relié à une libvkkit.a d'avant (pas
  d'armpi_kit_open) », anv seul, **la même sortie** que le vktest d'avant sur l'ancien kit ; sans `vkkitnv.so` dans
  `/lib` : « pas de /lib/vkkitnv.so », anv seul.
* **Une faute d'anv à blanc, d'avant ce travail** : sur l'Intel à blanc, le calcul (`run_compute`), juste après
  l'attente avant le signal, tombe dans `i915_queue_exec_locked` (une attente ou un signal dont le `vk_sync` n'est pas
  un syncobj DRM : pointeur nul). L'ancien kit et l'ancien vktest font la même faute au même endroit : elle n'a rien
  à voir avec le chargeur ; à voir sur le vrai GPU (le faux libdrm à blanc, ou les chronologiques émulées).
  **Corrigée le 30/11 (pc 2026.11.148)** : le faux libdrm (`korin_i915.c`) tenait un syncobj sans lot (créé sans
  `SIGNALED`, ou remis à zéro) pour signalé. Après l'attente avant le signal, le runtime de Vulkan passe par son fil de
  soumission : `vkQueueWaitIdle` attendait son sync (rendu tout de suite), le détruisait, et le fil soumettait ensuite
  ce sync libéré (la faute) ; la même cause laissait passer l'attente d'un sémaphore binaire pas encore soumis (le
  « sémaphore binaire pas respecté » vu sur le ZBook). Maintenant comme Linux : sans lot, `WAIT_FOR_SUBMIT` attend,
  sinon `-EINVAL`. `vktest --all` à blanc et sous `nvgpufake` : RÉUSSI sur les deux GPU (QEMU) ; vrai GPU à revoir.
* Ce que QEMU ne montre pas : les deux vrais GPU ensemble (le calcul vérifié sur chacun), `vktest --win` à travers le
  chargeur, Godot et Blender (reliés à l'ancienne `libvkkit.a` : l'Intel seul).

## 6. La NVIDIA sait montrer : la WSI de Korin dans NVK (07/12/2026)

Demande de l'utilisateur : se servir de la NVIDIA pour la 3D et la 2D de Godot (Forward+, Mobile : tout le rendu de
Godot passe alors par Vulkan). NVK avait déjà la WSI de Korin dans sa construction (`wsi_common_korin.c`, la même
source et le même `korin = true` que pour anv) ; il ne l'annonçait pas. Deux retouches :

* `korin-nvk.patch` : `NVK_USE_WSI_PLATFORM` sous `__armpi__` (`VK_KHR_surface`, `VK_KHR_swapchain`,
  `VK_EXT_headless_surface`), comme `ANV_USE_WSI_PLATFORM` pour anv ;
* `tools/mesa/nvk/korin_nodrm.c` : `korin_wsi_present` et `korin_wsi_detach` pour NVK. Les images sont celles de la
  WSI de type « processeur avec copie dans un tampon » (§ 3) : la NVIDIA rend dans une image en VRAM, puis la copie
  dans un tampon linéaire de la GART de `nvkmd_korin`, une tranche d'un tampon partagé du noyau, projeté à
  `KBUF_VA_BASE + n × KBUF_SLOT` : le tampon et son décalage se lisent sur l'adresse ; Elegant (sur l'Intel) le
  projette (`BUF_GRANT` à la première attache) et compose directement depuis lui.

Le chargeur n'a pas changé (surfaces par pilote, § 5). Les GPU séparés venant d'abord, Godot (qui préfère le GPU
séparé qui sait montrer) rend sur la NVIDIA ; `KORIN_VK_GPU=intel` ou `--gpu-index 1` pour l'Intel. Coût de la
copie : une image de 1280×800 (4 Mo) par image montrée sur le PCIe (~12 Go/s), ~0,3 ms. Les programmes doivent être
reliés à la libvkkit.a du 30/11 ou plus récente (Godot 4.7.2-2.6).

**Vérifié sous QEMU** (`tools/llamacpp/pctest.py`, bureau, `nvgpufake`) : `vktest --win` sur la NVIDIA du faux
service : chaîne d'échange de 4 images, 120 images à ~58 images/s (`VKTEST_FRAMES=120`), fenêtre attachée par
Elegant (noire : le faux service n'exécute pas l'effacement de NVK).

**Validé sur le ZBook (07/12, vktest 1.0.7, vkkitnv 1.0.2)** : `sudo nvgpu start`, puis `vktest --win` : « nvk : korin,
service nvgpu : NVIDIA T1200 » au terminal, le carré blanc rebondit sur le fond qui change de couleur, sans
scintillement, à vitesse régulière. Les images de la NVIDIA arrivent donc à l'écran de l'Intel par Elegant. Reste :
Godot en Forward+ (le Racing Kit).
