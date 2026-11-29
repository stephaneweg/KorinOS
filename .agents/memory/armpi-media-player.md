---
name: armpi-media-player
description: "Port du Media Player d'Onyx dans src/apps/media (media.app, à côté de mediaplayer en asm) ; essayé sous QEMU, jamais sur le Pi (31/10/2026)"
metadata:
  node_type: memory
  type: project
  originSessionId: 4c90101c-1819-4503-89c8-c0534b79742a
  modified: 2026-10-31T21:00:19.554Z
---

Le Media Player d'Onyx est porté sans pont dans `src/apps/media` (`SD0:/apps/media.app`, nom d'origine d'Onyx, fusionné dans `main` le 31/10/2026, commit 882d030). Le lecteur en assembleur `mediaplayer` reste : selfhost.

**Why:** docs/MEDIAKIT.md prévoyait les deux applications (29/10) ; `media` suit [[armpi-noms-apps-onyx]] et [[armpi-ports-sans-pont]].

**How to apply:** les limites durables sont dans `src/apps/media/README.md` : contrôles vidéo autour de la surface (Elegant la compose par-dessus le contenu), mini-lecteur sans déplacement de fenêtre. Mesure sur le Pi : `SD0:/home/media/lastvideo.txt`. Essais : `tools/office/tryimg.py` + `qemu_drive.py`, sous Git Bash les chemins de carte sont réécrits (passer par PowerShell).

**Fluidité des grosses vidéos (28/11/2026, branche claude/tender-wozniak-imtfe2, pour le PC)** : l'utilisateur trouvait un gros `.mkv` saccadé. Fait : `watch.h` en deux threads (décodeur d'avance avec sa poignée et une file de 3 à 8 images converties ; lecteur qui tient le son et copie à l'heure ; recherche : vidéo à l'image clé puis son, temps de la première image décodée) ; MediaKit : `mk_thread.c` (pthread sur futex, sans libposix), FFmpeg `--enable-pthreads` (8 threads au plus), assembleur x86 par nasm choisi à l'exécution, VP8/VP9 par FFmpeg sur le PC, libswscale pour convertir et mettre à l'échelle (PC), `mk_seek` juste dans un Matroska aux Cues pas encore lues ; `main.cpp` : la surface revient après la fin (Espace, flèches). QEMU q35 : H.264 1080p 4,1 → 61,9 images/s (`mediatest`). Kit du Pi construit et lié, **pas essayé, `prebuilt/` pas remplacé**. Pas essayé sur le ZBook. YouTube (Jet) n'en profite pas : son moteur vidéo est à part (tools/webkit/av.mk), même idée possible plus tard.
**Essais :** `tools/python/pctest.py run` sur un disque fait à la main (copie de build/pc/sysroot + `sysroot_apps.sh` + telnetd + vidéos, `mkkorindisk.py --layout zbook --korin-mb 400 --cfg`) : `prep` de pctest demande WSL.
