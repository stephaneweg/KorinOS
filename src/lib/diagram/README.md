# Le moteur des diagrammes (`src/lib/diagram`, espace de noms `dg`)

Le moteur commun à l'app **Diagram** et à l'objet Diagramme de Folio (étude : [docs/DESIGN-DIAGRAMMES.md](../../../docs/DESIGN-DIAGRAMMES.md),
§14). Des en-têtes C++ sans UIKit ni kit : il se construit et s'essaie aussi sur la machine de développement.

| Fichier | Rôle |
|---|---|
| `model.h` | le document : pages, calques, formes (genre, boîte, texte, style, données), liens (bouts, accroches, tracé, flèches, étiquette) |
| `shapes.h` | les genres de forme (De base, Logigramme) : contour, points d'accroche, zone du texte, bord vers un point |
| `route.h` | les tracés : coudé (grille clairsemée sur les bords des formes agrandies, A* par nœud et direction, coût d'un coude, côté déjà pris), droit, courbe ; séparation des segments superposés, sauf un tronc commun |
| `render.h` | une page dessinée sur un `Canvas` : formes, textes coupés en lignes, liens à coins arrondis, flèches, étiquettes |
| `xml.h` | un petit lecteur XML à soi et les échappements |
| `editor.h` | la souris et les touches sur une page : outils, choisir (cadre, Maj), déplacer (grille, repères d'alignement), poignées, relier depuis un point d'accroche (accroche magnétique), bouts d'un lien rattachés, texte modifié sur place, annulation (copies de la page), copier-coller (`x-diagram`), et ce qu'il dessine par-dessus |
| `layout.h` | la mise en page automatique : arbre (organigramme), couches (logigramme : boucles retournées, plus long chemin, barycentres) |
| `svgio.h` | le format `.diagram.svg` : un SVG lisible partout (la page 1 dessinée) avec le diagramme dans `<metadata>` (`urn:korin:diagram:1`, préfixe `dg`) |

Unités : pixels de la page à 96 par pouce (A4 à l'italienne : 1123 × 794). Couleurs du document : celles de Givre ; une
vue en Onyx Noir les transforme (`Canvas::color`).

## Le banc d'essai

```sh
g++ -std=c++17 -O2 -I src/lib -o build/diagram/bench tools/diagram/bench.cpp && build/diagram/bench build/diagram
node tools/diagram/shoot.js build/diagram      # les dessins en PNG, par Chromium
```

Trois diagrammes de référence (le logigramme de la maquette b, un organigramme, un labyrinthe de 64 formes et
16 liens) : tracés, écrits, relus, réécrits ; le banc échoue si un lien coudé traverse une forme ou si l'aller-retour
n'est pas identique à l'octet. Le 30/11, sur la machine du cloud : 0,2 ms, 0,1 ms et 3 ms ; aucun croisement.

Le banc essaie aussi l'éditeur (une forme faite et nommée, un lien tiré d'un point d'accroche, un déplacement,
l'annulation, copier-coller) et les deux mises en page (formes dispersées puis remises en ordre). `render.h` donne
aussi `flatten` et `dashes` aux toiles qui ne savent que remplir des polygones et tracer des segments (la vue de l'app,
par `ui_vp_poly` et `ui_vp_line`).

Pas encore : les toiles de l'app (écran, PDF par `pdfw::Writer::path_ex`), les autres bibliothèques de formes
(Organigramme, Flèches, Réseau, UML simple, Plan simple), les couloirs, la carte mentale.
