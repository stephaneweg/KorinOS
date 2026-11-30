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

Pas encore : le dessin à l'écran et en PDF (`Canvas` de l'app, `pdfw::Writer::path_ex`), l'éditeur (`editor.h`),
l'annulation, la mise en page automatique (`layout.h` : arbre, couches), les autres bibliothèques de formes.
