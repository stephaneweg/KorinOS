# Diagram

Les diagrammes de la bureautique (organigrammes, logigrammes, schémas), de la classe de Visio et draw.io. Étude et
maquettes validées le 30/11/2026 : [docs/DESIGN-DIAGRAMMES.md](../../../docs/DESIGN-DIAGRAMMES.md) (les maquettes
disent « Schema » : le nom choisi est **Diagram**). En C++ sur UIKit, sur le moteur commun `src/lib/diagram` (avec
l'objet Diagramme de Folio).

    diagram [HOME:/documents/diagram/Procédures.diagram.svg]

| Fichier | Rôle |
|---|---|
| `canvas.h` | les toiles du moteur : l'écran (`ui_vp_poly`, `ui_vp_line`, `ui_text`), le PDF et l'impression (`pdfw::Writer::path_ex`, polices DejaVu incluses) ; les couleurs du document en Onyx Noir |
| `main.cpp` | la fenêtre (maquette b) : ruban à quatre onglets, bibliothèque de formes, planche, propriétés, onglets des pages, menus, enregistrement automatique, export, presse-papiers `x-diagram` |

## Fait (30/11/2026, étape 2, premier lot)

Bibliothèques De base et Logigramme (22 formes) ; une forme posée d'un clic ou d'un cadre, son texte tapé aussitôt ;
liens tirés d'un point d'accroche (accroche magnétique), coudés et qui évitent les formes, droits ou courbes ;
étiquettes ; choisir, déplacer (grille, repères), poignées, supprimer, dupliquer, annuler ; propriétés de la forme
(remplissage, trait, tirets, texte, arrondi, ombre) et du lien (tracé, bouts) ; styles rapides ; aligner, répartir,
ordre ; organigramme (arbre) et logigramme (couches) automatiques ; pages ; la page grandit avec le diagramme ;
zoom ; export PDF (vectoriel, texte gardé) et SVG ; impression ; copier-coller `x-diagram`. Le document s'écrit seul
dans `HOME:/documents/diagram` (`.last` : rouvert au démarrage). Essayé sous QEMU PC (1280 × 800, Givre).

## Pas encore

L'accueil et ses modèles (écran a), la recherche de formes, les bibliothèques Organigramme, Flèches, Réseau, UML simple,
Plan simple, les couloirs, la carte mentale, les calques à l'écran, le texte riche, l'export PNG, le mode poche essayé
sur le Pi, l'import de draw.io. Les styles rapides du ruban s'appellent « Ab » sans leur couleur (UIKit ne colore pas
un bouton de barre d'outils).
