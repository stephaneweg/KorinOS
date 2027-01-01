# Cortex : étude de design

Étude du 04/12/2026, pour **Cortex**, le second cerveau des agents : la mémoire personnelle de l'utilisateur et les
séances avec Claude Code ou Vibe, dans une app en Rust (egui) pour Korin OS et pour Windows. La partie technique est
[etude/SECOND-CERVEAU.md](etude/SECOND-CERVEAU.md) ; ce qui y est décidé n'est pas repris ici. **Rien n'est validé** :
les quatre questions du §9 ont leur réponse (04/12) ; les maquettes attendent la validation de l'ensemble.

**Maquettes** : https://claude.ai/artifact/SEFVaoshcCrZt6j2FA4zxG, et dans le dépôt
[maquettes/cortex/maquettes.html](maquettes/cortex/maquettes.html) (un seul fichier, sans ressource externe). Quatorze
écrans, de **a** à **n**, plus les jetons (**t**) ; 1920 × 1080 ; un sélecteur d'écran, un bouton *État* (27 états
en tout ; touche S), Givre ou Onyx Noir, *Taille réelle* ou *ajustée*, et *Zone du cadre* (les 112 px du haut à droite
que les boutons du cadre de Korin prennent). L'adresse garde l'écran (`#b-2` : écran b, état 2).

**Niveau de preuve.** HTML aux pixels réels ; couleurs par des variables CSS nommées comme les jetons d'UIKit, aux
valeurs de `uk_theme.c` (les mêmes que les maquettes de Folio) ; géométrie de Givre calme (texte 14, petit 13, ligne
30, contrôle 32). Polices DejaVu Sans et Mono ; l'app embarque Inter (UIKit la charge aussi quand elle est là) et une
chasse fixe libre. Chaque écran, dans chaque état et dans les deux thèmes, a été vérifié par un script (Playwright) :
aucune erreur de script, aucun texte coupé sans ellipse voulue, rien hors de l'écran, rien dans la zone du cadre sous
Korin, et un contraste d'au moins 4,5:1 pour tout le texte (calculé sur la couleur et le fond réels). Les icônes sont
dessinées pour l'étude. Le contenu des écrans est un exemple.

## 1. Les principes

1. **La mémoire au centre.** Cortex n'est pas un client de chat avec des notes à côté : c'est une mémoire dont les
   séances se nourrissent et qu'elles nourrissent. Le rail montre les deux, la mémoire prend la plus grande part.
2. **Voir ce que l'IA voit.** Partout où c'est utile, l'app montre la mémoire du point de vue de l'agent : le badge
   « Vu par l'IA » (ou « Privé ») sur chaque note et catégorie, le briefing reçu dans chaque séance (écran b), l'aperçu
   exact du briefing d'un projet par agent (écran d). Rien de ce qui part chez un fournisseur n'est caché.
3. **L'IA propose, l'utilisateur dispose.** Une note d'agent passe par « À relire » (écran e) ; ce qui remplace une
   note écrite par une personne y passe toujours.
4. **Des fichiers, pas une base.** Ce qu'on voit (propriétés, vues, graphe) vient de fichiers Markdown que d'autres
   outils ouvrent ; l'app ne garde rien qu'on ne retrouve dans le dossier.
5. **Le clavier partout**, avec les touches d'Obsidian quand elles ne gênent pas Korin (§6).
6. **Givre calme.** L'accent marque le choix et l'action principale ; les couleurs des agents et des domaines sont des
   pastilles, jamais des fonds.
7. **Le même design sous Korin et Windows**, le cadre suivant le système (§4).

## 2. Ce qu'on prend, et à qui

| Sujet | Obsidian | Notion | OneNote | claudecode.app | **Cortex** |
|---|---|---|---|---|---|
| Rangement | dossiers dans un coffre | pages imbriquées | carnets, sections, pages | séances par dossier | **un arbre** : Moi, Domaines (catégories sur plusieurs niveaux), Projets, Personnel ; plusieurs dossiers de mémoire vus comme un seul |
| Écrire | Markdown, aperçu en direct | blocs, commande `/` | page libre | — | **aperçu en direct** (la ligne du curseur montre son Markdown) et **commande `/`** pour insérer un bloc (écran a, état 2) |
| Propriétés | en-tête YAML, en texte | propriétés typées | indicateurs | — | **l'en-tête montré en champs** : type, domaines, projets, étiquettes, auteur, vu par l'IA (avec l'héritage), date et versions |
| Vues | liste, recherche | **tableau, galerie, tableau par colonnes**, filtres | — | — | **les trois vues de Notion** sur une catégorie ou une recherche, enregistrées dans le dossier (écran f) |
| Liens | `[[…]]`, rétroliens, **graphe** | mentions | liens de page | — | `[[…]]` avec complétion, rétroliens et liens sortants à droite, **graphe** filtré par domaine, auteur, visibilité (écran g) |
| Trouver | palette Ctrl+P, ouverture Ctrl+O | recherche | Ctrl+E | — | **Ctrl+P et Ctrl+O** d'Obsidian, sur l'index : extrait autour des mots, étiquettes par `#` (écran i) |
| Capturer | — | — | **raccourci global, petite fenêtre** | — | **capture rapide** au-dessus de tout, rangée dans À relire ou une catégorie (écran j) |
| Séance | — | — | — | **fil, composeur, cartes d'outils et de diffs, accords** | **la disposition de claudecode.app**, plus le panneau « Ce que l'agent sait » et les appels à la mémoire teintés (écran b) |

**Ce qu'on refuse.** Les extensions d'Obsidian (Cortex fait une chose), les pages en base fermée de Notion, la page
libre de OneNote (c'est Folio), un thème propre à l'app (elle suit le bureau), et une seconde fenêtre de chat à côté de
la mémoire : on passe d'un espace à l'autre d'un clic, et le panneau de droite relie les deux.

## 3. La fenêtre sous Korin

| Zone | 1920 × 1080 |
|---|---|
| Barre de menus d'Elegant | 30 px : Korin OS, **Cortex**, Fichier, Édition, Affichage, Mémoire, Séance, Fenêtre, Aide |
| Bande du haut | 40 px, FACE : rail, retour, avance ; **Travail / Mémoire** (segmenté ; Travail : l'Accueil et les séances) ; recherche de 440 px au plus (Ctrl+O) ; état de l'index et des dépôts ; « N pour toi » quand un agent attend ; À relire ; **112 px libres** à droite |
| Rail | 264 px, SUNKEN : Nouvelle séance (Ctrl+N), les séances récentes (pastille de l'agent, titre, projet, agent, quand), puis la mémoire en arbre ; au pied, les dossiers de mémoire et les réglages |
| Contenu | SURFACE ; une barre de 44 px (chemin, badge de visibilité, actions), puis la note, la séance ou la vue |
| Panneau de droite | 340 px, FACE : selon l'espace, liens, rétroliens, séances et historique d'une note ; « Ce que l'agent sait » d'une séance ; filtres du graphe ; sources d'un briefing |
| Barre d'état | 24 px : enregistrement, chemin de la note, mots |

## 4. Le cadre sous Windows **(décidé : le plus cohérent avec Windows)**

L'app dessine sa barre de titre, avec les trois boutons de Windows (46 × 32), les dispositions d'ancrage au survol
d'Agrandir, le glissement, le double-clic et Alt+Espace. Deux cas (écran n) :

- **A. La barre de titre n'a que le menu** : il y va (icône, Fichier… Aide, titre de la fenêtre au milieu), comme le
  Bloc-notes ou Visual Studio Code ; la bande de Cortex reste dessous.
- **B. La barre de titre porte autre chose** : c'est la bande de Cortex (espaces, recherche, état) qui sert de barre de
  titre, et le menu passe dans **☰**, à gauche.

Proposé : **B pour la fenêtre principale** (une seule bande, la même que sous Korin : le design est le même, et on
gagne 32 px), **A pour les fenêtres sans bande** (réglages ouverts à part, capture rapide). Question 1 de §9.

## 5. Les écrans

| Écran | Ce qu'il montre | États |
|---|---|---|
| **Accueil** (l'écran d'ouverture ; `equipe.html`, écran a) | ce qui attend l'utilisateur : accords, auxquels on répond ici, agents en panne ; ce qui tourne ; ce qui a fini hier ou aujourd'hui ; à droite, notes à relire et projets | des demandes ; tout avance ; rien |
| **a. Mémoire : une note** | l'éditeur en aperçu en direct, les propriétés en champs, liens et rétroliens, « lue dans 7 séances », historique git | édition ; commande `/` (bloc de code, bout de code de la mémoire, passage pour l'IA seulement, passage chiffré) |
| **b. Séance** | fil et composeur à la claudecode.app ; appels `memory_*` teintés ; une note jointe par `@` dans le composeur ; « Clore la séance » ; à droite : briefing reçu par parties avec ses mots, notes lues pendant la séance, proposition de l'agent | Claude Code ; demande d'accord ; Vibe avec un briefing réduit (6 000 mots, ce qui est coupé) |
| **c. Nouvelle séance** | l'agent (Claude Code, Vibe, claude-acp), le dossier, le projet reconnu par son dossier, la taille du briefing avant de démarrer | — |
| **d. Ce que l'agent saura** | le briefing exact d'un projet, par agent : parts en barre, texte, sources, ce qui n'est jamais montré, résumé trop long | Claude Code ; modèle local (briefing coupé, rien ne sort) |
| **e. À relire** | la proposition en différences, où elle irait, ce que le moteur remarque (étiquette hors vocabulaire, note qui vaudrait comme domaine) ; Accepter, Corriger, Fusionner, Promouvoir, Refuser | proposition d'un agent ; conflit d'un dépôt git (les deux versions côte à côte) |
| **f. Vues d'une catégorie** | les propriétés en colonnes, filtres et tris enregistrés | tableau ; cartes ; colonnes par type |
| **g. Graphe** | notes et liens par domaine, la note survolée, filtres | — |
| **h. Bouts de code** | par langage ; quand s'en servir, le code, Copier, **Insérer dans la séance en cours** | — |
| **i. Palette** | Ctrl+O (notes, séances, extrait) et Ctrl+P (commandes) | ouvrir ; commandes |
| **j. Capture rapide** | petite fenêtre au-dessus d'une autre app : texte, où ranger, étiquettes, pour l'IA ou non ; Ctrl+Entrée | — |
| **k. Réglages** | dossiers de mémoire (local, dépôt git, synchronisé ; état de synchronisation) ; ajouter un dépôt git ; agents (briefing, accepter sans relire, consolidation) | dossiers ; ajouter un dépôt ; agents |
| **l. Premier lancement** | où ranger la mémoire, le crochet pour les agents lancés ailleurs (expliqué en clair), l'import d'une mémoire trouvée | — |
| **m. Clore la séance** | l'agent relit la séance et propose ; on coche ce qui part dans À relire | l'agent rédige ; propositions |
| **n. Windows** | la même note sous Windows | A : menu dans la barre de titre ; B : bande de Cortex et ☰ |
| **t. Jetons** | jetons d'UIKit et couleurs calculées | — |

## 6. Les raccourcis

| Touche | Action | D'où |
|---|---|---|
| Ctrl+N | Nouvelle séance | |
| Ctrl+Alt+N | Nouvelle note | |
| Ctrl+O | Ouvrir (notes, séances, `#étiquette`) | Obsidian |
| Ctrl+P | Commandes | Obsidian |
| Ctrl+R | À relire | |
| Ctrl+E | Basculer lecture / édition | Obsidian |
| Ctrl+K | Insérer un lien `[[…]]` | |
| Ctrl+1, Ctrl+2 | Accueil (espace Travail), espace Mémoire | |
| Ctrl+\\ | Panneau de droite | |
| F5 | Synchroniser les dépôts git | |
| Win+Alt+N (Windows), raccourci global à voir avec Elegant (Korin) | Capture rapide | OneNote (Win+Alt+N) |
| Dans une séance : Entrée, Maj+Entrée, Échap, `@`, `/` | Envoyer, à la ligne, interrompre ou effacer, joindre une note, commande | claudecode.app |

## 7. Les jetons et les couleurs

Jetons d'UIKit tels quels (Givre / Onyx Noir) : FACE, SURFACE, SUNKEN, RAISED, LINE, LINE_STRONG, TEXT1 à TEXT3,
ACCENT, ACCENT_LIGHT, MENU, HOVER. Rail SUNKEN, bandes et panneau FACE, contenu SURFACE, sélection ACCENT_LIGHT.

| Couleur calculée | Givre | Noir | Règle |
|---|---|---|---|
| vu par l'IA (fond, texte) | `E4ECFB`, `1D4FB3` | `1C2F4D`, `7DB4F2` | ACCENT sur ACCENT_LIGHT ne fait que 4,4:1 en Givre : le texte prend ACCENT_DARK (6:1) |
| privé (fond, texte) | `ECEEF2`, `4C5563` | `262A31`, `B0B6C0` | |
| ajouté, retiré (fonds des différences) | `E3F3E7`, `FBE7E7` | `173021`, `3A1D20` | TEXT1 dessus |
| agents (pastilles) | Claude `C85A12`, Vibe `A87A00`, claude-acp `7448D0`, local `0B7F7A` | `F2964F`, `EBC04A`, `A88BF5`, `2FB5AC` | couleurs de sections de Folio, ≥ 3:1 sur FACE et SUNKEN |
| domaines (pastilles, graphe) | les 12 couleurs de sections de Folio | idem | une couleur par domaine, choisie à la création |
| code | mots-clés, chaînes, commentaires, nombres, registres | idem | couleurs de texte de Folio, ≥ 4,5:1 sur SUNKEN |

Sous Windows, la palette Givre et Onyx Noir est embarquée et suit le mode clair ou sombre de Windows ; sous Korin, les
jetons viennent du bureau.

## 8. Ce qu'il faut construire en egui

egui donne les contrôles de base ; Cortex construit, dans `cortex-ui` (portable) :

- l'**éditeur Markdown en aperçu en direct** (le plus gros morceau : mise en forme pendant la frappe, ligne du curseur
  en Markdown, `[[` avec complétion, commande `/`, blocs de code colorés) ;
- le **tableau des propriétés** et les **vues** (tableau triable, cartes, colonnes avec glisser-déposer) ;
- le **graphe** (placement par forces, zoom, filtres), dessiné au CPU sous Korin : à mesurer au-delà de 1 000 notes ;
- le **fil de séance** sur le modèle de claudecode.app (sans en dépendre), les **différences** côte à côte ;
- la **barre de titre de Windows** (boutons, ancrage, glissement) ;
- la **capture rapide** : une seconde fenêtre (Korin : `ui_window_ex` ; Windows : une fenêtre eframe de plus) et un
  raccourci global (Windows : `global-hotkey` ; Korin : à demander à Elegant).

## 8 bis. Lire et écrire une note : un seul éditeur-lecteur Markdown

Une note s'ouvre toujours dans **la même vue**, qui sert à lire et à écrire, comme Obsidian **(décidé)** :

- **Aperçu en direct** (par défaut) : le Markdown est mis en forme pendant la frappe ; seule la ligne du curseur
  montre ses marques (`**`, `#`, `[[`…). On lit et on écrit au même endroit.
- **Lecture** (Ctrl+E) : tout est mis en forme, rien ne bouge sous la souris ; les liens et les cases se cliquent.
  C'est le mode des notes ouvertes depuis une séance, un résultat de recherche ou « À relire ».
- **Source** (Ctrl+Maj+E) : le Markdown brut, en chasse fixe, avec l'en-tête YAML en texte, pour qui le préfère ou
  pour réparer un fichier.

Ce que l'éditeur rend : CommonMark et les ajouts de GitHub (tableaux, cases à cocher, barré, adresses nues), les
encadrés `> [!NOTE]`, `[[liens]]` et `![[note incorporée]]`, `#étiquettes`, les blocs de code colorés, les images et
fichiers joints de `attachments/`, l'en-tête YAML montré en propriétés (on le modifie par les champs), les passages
chiffrés (masqués, mot de passe pour les voir) et les passages réservés à l'IA ou à soi.

Le fichier reste du Markdown ordinaire : Obsidian, KorinStudio, Visual Studio Code ou le Bloc-notes l'ouvrent et le
modifient, et Cortex relit ce qu'ils ont écrit. Les agents écrivent aussi en Markdown (`memory_propose`) ; « À relire »
montre leurs propositions rendues, avec les différences.

## 9. Questions à l'utilisateur

1. **Cadre sous Windows** : B (bande de Cortex et ☰) pour la fenêtre principale, A pour les fenêtres sans bande ?
2. **Un seul rail** pour les séances et la mémoire (proposé), ou un rail par espace ?
3. **Aperçu en direct** à la Obsidian (proposé), ou édition et aperçu séparés (Ctrl+E bascule de toute façon) ?
4. **Le panneau « Ce que l'agent sait »** ouvert par défaut dans les séances (proposé), ou replié ?

**Réponses de l'utilisateur (04/12)** : 1. B pour la fenêtre principale, A pour les autres ; 2. **un seul rail** ;
3. **comme Obsidian** (aperçu en direct) ; 4. **ouvert** par défaut.
