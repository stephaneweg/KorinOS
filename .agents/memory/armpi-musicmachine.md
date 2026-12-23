---
name: armpi-musicmachine
description: "MusicMachine (musique en images, MIDI/FMS/KSON) : état, publication, essais, ce qui reste ; Manuscrit ensuite"
metadata:
  node_type: memory
  type: project
  modified: 2026-12-23T01:50:00.000Z
---

**MusicMachine** (`src/apps/musicmachine`, nom choisi par l'utilisateur le 22/12) : un point par voix, la vue « Fils »,
son synchronisé. Étude et étapes : `docs/DESIGN-POINTS-ET-VOIX.md`. Étapes 1 et 2 faites. Vues Perles et Ronde faites le 23/12 (après la 1.0). Restent : panneau des voix, palettes, plein écran (3) ; `mp4enc` (4) ; export MP4 (5) ; hôte des greffons de Koton
(neons.kson et rituel.kson ont des pistes ni montrées ni jouées, l'app le dit).

- L'image est une fonction pure du temps (`scene.cpp`), pour que l'export reprenne la même.
- Pas de clé `opens` dans `app.txt` : elle prendrait .mid, .fms et .kson à Media Player et Koton.
- 1.1.0 publiée le 23/12/2026 (PC et Pi) : vues Fils, Perles et Ronde. Reste : export MP4, voix, palettes, plein écran.
- Banc sur Linux : `tools/musicmachine/check.sh`.
- QEMU : le synthé de Koton décroche sans SoundFont aussi bien dans Koton que dans MusicMachine (émulateur, pas l'app).
  Sous QEMU raspi4b la carte SD se lit à 0,28 Mo/s : la SoundFont de 31 Mo prend des minutes, « Chargement du son... »
  n'est pas un blocage. Mettre la SoundFont dans l'image du PC pour juger du son.
- Pas encore essayée sur une vraie machine (à la date de cette note).

**Suite demandée par l'utilisateur (23/12)** : Manuscrit (rédaction de roman, import de .md), maquettes à valider dans
`docs/maquettes/manuscrit/maquettes.html` ; pas de code avant sa validation.
