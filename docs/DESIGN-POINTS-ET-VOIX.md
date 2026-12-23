# MusicMachine : la musique en images (« Points et voix »)

Étude du 23/12/2026 ; l'app est `src/apps/musicmachine` (étapes 1 et 2 du §5). L'essai est une page web :
`docs/maquettes/points-et-voix/index.html` (à ouvrir dans un navigateur).

## 1. Ce que l'utilisateur a décidé

* Des points suivent les voix d'un morceau : ils avancent et pulsent en rythme, leur hauteur suit les notes. L'essai plaît.
* L'app ouvre **MIDI** (`.mid`), **FM Song** (`.fms`, FM Tracker) et **Koton Studio** (`.kson`).
* Elle **exporte en MP4**, l'image et le son ensemble.
* Elle s'appelle **MusicMachine**.

Cette app prend la place de « Prisme » en tête des nouvelles apps ; les nœuds à relier attendront.

## 2. L'écran

* L'image prend toute la fenêtre ; dessous : Lecture, la vue, la position, Ouvrir, Exporter. Plein écran avec F11.
* Trois vues : **Fils** (chaque voix laisse sa trace), **Perles** (une barre par note), **Ronde** (le temps tourne).
* Un volet des voix : nom, couleur, visible ou non. La batterie n'a pas de hauteur : trois lignes de points
  discrètes en bas (grosse caisse, caisses, cymbales), ou un battement au centre de la Ronde.
* Une piste qui joue des accords devient un à quatre fils de la même couleur : chaque note va au fil libre le plus
  proche en hauteur. L'essai le fait déjà.
* Palettes de couleurs propres à l'image, à côté des jetons du thème qui servent aux contrôles.

## 3. Les trois formats

Un seul modèle en mémoire : des voix (nom, batterie ou non), des notes (début, durée, hauteur, force), des temps.

| Format | Les notes | Le son | À écrire |
|---|---|---|---|
| `.mid` | lecteur propre à l'app (`src/apps/musicmachine/song.cpp`) : celui de Media Player (`midi.h`) mélange les pistes, il les faut séparées | `ak_dec` (synthé d'AudioKit) | fait |
| `.fms` | `fms_parse` de `src/apps/fmtracker/fms.h` : 8 canaux, une note à la fois, une ligne dure vitesse / 20 s | `ak_dec` | la conversion ; `fms.h` passe en partage |
| `.kson` | le moteur de Koton : `loadProject` puis `compileSong` | le moteur de Koton (`engine.cpp`) | le moteur partagé entre les deux apps |

Un `.kson` ne contient pas que des notes : accords, cadences et rythmes sont calculés. Il faut donc le moteur de
Koton, pas une simple lecture du JSON. Vérifié : ce moteur, compilé sous Linux, rend les notes des cinq démos
(`kson2json.cpp`, à côté de la page). Limites : les blocs des générateurs en greffon demandent leur process, comme
dans Koton ; sans eux, l'app doit dire quelles pistes manquent.

## 4. L'export MP4

L'export ne filme pas l'écran. Il calcule chaque image à son instant exact, et le son à part : pas d'image perdue,
même si la machine est lente. Cela demande un dessin qui ne dépend que de l'instant `t` (l'essai est fait ainsi).

* Choix : 1080p ou 720p, 30 ou 60 images/s, paysage 16:9, carré ou vertical 9:16 ; une barre d'avancement, Annuler.
* **Ce qui manque** : Korin lit la vidéo mais n'en encode pas. Le FFmpeg de MediaKit (`tools/mediakit/ffmpeg.sh`) est
  construit avec des décodeurs seulement, sans H.264 ni AAC en sortie, ni écriture du MP4. AudioKit encode WAV, MP3, Opus.
* **Proposition** : un programme à part, `/bin/mp4enc`, qui reçoit les images et le son par des tubes et écrit le
  fichier. Vidéo H.264 par **x264**, son AAC et conteneur MP4 par FFmpeg.
* x264 est sous GPL-2 : il reste hors de MediaKit, qui est construit en LGPL, d'où le programme à part. L'autre choix
  est OpenH264 (BSD), plus simple côté licence mais moins bon à débit égal. À confirmer en étape 4, avec un essai de
  chaque et la question des brevets H.264 si le paquet est publié.
* `mp4enc` servira ailleurs : enregistrer l'écran, monter une vidéo.
* Les durées d'export ne sont pas mesurées. Le Pi sera nettement plus lent que le PC : 720p par défaut chez lui.

## 5. Étapes

1. **Le modèle et les lecteurs** (fait le 23/12) : MIDI, FMS, KSON en notes ; banc sous Linux sur les démos de Koton et les
   59 morceaux de FM Tracker.
2. **L'app** (faite le 23/12, essayée sous QEMU, paquet `musicmachine`) : fenêtre, vue Fils, son synchronisé sur la position jouée (`ak_position`), déplacement.
3. **Perles, Ronde** (faites le 23/12, Ctrl+1 à 3) ; restent le volet des voix, les palettes, le plein écran (F11 est pris
   par Elegant).
4. **`mp4enc`** : construction pour le PC puis le Pi, essai comparé x264 / OpenH264.
5. **Exporter** : dialogue, formats d'image, avancement ; fichier relu dans Media Player et sur un autre appareil.
6. Plus tard : « Voir en images » dans Koton, FM Tracker et Arabesque ; un MP3 ou un micro (rythme et graves/aigus
   seulement, pas les voix) ; ses propres styles, puis les nœuds de Prisme.

## 6. L'essai

La page lit de vrais fichiers : trois démos de Koton (notes sorties de son moteur) et `AUCLAIR.FMS`. « Ouvrir un
fichier » prend `.mid` et `.fms` ; pas `.kson`, dont le moteur n'est pas dans la page. Son son est un synthé simple du
navigateur, pas celui de Korin. Pas d'export dans la page.
