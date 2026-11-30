# Diagram

Diagram dessine des **diagrammes** : organigrammes, logigrammes, schémas. Un diagramme a des **pages** (en bas) ;
une page a des **formes** (avec leur texte) et des **liens** qui suivent les formes quand on les déplace.

## Dessiner

* Choisissez une forme à gauche (ou dans le ruban), puis cliquez sur la planche, ou tracez un cadre : la forme paraît,
  tapez son texte aussitôt (Échap pour finir). Un double-clic sur une forme de la bibliothèque la pose au milieu.
* Approchez une forme : ses **points d'accroche** paraissent. Tirez de l'un d'eux jusqu'à une autre forme : le lien se
  pose, coudé, et contourne les autres formes. Le bouton ↗ (L) fait de même depuis n'importe où sur une forme.
* Double-clic sur une forme ou un lien : son texte. Tapez sur une forme choisie : son texte, à nouveau.
* Glissez une forme pour la déplacer (la grille et des repères rouges d'alignement l'aident), ses poignées pour sa
  taille ; les flèches la déplacent d'un pixel, Maj+flèches de dix.

## Ranger

Disposition › Organigramme range en arbre les formes reliées sous la forme choisie ; Logigramme les range en couches,
du haut vers le bas. Aligner, répartir, premier plan et arrière-plan agissent sur les formes choisies (Maj+clic pour en
choisir plusieurs, ou un cadre tracé dans le vide).

## Les raccourcis

| Touches | Action |
|---|---|
| Ctrl+Z, Ctrl+Y | Annuler, rétablir |
| Ctrl+X, Ctrl+C, Ctrl+V | Couper, copier, coller |
| Ctrl+D | Dupliquer |
| Ctrl+A | Tout choisir |
| Suppr | Supprimer |
| F2, Entrée | Modifier le texte de la forme choisie |
| Ctrl+Entrée, Échap | Finir le texte |
| Ctrl+molette | Zoom |

## Les fichiers

Un diagramme s'enregistre seul, une seconde après le dernier changement, dans `HOME:/documents/diagram`, en
`.diagram.svg` : une image SVG que Jet, Vector ou un navigateur montrent (la première page), avec le diagramme dedans.
Fichier › Renommer… change son nom ; Fichier › Exporter en PDF, ou la page en SVG.
