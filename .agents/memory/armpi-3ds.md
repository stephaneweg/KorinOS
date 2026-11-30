---
name: armpi-3ds
description: "n3dsemu : coeur 3DS d'Onyx sur EmuKit, ARM11 recompile ici, PICA200 sur Mesa ; dans main, deploye sur le Pi (3/11), titre de Zelda a 36 images/s sur le GPU, app en fenetre pas encore lancee"
metadata:
  node_type: memory
  type: project
  originSessionId: 69ca27f9-8ea5-4b8f-873e-170734524b97
  modified: 2026-11-02T22:02:48.106Z
---

Dans main depuis le 3/11/2026 (6529bf5), rien de pousse. Doc : docs/EMULATEURS.md, section 3DS. `src/apps/n3dsemu` : coeur C++ d'Onyx, `n3ds_arm.cpp` + `n3ds_jit.cpp` (ARM11, tick compte avant l'instruction), `n3ds_gl.cpp` + `n3ds_glsl.cpp` (GLSL par configuration), `n3ds_kern.S`. EmuKit a gagne `emu_rom_by_path` (ROM de plusieurs Go lue a la demande).

Prouve : Zelda ALBW et Mario 3D Land, 600 images, identiques a Dynarmic pas a pas, interprete et recompilateur. Rendu GL contre logiciel par llvmpipe (dump + `n3ds_replay`). Sur le Pi par le banc `run_n3ds` sans fenetre : GPU sans erreur, titre de Zelda 26 a 33 ms par image. Un vrai niveau n'est pas mesure.

**Why:** l'utilisateur a demande fusion et deploiement ; ne rien ecrire sur SD1: pendant les essais (`--nosave`). L'app deployee (SD0:/apps/n3dsemu.app, emukit.so, gamelib) attend un redemarrage du Pi : le noyau garde un UIKit ancien, `kit absent ou trop ancien : uikit`, nesemu pareil.

**How to apply:** banc dans WSL : `tools/emu/build_n3ds_bench.sh`, `check_n3ds.sh`, N3DS_TRACE_RANGE dans les deux pour la premiere instruction qui differe. Les ROM : `C:\Temp\ARMPI\SD1\Roms` (pas C:\Temp\Roms), Ocarina 3D chiffree. Piege : Dynarmic laisse la FPCR de l'invite dans les SVC. GLSL : un tableau `u[021]` est octal. Voir [[armpi-mesa]], [[armpi-emulateurs]].

**PC (29/11/2026, dans main ; paquet PC n3dsemu 1.0.3 publie, 169a9ef ; le paquet du Pi n est pas republie)** : n3dsemu construit par tools/pc/apps.sh (GlKit), docs/EMULATEURS.md « Sur le PC ». FpEnv de n3ds_arm.cpp : A64 ou SSE (semantique A64 refaite : NaN, saturation, IDC, UFC sans IXC sous FTZ) ; n3ds_jit_front.h = decodage commun ; n3ds_jit_x64.cpp (registres de l'invite en memoire, drapeaux dans r15d format LAHF/SETO) ; n3ds_kern.S et n3ds_shjit.cpp : AArch64 seulement. Banc tools/emu/fuzz_n3ds.py (arm-none-eabi-gcc, run_n3ds natif ou qemu-aarch64) : interp x86 = interp Pi (bits cumulatifs compris), JIT x86 = interp. Il a trouve un defaut du JIT du Pi (vivacite des drapeaux apres un B conditionnel qui sort du bloc), corrige dans n3ds_jit_front.h : **le binaire du Pi change, pas reessaye sur le vrai Pi**. Piege : sans -ffp-contract=off, le rendu logiciel du Pi fait des FMA (images differentes du PC, normal). Pas de ROM 3DS dans le cloud : aucun jeu essaye sur le PC.

**30/11 (PC)** : saccades de l'utilisateur sur le ZBook (intro de Zelda, la camera bouge) et pixels sur la diagonale au debut. Fait : compilation GL sur un thread a contexte partage (n3ds_gl.cpp, N3DS_GL_SYNC=1 pour l'ancien budget), freres reduits gardes par leur texte, -mssse3 (PSHUFB, interprete des vertex shaders 3,8x), decoupage par le sommet garde, aretes du rendu logiciel en entiers. Ni la ROM (Google Drive sert 0 octet a ce cloud, deux liens essayes) ni iris : pas reproduit ici, a confirmer par l'utilisateur. Piege : un programme d'essai qui relit la VRAM ne voit pas l'image GL (elle reste chez l'hote jusqu'au transfert d'ecran) : comparer des captures.
**30/11 suite** : ROM de l'utilisateur recue (lien Drive 1jkL5..., zip d'un .3ds Zelda ALBW EU ; ~/roms3ds, jamais au depot ; les deux premiers liens servaient 0 octet). Banc hote GL : n3ds_gl.cpp -DN3DS_EGL + run_n3ds -DN3DS_PI, lie a -lEGL (llvmpipe). Couture confirmee reglee par l'utilisateur (1.0.4) ; saccades restantes : aides (n3ds_pool.cpp), threads de compilation multiples, N3DS_SLOW dans l'app pour mesurer sur iris. llvmpipe ne represente pas iris (il rend et compile dans les appels).
**30/11, cause trouvee** : les saccades venaient du cache de shaders de Mesa (mode base de donnees de korin-pc.patch, flock + fflush a chaque shader, ecritures lentes de Korin) : l'utilisateur n'a plus de saccades avec MESA_SHADER_CACHE_DISABLE=1. n3dsemu le coupe (N3DS_GL_CACHE=1 pour le garder). iris ne partage pas ses shaders entre contextes : N3DS_GL_MODE parallel par defaut (KHR_parallel_shader_compile). Mesure du compilateur d'iris sans GPU : ~/hostiris (Mesa hote, -Dtools=drm-shim,intel), LD_PRELOAD=libintel_noop_drm_shim.so INTEL_STUB_GPU_PLATFORM=tgl. A reprendre pour tout Korin PC (autres apps GL).
