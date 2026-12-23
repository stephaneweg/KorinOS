# MusicMachine

La musique en images : un point suit chaque voix d'un morceau, avance et pulse en rythme, et sa hauteur suit les notes.
Étude et étapes : [docs/DESIGN-POINTS-ET-VOIX.md](../../../docs/DESIGN-POINTS-ET-VOIX.md).

| Source | Ce qu'il fait |
|---|---|
| `song.*` | les lecteurs MIDI, FM Song (`fms.h` de FM Tracker) et Koton ; le modèle (voix, notes, fils, temps) |
| `scene.*` | l'image à un instant donné, au processeur ; ni UIKit ni horloge : l'export prendra la même |
| `sound.*` | le son (décodeur d'AudioKit, ou moteur de Koton) et l'horloge que suit l'image |
| `koton_*.cpp` | le moteur de Koton (`src/apps/koton/engine`), compilé tel quel |
| `main.cpp` | la fenêtre |
| `data/canon.mid` | l'exemple, le canon de Pachelbel abrégé : `tools/musicmachine/make_canon.py` |

Construire : `sh tools/pc/apps.sh musicmachine` (PC), `sh tools/office/build.sh musicmachine` (Pi).
Banc sur le PC (lecteurs et dessin, sous AddressSanitizer) : `sh tools/musicmachine/check.sh`.

**Limites** : les pistes de Koton calculées par un greffon générateur ne sont ni montrées ni jouées, et une piste dont
l'instrument ou l'effet est un greffon sonne sans lui (ils demandent leur process, `src/apps/koton/plug`). Quatre fils au
plus par voix : dans un accord plus large, les notes de trop gardent leur point, sans trace.
