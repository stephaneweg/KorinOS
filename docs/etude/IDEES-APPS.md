# Idées d'applications pour Korin OS : étude du marché

22/12/2026. Étude en lecture seule du dépôt et recherche web. Les noms sont provisoires.
Effort relatif de la première version utile : **M** (petit chantier), **L** (chantier moyen), **XL** (gros chantier).
« Vérifié » : lu dans le dépôt ou sur la page citée. Tout le reste est signalé comme supposé, au chapitre 5 aussi.

## 1. Ce que Korin a déjà, et les vrais trous

**Déjà couvert, donc pas proposé** (sources : `src/apps/*/app.txt`, `docs/CRAFT.md`, README publics des apps Craft) :

| Domaine | Couvert par |
|---|---|
| Montage vidéo, sous-titres importés, étalonnage | FilmCraft |
| Audio multipiste, greffons, enregistrement | SoundCraft |
| Photothèque et RAW | LightCraft ; Photos |
| Retouche, vectoriel, mise en page, effets, animation 2D | PhotoCraft, VectorCraft, DesignCraft, EffectCraft, AniCraft |
| PDF, **y compris l'OCR** | PdfCraft |
| Bureautique, notes, bases, diagrammes, mémoire | Letters, Sheet, Slides, Folio, Base, Diagram, Cortex |
| Composition, partition | Koton, Arabesque, Boîte à rythmes, FM Tracker, MuseScore |
| CAO, **fraisage, résine et filament** | Forge (la fabrication est déjà prévue dans `docs/DESIGN-CAO.md`, § 14 bis) |

**Réserve importante** : les 17 apps Craft s'ouvrent sous QEMU, mais SoundCraft et FilmCraft n'ont **pas de son**
sur Korin (`cpal` n'a pas d'hôte), aucune n'a le GPU, et peu ont été essayées au-delà de l'ouverture
(`docs/CRAFT.md`). Un hôte `cpal` sur AudioKit apporterait sans doute plus que n'importe quel nouvel éditeur audio.

**Trous constatés** : transcription et montage de la parole ; travail d'un morceau à l'instrument ; lecture et
bibliothèque de sources ; archives de papiers ; circuits imprimés ; visuels en temps réel ; écriture longue ; cartes
hors ligne ; mémorisation ; profileur et débogueur (`docs/etude/IDE-RUST.md` : ni gdb ni ptrace).

**Limites matérielles qui pèsent sur les idées** (vérifiées dans le dépôt) :
- les micros intégrés du ZBook passent par le DSP, qui n'a pas de pilote ; il faut le micro de la prise casque ou une
  carte USB (`docs/etude/SON-PC.md`). Les cartes USB sont prises en UAC1, pas UAC2 (`docs/SON.md`) ;
- je n'ai trouvé aucun pilote MIDI USB dans `src/svc` ;
- le pilote tactile du Pi traduit deux doigts en molette (`src/svc/gt911/gt911.asm`) : pas de vrai multipoint ;
- Qt est construit sans OpenGL (`docs/etude/QT.md`) ; egui dessine par le processeur (`docs/EGUI.md`).

## 2. Ce que dit le marché

- **L'abonnement et les crédits fâchent.** Descript va de 16 à 65 $ par mois et par personne, avec des heures et des
  crédits d'IA comptés ([prix](https://www.descript.com/pricing)) ; un abonné se plaint que des fonctions de base soient
  passées aux crédits ([Trustpilot](https://se.trustpilot.com/review/descript.com)). Screen Studio a retiré sa licence à
  229 $ aux nouveaux clients et a été critiqué
  ([AlternativeTo](https://alternativeto.net/news/2025/10/screen-studio-has-removed-their-non-subscription-licensing-options-for-new-customers)).
- **Le service peut disparaître avec les données.** Pocket a fermé le 8 juillet 2025, l'export s'est arrêté le
  12 novembre ([Mozilla](https://support.mozilla.org/en-US/kb/future-of-pocket), lu par un extrait de recherche).
  EAGLE n'est plus vendu ni pris en charge depuis le 7 juin 2026 ([Autodesk](https://autodesk.com/eagleannouncement)).
- **Les produits durables sont locaux et payés une fois** : DEVONthink (99, 199 ou 499 $, sans expiration, un an de
  mises à jour, [prix](https://www.devontechnologies.com/apps/devonthink/pricing)), Koala Sampler (4,99 $ en 2022,
  « amazing value », [Sound on Sound](https://www.soundonsound.com/reviews/elf-audio-koala-sampler)), Scrivener.
- **L'IA locale est devenue une brique ordinaire** : parole et séparation de sources tournent en C++ sans service.

## 3. Les onze idées

### 1. Verbatim : la parole devient un document que l'on monte
**Ce que c'est.** On dépose un entretien, une réunion, un cours ou une vidéo ; l'app l'écrit, sépare les voix et lie
chaque mot au son. Effacer une phrase coupe le son ou l'image ; on cherche ensuite dans toutes ses archives parlées.
- **Marché.** Descript a imposé le montage par le texte, mais il est en abonnement à crédits (voir § 2). MacWhisper
  montre la demande pour du local payé une fois (59 à 64 € selon des
  [comparatifs tiers](https://usevoicy.com/blog/macwhisper-pricing/)), sur Mac.
- **Angle Korin.** Tout reste sur la machine. Le texte va dans Cortex ou Folio, le montage dans FilmCraft (sous-titres
  SRT), et un agent résume ou retrouve un passage par MCP, avec le minutage.
- **Écrire ou porter.** App à écrire (C++ et UIKit), moteur à porter :
  [parakeet.cpp](https://github.com/mudler/parakeet.cpp) (MIT, C++17, sur ggml, temps par mot, voix séparées ; modèle v3
  de 25 langues, [dont le français](https://huggingface.co/nvidia/parakeet-tdt-0.6b-v3), poids CC-BY-4.0) ou
  [whisper.cpp](https://github.com/ggml-org/whisper.cpp) (MIT, « small » : environ 852 Mo de mémoire).
- **Réutilise.** `tools/llamacpp` (ggml déjà porté), `src/kits/audiokit`, `src/kits/mediakit`, `src/lib/dbkit`,
  `src/apps/cortex`.
- **Première version.** Ouvrir un WAV, MP3 ou MP4, transcrire en français, corriger, couper par le texte, exporter en
  WAV, SRT et Markdown.
- **Effort : L. Risque.** La qualité en français et la vitesse sur ce matériel ; l'enregistrement direct dépend du
  micro. MediaKit ne fait que décoder : la vidéo montée passe d'abord par FilmCraft.

### 2. Répétition : travailler un morceau à l'instrument
**Ce que c'est.** On ouvre un morceau de sa bibliothèque ; l'app isole ou coupe voix, basse, batterie et reste, trouve
tempo et accords, boucle un passage et le ralentit sans changer la hauteur. Elle garde les morceaux en cours, les
passages difficiles et les progrès.
- **Marché.** Moises domine : 4,7/5 sur environ 29 000 avis, 5,99 $ par mois en Premium et 29,99 $ en Pro
  ([App Store](https://apps.apple.com/us/app/id1515796612)). Les reproches portent sur la facturation et des fonctions
  devenues payantes ; peu d'outils réunissent séparation locale, suivi du travail et partition (supposé).
- **Angle Korin.** Accords et tempo partent dans Koton comme base d'arrangement ; la partition MuseScore défile avec
  l'enregistrement ; un agent prépare un plan de travail. Séparer une fois, puis tout est instantané.
- **Écrire ou porter.** App à écrire ; [demucs.cpp](https://github.com/sevagh/demucs.cpp) à porter (MIT, C++17 et
  Eigen, 4 ou 6 pistes). L'original [Demucs](https://github.com/facebookresearch/demucs) (MIT) est archivé et annonce
  sur processeur environ 1,5 fois la durée du morceau ; demucs.cpp dit sacrifier de la vitesse.
- **Réutilise.** `src/kits/audiokit`, `src/apps/koton` (accords, moteur), `src/apps/drums`, `tools/musescore`.
- **Première version.** Quatre pistes avec muet et solo, boucle A-B, vitesse de 50 à 100 %, métronome calé, carnet de
  travail. Accords ensuite.
- **Effort : L. Risque.** Le temps de séparation, à faire en tâche de fond. Le module piano de Demucs est annoncé
  mauvais par ses auteurs : ne pas le promettre.

### 3. Lisière : lire, annoter et retrouver ses sources
**Ce que c'est.** Une seule bibliothèque pour articles web, flux RSS, PDF et livres EPUB, avec une vraie typographie et
des surlignages communs. Chaque source garde sa référence, et l'on peut citer.
- **Marché.** Pocket est mort ; Readwise Reader coûte 7,99 $ par mois seul, payé à l'année
  ([prix](https://readwise.io/pricing/reader)). [Zotero](https://github.com/zotero/zotero) est solide mais repose sur
  Gecko ([AGPL-3](https://raw.githubusercontent.com/zotero/zotero/main/COPYING)) et vise la recherche plus que la lecture.
- **Angle Korin.** Bouton « Garder » dans Jet, surlignages en Markdown dans Cortex, citations dans Letters, lecture au
  doigt sur le Pi. Un agent interroge **sa** bibliothèque et cite la page.
- **Écrire ou porter.** Écrire. Le port de Zotero est exclu (Gecko). Lecture d'import BibTeX et RIS.
- **Réutilise.** `src/apps/pdf` et `tools/pdf` (MuPDF, AGPL : l'app en hérite si elle le lie), `src/kits/documentkit`
  (XML pour RSS et EPUB), `src/kits/archivekit`, `src/lib/dbkit`, `tools/webkit` (Jet).
- **Première version.** Garder une page nettoyée hors ligne, RSS, EPUB et PDF, surligner, chercher, envoyer à Cortex.
- **Effort : L, sans moteur lourd. Risque.** L'extraction propre des articles et les sites à connexion ; à limiter
  par la capture faite dans Jet, sur la page déjà ouverte.

### 4. Loupe : voir ce que fait un programme
**Ce que c'est.** Un profileur visuel : frise des threads, appels système, attentes, mémoire et images à l'échelle de la
microseconde, puis un débogueur dans la même app.
- **Marché.** [Tracy](https://github.com/wolfpld/tracy) est la référence libre
  ([BSD 3 clauses](https://raw.githubusercontent.com/wolfpld/tracy/master/LICENSE)) et vit : 0.15.1 du 18/12/2026, avec
  assistant par modèle de langage ([nouveautés](https://raw.githubusercontent.com/wolfpld/tracy/master/NEWS)). Le
  [RAD Debugger](https://github.com/EpicGamesExt/raddebugger) (MIT, C) est en alpha et dit son Linux « very early ».
- **Angle Korin.** Un micronoyau est un très bon sujet : chaque requête traverse app, kit, service et pilote. Loupe
  suivrait un clic jusqu'au disque. Par MCP, un agent lit la trace et propose la correction dans KorinStudio.
- **Écrire ou porter.** Porter Tracy (client puis interface) ; ajouter au noyau les événements de changement de
  contexte. Le débogueur, plus tard, demande une interface noyau équivalente à ptrace.
- **Réutilise.** `src/kits/glkit`, `src/sys/mcp`, `src/apps/korinstudio`, `sysstat` et les compteurs du noyau.
- **Première version.** Tracer une app instrumentée et l'ordonnanceur, ouvrir la trace, aussi à distance depuis le Pi.
- **Effort : L ; XL avec le débogueur. Risque.** Toucher au noyau et mesurer sans fausser la mesure. Complète le
  journal du noyau déjà prévu, ne le remplace pas.

### 5. Cuivre : du schéma au circuit gravé
**Ce que c'est.** Un éditeur de schémas et de circuits imprimés, avec contrôles et vue 3D, qui va jusqu'à la carte
fabriquée ou fraisée à la maison.
- **Marché.** EAGLE est arrêté et pousse vers l'abonnement Fusion ; KiCad est puissant mais lourd à porter (wxWidgets,
  absent de Korin). [LibrePCB 2](https://librepcb.org/blog/2026-01-28_release_2.0.0/) (janvier 2026) a refait son
  interface en une seule fenêtre ; [2.1.1](https://librepcb.org/blog/2026-06-12_release_2.1.1/) date de juin.
- **Angle Korin.** Vérifié : Forge prévoit le G-code GRBL pour une Two Trees TTC 6040. La carte peut donc être
  détourée et percée par la même chaîne, son boîtier dessiné dans Forge autour du STEP, et essayée avec GPIO Lab.
- **Écrire ou porter.** Porter [LibrePCB](https://github.com/LibrePCB/LibrePCB) : GPL-3, C++20, Qt ≥ 6.2, Rust ≥ 1.95,
  OpenCASCADE facultatif, plus Slint.
- **Réutilise.** `tools/qt`, `tools/cao`, `tools/rust`, `src/apps/forge`, `src/apps/gpiolab`.
- **Première version.** LibrePCB s'ouvre, dessine et exporte les Gerber, sans vue 3D ; puis export d'isolation GRBL.
- **Effort : L à XL. Risque.** Le trio Qt, Slint et OpenGL : Qt est ici sans OpenGL. À éprouver par une fenêtre Slint
  avant tout le reste.

### 6. Prisme : l'atelier de visuels en temps réel
**Ce que c'est.** Des nœuds que l'on relie (son, MIDI, image, formes 3D, shaders, temps) pour faire une image vivante
qui réagit à la musique. Spectacle, clip, installation ou fond d'écran animé.
- **Marché.** TouchDesigner est la référence propriétaire. [TiXL](https://github.com/tixl3d/tixl) est la relève libre
  (MIT), marquée DirectX 11 : mauvaise candidate au portage. Elle prouve l'intérêt, pas la solution.
- **Angle Korin.** Koton pilote les images note par note et non par simple analyse du son ; Arabesque et Fractales
  deviennent des sources ; un agent écrit un nœud ou un shader et le voit aussitôt.
- **Écrire ou porter.** Écrire en C++, shaders GLSL ES 3.0, donc le même graphe sur PC et Pi.
- **Réutilise.** `src/kits/glkit`, `src/lib/diagram` (liens et canevas), `src/apps/arabesque`, `src/apps/mandelbrot`,
  `src/apps/koton`.
- **Première version.** Vingt-cinq nœuds, aperçu sur chaque nœud, entrée audio et MIDI, plein écran, cinq exemples
  beaux d'emblée. Export d'images, vidéo plus tard.
- **Effort : L. Risque.** Un outil vide n'inspire personne : les exemples comptent autant que le moteur.

### 7. Manuscrit : l'atelier des textes longs
**Ce que c'est.** Roman, scénario, mémoire ou manuel : scènes en fiches, plan, personnages, recherches, versions et
objectifs, puis un livre composé proprement.
- **Marché.** [Scrivener](https://www.literatureandlatte.com/scrivener/overview) reste la référence (achat unique,
  59,99 $ selon un [test tiers](https://elephas.app/blog/scrivener-review.md)), jugé daté et sans synchronisation propre.
  [Novelcrafter](https://www.novelcrafter.com/pricing) coûte de 4 à 20 $ par mois, clé d'IA à fournir.
- **Angle Korin.** Fichiers Markdown sous git, personnages reliés à Cortex, chronologie dans Diagram. L'agent sert de
  **relecteur de cohérence** (« elle avait les yeux verts au chapitre 3 »), il n'écrit pas à la place de l'auteur.
- **Écrire ou porter.** App à écrire en Rust et egui ou en UIKit ; composition par
  [Typst](https://github.com/typst/typst) (Apache-2.0, Rust). [novelWriter](https://github.com/vkbo/novelWriter) (GPL-3,
  PyQt6) sert d'inspiration, pas de base.
- **Réutilise.** `src/apps/cortex` (édition Markdown), `tools/rust`, `src/kits/printerkit`, `src/lib/egui-korin`.
- **Première version.** Classeur, fiches, plan, mode sans distraction, instantanés, PDF et EPUB.
- **Effort : M à L. Risque.** Recouvrir Letters et WordCraft : l'app doit être celle du **projet**, pas de la page.

### 8. Classeur : les papiers de la maison
**Ce que c'est.** Factures, contrats, garanties et courriers sont lus, datés, classés et retrouvés en une phrase. Les
échéances et montants deviennent des actions.
- **Marché.** [paperless-ngx](https://github.com/paperless-ngx/paperless-ngx) (GPL-3) est très apprécié mais c'est un
  serveur web, installé de préférence par Docker Compose. DEVONthink est réservé au Mac ; l'OCR demande l'édition Pro à 199 $.
- **Angle Korin.** Mail apporte les factures, Budget reçoit une dépense **proposée**, Calendrier l'échéance ou la fin de
  garantie. Modèle local possible, rien ne sort par défaut.
- **Écrire ou porter.** Écrire ; reprendre l'OCR déjà présent dans PdfCraft plutôt qu'un nouveau moteur.
- **Réutilise.** PdfCraft, `src/lib/dbkit`, `src/apps/budget`, `src/apps/mail`, `src/apps/calendar`, `src/svc/taskd`,
  `src/lib/acp`.
- **Première version.** Dossier surveillé, OCR, recherche plein texte, type, date, correspondant, montant à confirmer.
- **Effort : M à L. Risque.** Une date ou un montant mal lu : toujours montrer la source et demander l'accord. Je n'ai
  pas trouvé de pilote de numériseur : on part de PDF et de photos.

### 9. Atlas : les cartes hors ligne et ses voyages
**Ce que c'est.** Une vraie carte du monde locale, avec recherche, itinéraires, relief et sentiers. On y prépare une
sortie, on y range ses traces et ses photos.
- **Marché.** [CoMaps](https://codeberg.org/comaps/comaps) (Apache-2.0, C++), issu d'Organic Maps, est très actif et
  existe sous Linux par Flathub depuis fin janvier 2026 ([wiki OSM](https://wiki.openstreetmap.org/wiki/CoMaps)). Il est
  pensé d'abord pour le téléphone ; la préparation sur grand écran reste à inventer (supposé).
- **Angle Korin.** Photos sur la carte, étapes dans Calendrier, dossier de voyage dans Folio, carte sans réseau sur le Pi.
- **Écrire ou porter.** Porter le moteur C++ de CoMaps et écrire l'interface en UIKit.
- **Réutilise.** `src/kits/glkit`, `src/kits/netkit`, `src/apps/photos`, `src/apps/calendar`.
- **Première version.** Une région téléchargée, recherche, itinéraire à pied ou à vélo, import et export GPX.
- **Effort : XL. Risque.** Grande base de code ; son bureau semble en Qt avec OpenGL, à remplacer. La distribution des
  cartes a ses propres règles, à lire avant de brancher les serveurs du projet.

### 10. Bac à physique : dessiner une machine et la voir vivre
**Ce que c'est.** On dessine roues, ressorts, engrenages, moteurs et cordes ; tout s'anime aussitôt. On mesure, on trace
des courbes, on programme les pièces.
- **Marché.** [Algodoo](https://en.wikipedia.org/wiki/Algodoo) garde plus de 200 000 scènes partagées et sert en classe ;
  la dernière version, 2.2.4, date de juillet 2025. Pas de version Linux.
- **Angle Korin.** Les scènes se programment en BASIC, dans la lignée de Turtle Quest ; un profil de Forge s'importe ;
  un agent construit une expérience par MCP. Un doigt suffit sur le Pi.
- **Écrire ou porter.** Écrire sur [Box2D](https://github.com/erincatto/box2d) (MIT, C17, SSE2, AVX2 et Neon,
  enregistrement et relecture).
- **Réutilise.** `src/lib/basic`, `src/kits/gpukit`, `src/apps/turtle`, `src/apps/forge`.
- **Première version.** Formes, liaisons, moteurs, ressorts, tracé de courbes, vingt expériences. Les fluides plus tard.
- **Effort : M. Risque.** Rester un jouet d'une soirée : mesures, programmation et défis doivent venir tôt.

### 11. Mémo : apprendre pour de bon
**Ce que c'est.** Répétition espacée où les cartes naissent de ce qu'on lit : passage de livre, note, partition ou schéma.
Cinq minutes par jour, sur le Pi ou le PC.
- **Marché.** Anki est la référence ; en février 2026 son auteur a annoncé une passation progressive à AnkiHub, qui
  promet un cœur libre et une app plus accessible ([annonce](https://forums.ankiweb.net/t/ankis-growing-up/68610)).
- **Angle Korin.** Chaque carte garde un lien vers sa source dans Folio, Cortex ou Lisière ; oreille musicale par
  AudioKit (intervalles, accords) ; l'agent propose, l'utilisateur accepte.
- **Écrire ou porter.** App à écrire, planificateur [fsrs-rs](https://github.com/open-spaced-repetition/fsrs-rs)
  (BSD 3 clauses, Rust, liaison C) ; import des paquets `.apkg`.
- **Réutilise.** `src/lib/dbkit`, `src/apps/folio`, `src/apps/cortex`, `src/kits/audiokit`.
- **Première version.** Import `.apkg`, révision au doigt, cartes texte, image et son, création depuis Folio.
- **Effort : M. Risque.** Des cartes générées en masse et médiocres ; la synchronisation entre Pi et PC est à concevoir.

## 4. Classement

| Rang | Idée | Effort | Pourquoi ce rang |
|---|---|---|---|
| **1** | **Verbatim** | L | Forte demande, cloud cher, moteurs libres mûrs, et ggml déjà porté |
| **2** | **Répétition** | L | Prolonge Koton et MuseScore ; ne dépend d'aucun micro ni d'un GPU |
| **3** | **Lisière** | L | Usage de tous les jours, peu de risque technique, nourrit Cortex |
| 4 | Loupe | L à XL | Accélère toutes les autres apps, mais touche au noyau |
| 5 | Cuivre | L à XL | Chaîne unique avec Forge et la fraiseuse ; socle graphique incertain |
| 6 | Prisme | L | L'idée la plus créative ; réussite affaire de goût autant que de code |
| 7 | Manuscrit | M à L | Très bon si l'utilisateur écrit long |
| 8 | Classeur | M à L | Utile, moins enthousiasmant ; OCR à valider d'abord |
| 9 | Bac à physique | M | Le meilleur rapport plaisir et effort |
| 10 | Mémo | M | Simple et solide ; suppose l'envie d'apprendre chaque jour |
| 11 | Atlas | XL | Séduisant, mais coûteux |

**Mes trois préférées.** Verbatim ouvre à Korin une matière qu'aucune de ses apps ne traite, la parole. Répétition donne
une suite naturelle aux apps de musique, les plus personnelles du système. Lisière est celle qu'on ouvrirait chaque jour.
Les deux premières demandent d'intégrer de l'inférence hors des modèles de langage : la seconde profitera de l'expérience
de la première, même si les moteurs diffèrent (ggml d'un côté, Eigen de l'autre).

**Premier essai conseillé, avant toute interface** : compiler parakeet.cpp et demucs.cpp pour Korin, puis mesurer sur le
ZBook dix minutes de français et une chanson. Ces deux nombres confirment ou renversent les rangs 1 et 2.

## 5. Vérifié et supposé

**Vérifié** : l'inventaire et les chemins cités ; les limites de son, de tactile, de Qt et d'egui dans la documentation du
dépôt ; les licences, sauf mention contraire, sur la page du projet ; les prix de Descript, Readwise, Moises,
DEVONthink et Novelcrafter sur la page de l'éditeur ou l'App Store.

**Vérifié indirectement** : les prix de MacWhisper et de Scrivener (sites tiers), les dates de Pocket et la fin d'EAGLE
(extraits des pages officielles dans la recherche), l'historique d'Algodoo (Wikipédia).

**Supposé ou non vérifié** :
- aucun des projets à porter n'a été compilé pour Korin ; tous les efforts sont des estimations ;
- vitesse et mémoire réelles de la transcription et de la séparation sur le ZBook et le Pi ; Vulkan sur la T1200 aussi ;
- la qualité de Parakeet en français ; un reconditionnement tiers porte une licence non commerciale, donc prendre les
  poids chez NVIDIA ou une source en CC-BY-4.0 ;
- le degré exact de dépendance de LibrePCB et de CoMaps à OpenGL de bureau ; le fonctionnement de Slint sur Korin ;
- les goûts de l'utilisateur : joue-t-il d'un instrument, écrit-il de longs textes, fait-il de l'électronique ?
- je n'ai pas trouvé de chiffres de ventes ; « demande forte » s'appuie sur les avis, les prix et l'activité.

## 6. Idées écartées

- **Table de pads tactile** (type Koala Sampler) : le Pi n'a pas de vrai multipoint ; et
  [LoopCraft](https://github.com/storytold/loopcraft) couvre motifs et boucles. L'ajouter à la suite Craft serait un gain rapide.
- **Trancheur 3D** : déjà prévu dans la fabrication de Forge.
- **Station audio, montage vidéo, RAW** : SoundCraft, FilmCraft et LightCraft ; mieux vaut finir leur son et leur GPU.
- **Enregistreur d'écran à la Screen Studio** : bon marché, mais encodage vidéo et capture continue à créer ; à revoir après.
- **Planificateur de journée** (Sunsama, Akiflow) : à faire comme une vue du Calendrier, pas comme une app.
- **Carnet de données** (marimo, DuckDB) : recouvre Base, Sheet et KorinStudio pour un usage personnel.
- **Atelier d'images par IA** : 4 Go de mémoire vidéo, trop juste pour être agréable.
- **Port de KiCad** : wxWidgets n'existe pas dans Korin ; LibrePCB est plus proche.
- **Port de Zotero** : bâti sur Gecko.
- **Port de TiXL** : bâti autour de DirectX 11.
- **Finances personnelles** : Budget existe, et ledger a été écarté par l'utilisateur.
