---
name: armpi-llamacpp-openjarvis
description: "llama.cpp construit dans Korin PC (paquet llamacpp, tools/llamacpp) et OpenJarvis natif (tools/openjarvis), 24/11/2026"
metadata:
  node_type: memory
  type: project
---

**24/11/2026** : à la demande de l'utilisateur, OpenJarvis installé sur Korin PC **sans linuxhost** (qu'il juge trop
lent). Ollama (Go, pas de Go sous Korin) remplacé par **llama-server** de llama.cpp, construit **dans Korin** (GCC,
cmake, ninja de /devtools/gcc) : `tools/llamacpp/build.sh`, paquet `llamacpp` (bin/llama-server, bin/llama-cli).
OpenJarvis : `tools/openjarvis/install.sh` (pip --user dans un PYTHONUSERBASE, remplaçants jiter et SQLite sans WAL,
patch de `jarvis gui`). Tout est décrit dans les deux README.

L'utilisateur a jugé Qwen3.5-2B trop faible (il bouclait dans Vibe) et ne veut plus de Qwen : ne pas le reproposer.
Il prévoit d'écrire un pilote pour le **NVIDIA T1200** du ZBook (10de:1fbc, TU117GLM, 4 Go) : ensuite, backend Vulkan
de llama.cpp (voie NVK), et peut-être Colibri (VRAM, RAM, NVMe) pour les modèles plus gros que la RAM.

Pièges trouvés (dans les README) : uname -m « armpi ? » trompe ggml (toolchain-korin.cmake) ; newlib sans wcwidth
hors _GNU_SOURCE ; ninja au-delà de -j3 sature une limite **globale** de descripteurs ; /tmp refuse les noms longs ;
SQLite WAL impossible (pas de mmap partagé) ; pip tue `rustc --version` (SIGKILL à 0,5 s) et cela a fait tomber
ext4fs deux fois (corrigé dans pc 2026.11.98) ; llama-server et llama-cli ne se terminent pas après SIGTERM (threads
de ggml bloqués : SIGKILL). L'app Vibe lit `~/.local/vibe`, pas `~/.vibe`.

**29/11/2026 : le `malloc` de newlib refuse tout bloc de 2 Go ou plus** (`request2size` en `int`), pour tout programme
de Korin ; le noyau n'y est pour rien (`sbrk` de 2 Go passe). Gemma 4 26B-A4B (bloc de 7,9 Go) ne chargeait pas.
Solution : `tools/llamacpp/0001-ggml-gros-blocs-par-mmap.patch` (`GGML_KORIN_BIGALLOC` = 1 Go dans
toolchain-korin.cmake : `mmap` anonyme au-delà, `munmap` à la libération), appliqué par build.sh ; vérifié dans le
cloud (git apply --check à af5c583, ggml.c compile), à essayer sous Korin. Paquet llamacpp 1.0.1 à reconstruire sous
Korin (pas dans le cloud) ; ne pas tester par des allocations géantes (40 Go a gelé le PC). Une correction dans
newlib ou libposix vaudrait pour tous mais demande de tout relier.

`pcilist` (dans le dossier de l'utilisateur, ~/projects/pcilist) : liste PCI en lecture seule par PCI_OP_COUNT/INFO de
pcid, sans refaire l'énumération (pcid -l coupe le décodage des BAR, NVMe compris).

**29/11/2026 : étude du pilote NVIDIA T1200** (docs/etude/NVIDIA-T1200.md) : GSP-RM (nouveau, TU117 pris en charge),
service `nvgpu`, NVK par un backend `nvkmd` korin, Vulkan de llama.cpp ; Gemma 4 26B-A4B en partie sur le GPU
(`--cpu-moe`), E4B presque entier ; « Colibri » (experts chauds sur le GPU) en § 8. **Décision (29/11) : la voie Vulkan** (pas CUDA par liblinux).
**29/11 soir, état** : sonde `nvgpu probe` publiée (pc 142), VBIOS du ZBook lu, FWSEC trouvé (desc v2, DMEMMAPPER) ; le HDMI est sur la NVIDIA (DCB), second écran pour plus tard. NVK + NAK compilent pour Korin (configure-nvk.sh, build-nvk.sh ; std Rust en sysroot, cible nommée par RUST_TARGET_PATH, bindgen 0.71.1, cbindgen, libelf minimale) ; backend `nvkmd_korin` à blanc (NVK_KORIN_DRY) ; `/bin/vktest --dry` RÉUSSI sous QEMU, NAK compile le shader de calcul. Piège : sous QEMU, un exécutable dans /home/public est refusé (« sh: erreur 1 ») : le mettre dans /bin de l'image d'essai. **29/11 : étape 2a RÉUSSIE sur le ZBook** (`sudo nvgpu frts`, pc 2026.11.143 : WPR2 0xffe00000..0xfff00000 posé par FWSEC ; après l'essai, éteindre le PC). **29/11 soir : étape 2b RÉUSSIE** (`sudo nvgpu gsp`, pc 2026.11.144 + paquet nvidia-gsp 1.0.0 : GSP-RM 535 démarré en 1,3 s, GET_GSP_STATIC_INFO = 2 GPC/8 TPC, arrêt propre, WPR2 levé). **29/11 nuit : étape 3 RÉUSSIE** (`sudo nvgpu copy`, pc 2026.11.145 : canal sur CE2, copie RAM->VRAM->RAM vérifiée, 12 Go/s ; code en couches rmobj.h, mmu.h, chan.h). **30/11 : étape 4 RÉUSSIE** (service : `sudo nvgpu start`/`stop`, `nvgpu test` RÉUSSI 32/32 depuis un compte : canal COPY et canal GR avec calcul/3D/M2MF ; protocole src/svc/nvgpu/nvgpu_proto.h ; banc tools/nvidia/bench ; reste à publier : la sécurité de pcid, initrd). **30/11 : étape 5 RÉUSSIE** (paquet nvktest 1.0.0 : NVK réel par le service, shader de calcul NAK exécuté et vérifié sur le T1200). Suite : VkKit à deux GPU (second kit vkkit-nv.so + vrai chargeur, cf. NVIDIA-T1200.md étape 5), puis llama.cpp GGML_VULKAN (étape 6). **Décision 30/11 : premier modèle gpt-oss-20b** (llama-server --jinja --cpu-moe), Vibe branché dessus (« Autre (compatible OpenAI) », http://127.0.0.1:8080/v1), l'utilisateur joue avec (ex. Tetris) ; puis Ministral 3 8B, Gemma 4, Granite 4.0, Devstral Small 2 (téléchargé sur sa VM). Pas de Qwen à la place du mode à blanc, VkKit à deux GPU, llama.cpp Vulkan.

**30/11 : idée d'agent de code graphique natif** (pas de Python) : `korin-agent` en C (boucle d'agent sur API compatible OpenAI, outils de code, korin-mcp branché, compétences), piloté par la façade UIKit de Vibe en ACP. L'utilisateur veut l'étude (`docs/etude/AGENT-NATIF.md`) **après avoir joué avec Vibe sur gpt-oss-20b** (étape 6). Codex CLI (Rust) étudié comme alternative en terminal, pas retenu pour l'instant.

**30/11 : VkKit à deux GPU publié** (pc 2026.11.147, vkkitnv 1.0.0, vktest 1.0.5) : sur le ZBook, `vktest --all` liste 0 NVIDIA, 1 Intel ; la NVIDIA RÉUSSIT par le chargeur (`vktest`, `vktest --gpu 0`, `KORIN_VK_GPU=nvidia`). L'Intel plante dans les nouveaux essais de synchro (sémaphore binaire pas respecté, faute dans i915_queue_exec_locked) : bug du chemin anv de Korin, en correction. NVK n'a pas de WSI : `--win` sur la NVIDIA rend -7 (VK_KHR_surface), attendu.

**30/11 soir : étape 6 faite jusqu'aux paquets (QEMU seulement)** : VkKit et NVK reconstruits sur la machine de
l'utilisateur (WSL : bindgen 0.71.1 et cbindgen dans ~/.cache/korin-rust-x86_64/cargo/bin, glslc par apt) ; la faute
d'anv corrigée (faux libdrm : un syncobj sans lot n'est plus signalé) ; llama.cpp **construit en croisé**
(`tools/llamacpp/build-cross.sh`, plus dans Korin) avec Vulkan ; `llama-run MODELE.gguf [--moe] [--chat] [--start]`
(le lanceur demandé par l'utilisateur). Publiés : pc 2026.11.148, vkkitnv 1.0.1, vktest 1.0.6, llamacpp 1.0.1 (61 Mo,
dans pkgs/). Essai QEMU : `tools/llamacpp/pctest.py prep|run` (en root dans WSL pour KVM). Reste : le ZBook
(README « Premier essai sur le ZBook » : test-backend-ops d'abord, puis gpt-oss-20b --moe et Vibe).
