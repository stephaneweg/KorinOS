# Banc d'essai du pilote NVIDIA (nvgpu), hors matériel

Les bancs écrits pendant les étapes 2a à 4 de docs/etude/NVIDIA-T1200.md : `nvgpu.c` (et ses `.h`) compilé pour l'hôte
contre un faux GPU, avec le vrai VBIOS du ZBook et les vrais micrologiciels.

- `harness.c` : `nvgpu frts` (étape 2a) contre une fausse BAR0.
- `gsp_harness.c` (+ `inc2/`, `gsp_structs.h`) : `nvgpu gsp` (étape 2b), faux GSP-RM et faux SEC2.
- `copy_harness.c` (+ `fake_gpu.h`) : `nvgpu copy` (étape 3), faux RM, fausse MMU, faux hôte et moteur de copie.
- `svc_harness.c` (+ `fake_gpu2.h`, `fake_kern.h`) : le service et `nvgpu test` (étape 4), plusieurs canaux, contexte
  doré, pannes simulées.
- `ref/check*.c` : les tailles et décalages des structures de RM, compilés contre les en-têtes de nouveau.
- `run_copy_tests.sh`, `run_svc_tests.sh` : tous les modes, avec ASan/UBSan.

À fournir (pas dans le dépôt) : le VBIOS (`/home/public/nvgpu-vbios.rom` de `nvgpu probe`), les micrologiciels
(`sh tools/nvidia/fetch-gsp.sh`, et `firmware/pc/nvidia`) rangés dans un arbre `root/lib/firmware/nvidia/...`, et les
sources de nouveau (Linux, `drivers/gpu/drm/nouveau`) pour `ref/`. Les scripts ont été écrits dans un dossier de
travail : leurs chemins sont à adapter.
