# Le ruban de la suite bureautique

Letters, Sheet, Slides et Base ont un **ruban** dessiné comme celui de Microsoft 365, avec la disposition de Word,
Excel, PowerPoint et Access (demande du 17/12/2026 : « des rubans qui ressemblent vraiment à ceux d'Office »). Le
code est un en-tête C++ partagé, [src/lib/ribbon/ribbon.h](../src/lib/ribbon/ribbon.h) (espace de noms `rb`, classe
`Ribbon`), inclus par chemin relatif (`#include "../../lib/ribbon/ribbon.h"`) : rien à changer aux scripts de
construction.

## Ce qu'on voit

| Partie | Contenu |
|---|---|
| Barre de titre | la barre d'accès rapide (`qat` : Enregistrer, Annuler, Rétablir…), le nom du document (`set_title`), la zone **Rechercher** (Alt+Q : une commande par son nom, accents ignorés), la place des boutons de la fenêtre (le cadre, en haut à droite : laissée libre) |
| Onglets | **Fichier** d'abord (le Backstage), puis ceux de l'app ; l'onglet choisi souligné de l'accent ; les onglets **contextuels** (`tab (nom, true)`) en couleur, montrés par `show_tab` tant que leur objet est choisi |
| Panneau | des groupes côte à côte, leur nom dessous, un trait entre eux, le lanceur ↘ en bas à droite (`group (nom, glyphe, id)`) ; le chevron en bas à droite replie le ruban (Ctrl+F1, ou un double clic sur un onglet) |
| Boutons | grands (icône de 32, nom sur une ou deux lignes, ▾ s'il y a un menu), petits (icône de 16 et nom, trois par colonne), icônes seules en rangées (G, I, S…) ; `F_MENU` : le bouton ouvre son menu, `F_SPLIT` : le bouton fait la commande et sa flèche ouvre le menu ; `F_TOGGLE` : son état se voit (`set_on`) |
| Widgets | les listes, les cases de couleur… de UIKit, faits par l'app **après** `create ()` (le dernier widget créé reçoit le clic) et donnés par `widget ()` : ils deviennent enfants de la vue du ruban, placés, montrés et cachés par lui |
| Galeries | `gallery` + `gal_add` (un échantillon de texte dans sa police) ou `gal_swatches` (des pastilles de couleur) : styles de Letters, styles de cellules de Sheet, thèmes et transitions de Slides ; flèches ▲▼ et « Plus » (le menu de toutes) |
| Backstage | une boîte modale sans cadre qui couvre la fenêtre : la colonne de gauche dans l'accent (`file_page`, `file_command`, `file_sep`), à droite des cartes (`file_card`), la liste des récents (`file_recent`) ou les informations du document (`file_info` + `set_info`, rempli par le crochet `on_file`) |

Les couleurs sont celles du thème (`ui_tokens ()`, jetons `TJ_*`) : rien en dur. Les icônes sont les glyphes
`glyph-tb-*` de `tools/icons` (`art.py`, `TOOL_SIZES` jusqu'à 32) ; `"glyph-tb-x|glyph-tb-x-a"` en dessine deux, la
seconde dans l'accent ; un texte qui n'est pas un nom de glyphe est dessiné tel quel (`F_BOLD`, `F_ITALIC`… lui
donnent son style).

## Fenêtre étroite, fenêtre basse

Comme Office, les groupes se resserrent **en partant de la droite** : niveau 1, les grands boutons deviennent petits ;
niveau 2, les petits perdent leur nom et les widgets prennent leur largeur minimale ; niveau 3, le groupe devient un
seul bouton dont le menu a toutes ses commandes. Sous 470 px de haut (`place (w, hauteur)`), le ruban se replie : un
clic sur un onglet le montre par-dessus le document.

## L'utiliser dans une app

```cpp
static rb::Ribbon g_rib;
g_rib.create (&ui, "Letters");
g_rib.recent_file ("HOME:/letters/recent.txt");   // les récents du Backstage ; recent_add (chemin) à chaque ouverture
g_rib.on_layout = ribbon_moved;                   // la hauteur a changé (replié, déplié) : replacer le reste
g_rib.on_file = file_info;                        // avant le Backstage : set_info (...)
g_rib.qat (M_SAVE, "glyph-tb-save", "Save (Ctrl+S)");
g_rib.tab ("Home");
g_rib.group ("Font", "A", M_FONT);                // M_FONT : le lanceur ↘
g_rib.rows (2);                                   // deux rangées (sinon des colonnes de trois petits boutons)
g_font = ui_dropdown (...); g_rib.widget (g_font, 156, 104, "Font", M_FONT);
...
g_rib.place (w, h); int top = g_rib.height ();

// dans la boucle
long w = uikit_w_event (&code, &taken);
if (code) { int id = g_rib.event (w, code); if (id > 0) ribbon_command (id); else control (w, code); }
if (press && !taken && !g_rib.key (hid, mods)) { /* raccourcis des menus */ }
```

Les identifiants des commandes sont ceux des menus de l'app (> 0 et < `RB_FIRST`). Le ruban rend aussi
`RB_RECENT` (un fichier récent : `recent_pick ()`) et `RB_BACK` (le Backstage fermé sans choix) ; une galerie rend
son id, l'entrée choisie est `gallery_pick ()`. Les menus et les boîtes de dialogue s'ouvrent depuis la boucle de
l'app, jamais dans le rappel de la souris : le ruban garde le clic et le rend par `event ()`.

Les libellés sont en anglais et traduits par `ui_tr` (le fichier `lang-fr.txt` de l'app ; les mots du ruban
lui-même sont dans `skel/sd0/res/lang/fr.txt`). Attention : la traduction d'une app passe avant celle du système
pour toute l'app (un même mot anglais pour un onglet et un bouton n'a qu'une traduction) ; Base est écrite en
français et ses libellés le sont aussi. La barre de menus de Korin reste : mêmes commandes, avec leurs raccourcis.

## Les quatre apps

| App | Onglets |
|---|---|
| Letters | Fichier, Accueil (Presse-papiers, Police, Paragraphe, Styles, Édition), Insertion, Mise en page, Références, Publipostage, Révision, Affichage ; contextuels : Disposition du tableau, En-tête et pied de page |
| Sheet | Fichier, Accueil (Presse-papiers, Police, Alignement, Nombre, Styles, Cellules, Édition), Insertion, Mise en page, Formules, Données, Affichage ; la barre de formule reste sous le ruban |
| Slides | Fichier, Accueil (Presse-papiers, Diapositives, Police, Paragraphe, Dessin, Édition), Insertion, Création, Transitions, Animations, Diaporama, Affichage ; contextuel : Format de la forme ; les lanceurs ouvrent l'onglet voulu du panneau latéral |
| Base | Fichier, Accueil (Affichages, Trier et filtrer, Enregistrements), Créer, Données externes, Outils de base de données ; contextuels : Création de table, Requête, Création de formulaire, Création d'état |

## Ce qui reste

* Le ruban est un en-tête C++ : les apps en assembleur, en C# ou en BASIC ne l'ont pas. Le mettre dans UIKit
  demanderait de le réécrire en C et d'ajouter ses fonctions **à la fin** de `uikit.abi`.
* Pas de touches d'accès (Alt puis une lettre sur chaque bouton), pas de personnalisation de la barre d'accès rapide.
