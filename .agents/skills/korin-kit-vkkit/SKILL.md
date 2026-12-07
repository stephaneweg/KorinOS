---
name: korin-kit-vkkit
description: VkKit, Vulkan sur Korin PC — anv (GPU Intel) et NVK (NVIDIA) de Mesa en kits partagés (/lib/vkkit.so avec le chargeur de Vulkan, /lib/vkkitnv.so), appelés par libvkkit.a (vkGetInstanceProcAddr, vk*), surfaces de Korin (vulkan_korin.h), choix du GPU (KORIN_VK_GPU). À charger pour tout programme C ou C++ du PC qui appelle Vulkan, ou pour porter un programme Vulkan (Godot, Blender, llama.cpp).
---

# VkKit : Vulkan sur Korin PC

Sur le PC seulement (pas sur le Pi). Deux kits : `/lib/vkkit.so` (anv, le pilote du GPU Intel, sa WSI de Korin, et
**le chargeur de Vulkan**) et `/lib/vkkitnv.so` (NVK et NAK, la NVIDIA, par le service `nvgpu`). Le programme lie
`libvkkit.a` : `vkGetInstanceProcAddr`, les commandes globales, et un trampoline pour chaque fonction de
`vulkan_core.h` (appeler `vkCmdDraw` par son nom marche). Pas de `libvulkan.so`, pas de couches de validation.

## Où lire

| Quoi | Dans le dépôt |
|---|---|
| État, conception, mesures | `docs/etude/VULKAN.md` (§ 2 le kit, § 3 la WSI, § 5 les deux GPU), `docs/etude/NVIDIA-T1200.md` |
| Le chargeur (instances, GPU, appareils, surfaces) | `tools/mesa/vkkit/vkloader.c`, `gen_loader.py` |
| Ce que le programme lie | `build/pc/mesa/lib/libvkkit.a`, en-têtes `build/pc/mesa/include/vulkan/` |
| Surface dans une fenêtre d'Elegant | `tools/mesa/vkkit/include/vulkan/vulkan_korin.h` |
| Exemple complet (liste des GPU, lots, calcul, fenêtre) | `tools/mesa/anv/vktest.c` (`/bin/vktest`) |
| Construction | `tools/mesa/build-anv.sh`, `build-nvk.sh`, `build-vkkit-pc.sh` (dans WSL) |

`libvkkit.a` et les en-têtes ne sont pas dans `/devtools/gcc` : un programme Vulkan se construit dans WSL, par la
chaîne croisée `/opt/toolchains/x86_64-onyx-elf-14.2` :

```sh
TC=/opt/toolchains/x86_64-onyx-elf-14.2/bin/x86_64-onyx-elf-      # specs : build/pc/posix/lib/posix.specs
${TC}gcc -specs=posix.specs -O2 -Ibuild/pc/mesa/include -c main.c -o main.o
${TC}g++ -specs=posix.specs -Wl,--gc-sections main.o build/pc/mesa/lib/libvkkit.a -o main
```

Réservé aux programmes liés à libposix (les kits prennent leur libc, libstdc++, libgcc). Lier avec `g++`.

## Choisir le GPU

`vkEnumeratePhysicalDevices` rend les GPU des deux pilotes, **les GPU séparés d'abord** (l'ordre de Vulkan-Loader
sous Linux) : sur le ZBook, la NVIDIA en 0 (si `sudo nvgpu start` a été fait), l'Intel ensuite. Un programme choisit
lui-même (type, `vendorID` 0x10DE NVIDIA / 0x8086 Intel, extensions) ; l'utilisateur, par l'environnement :

- `KORIN_VK_GPU=intel` : l'Intel seul (NVK pas même chargé) ; `KORIN_VK_GPU=nvidia` : la NVIDIA seule ;
  `KORIN_VK_GPU=intel,nvidia` : les deux, dans cet ordre. Absent : tous, séparés d'abord.
- llama.cpp : `GGML_VK_VISIBLE_DEVICES=0` (les numéros de cette liste).
- `VK_LOADER_DEBUG=1` : les pilotes, les GPU et leur ordre, sur la sortie d'erreur.

`vktest` (liste des GPU puis essais sur le premier), `vktest --all`, `vktest --gpu N` : pour voir ce qu'un programme
verra.

## Pièges

- **La NVIDIA montre ses images par une copie** (depuis le 07/12/2026, vkkitnv 1.0.2) : NVK a la WSI de Korin
  (`VK_KHR_surface`, `VK_KHR_swapchain`) ; à chaque `vkQueuePresentKHR`, la NVIDIA copie l'image dans un tampon de
  la mémoire du PC (la GART) qu'Elegant compose (avec l'Intel). Un programme à fenêtre qui préfère le GPU séparé
  (Godot) rend donc sur la NVIDIA ; `KORIN_VK_GPU=intel` pour l'Intel. Une image de 1280×800 traverse le PCIe à
  chaque image montrée (~4 Mo, ~0,3 ms).
- **Fenêtre** : une surface de `VK_EXT_headless_surface` avec `VkKorinSurfaceInfo` (fenêtre UIKit) dans son `pNext`
  (`vulkan_korin.h`) ; B8G8R8A8 ; une fenêtre redimensionnée refait sa chaîne d'échange.
- **Un programme relié à une libvkkit.a d'avant le 30/11** n'a que l'Intel (il ne donne pas au kit ce dont NVK a
  besoin) : le relier à nouveau.
- **Sous QEMU, pas de GPU** : `KORIN_VK_DRY=1` (anv à blanc : un TGL décrit, rien n'est exécuté), `NVK_KORIN_DRY=1`
  (le TU117 à blanc), ou `nvgpufake /bin/PROGRAMME` (un faux service nvgpu qui exécute les copies, pas les shaders).
  La découverte d'anv à blanc prend ~30 s sans KVM.
- Les exécutables doivent être dans `/bin` (ou `/apps/<nom>.app`), pas dans `/home` (règle d'exécution).
