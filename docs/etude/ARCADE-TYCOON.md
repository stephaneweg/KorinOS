# Arcade Tycoon : analyse et proposition de design

27/12/2026. État : **réalisée** sous le nom de **Korin Arcade** (docs/KORINARCADE.md) ; ce texte est la proposition d'origine. Sources : le document de conception (GDD) et l'image de
référence de l'utilisateur, les kits de Kenney (Mini Arcade, Mini Shop, Food, Prototype) et de KayKit (Restaurant, Furniture),
tous CC0. Remarque de l'utilisateur sur le GDD : « un peu poussif dans les mécaniques de jeu ».

![Maquette](img/arcade-vue.jpg)

*Maquette rendue par le moteur de Korinville avec ces kits et des pièces faites pour l'occasion. Rien n'y bouge encore ;
l'interface est une esquisse.*

## 1. Analyse du GDD

### Ce qui est fort, et qu'on garde

- **Tout le cycle d'un jeu d'arcade** : l'inventer, fabriquer sa borne, la voir attirer la foule. Peu de tycoons le font.
- **Quatre lieux lisibles d'un coup d'œil** : salle, snack, atelier, studio.
- **Trop facile, trop dur** : le réglage de la difficulté a de vraies conséquences.
- **La file dehors** : elle montre, sans un chiffre, qu'il faut s'agrandir.

### Ce qui pèse

| Dans le GDD | Le problème | Proposition |
|---|---|---|
| Une dizaine de matériaux et composants à commander | Des menus, aucun choix intéressant | **Une seule ressource : les pièces détachées** |
| Ingrédients, péremption, livraisons express | Une corvée qui revient sans cesse | **Un camion chaque matin**, tout seul ; la réserve limite ce qu'il livre |
| Cinq métiers, compétences, salaires, fatigue | De la gestion de fiches | **Quatre métiers**, trois niveaux et un trait de caractère ; pas de jauge de fatigue |
| Prix des jetons, du snack et des lots réglables en continu | On cherche le bon chiffre une fois, puis on n'y touche plus | **Trois crans** (promo, normal, premium), qui changent le public |
| Argent, stock de jetons et tickets | Deux monnaies pour la même chose | **L'argent et les tickets** ; le jeton reste une image et un son |
| Pannes matérielles et bugs logiciels gérés à part | Deux fois la même mécanique | **Une bulle à toucher** ; un bug a en plus un effet drôle ou rentable |

### Ce qui manque

- **Que fait le joueur dans la minute ?** Le GDD décrit surtout ce qu'il surveille.
- **Des étapes et une fin** : pas d'objectifs, pas d'arc, pas de victoire.
- **Des clients différents** : sans goûts distincts, placer une machine ou une autre revient au même.
- **Des surprises** : les événements ne sont qu'une piste d'évolution, alors qu'ils font le rythme.

## 2. L'idée directrice

> **Remplir une salle de monde, et y placer les jeux qu'on a soi-même inventés.**

Trois règles tranchent chaque question :

1. **Une décision, pas une corvée.** Ce qui n'offre qu'une bonne réponse se fait tout seul.
2. **On voit avant de lire.** Une borne pleine déborde de pièces, une salle ratée est vide.
3. **Jamais d'attente imposée.** Ni énergie, ni compte à rebours réel : pause, x1 et x3.

## 3. La boucle

| Durée | Ce qu'on fait |
|---|---|
| **10 secondes** | Vider une borne pleine, réparer d'un geste, relancer un client déçu. À la suite, ces gestes montent un **combo** |
| **2 minutes** | Placer une machine, composer un coin à thème, choisir le prochain jeu du studio |
| **Une journée (environ 5 min)** | Ouverture, coup de feu, soirée au néon, puis un **bilan** court : record, meilleure borne, avis de clients |
| **Une semaine** | Le week-end et son événement, le marché aux vieilles bornes, le classement face à la salle rivale |
| **Une étoile** | Un nouveau quartier de la salle, de nouvelles machines, un nouveau public |

L'équipe reprend peu à peu les gestes : au début on fait tout, à la fin on dirige. Agir soi-même garde un bonus.

## 4. Les quatre lieux

### La salle : un puzzle de placement

- **Le monde attire le monde** : une borne occupée fait venir des spectateurs, qui jouent ensuite.
- **Les coins à thème** : quatre machines d'une famille côte à côte font un « Coin rétro », un « Circuit », un « Dancefloor », avec
  leur enseigne et leur bonus.
- **Les voisinages** : les machines bruyantes fatiguent le snack ; le comptoir à lots gagne à être vu des jeux à tickets.
- **Les allées** comptent : une allée trop étroite bouchonne, et cela se voit.

### Le studio : le cœur du jeu

Créer un jeu tient en trois cartes : **un genre, un thème et une touche**. « Baston + Pizza + Coop » donne *Ninja Pizza*.

- Huit genres et dix thèmes : 80 accords à découvrir, du flop au classique, notés dans un carnet.
- Pendant la création, **deux ou trois dilemmes** : sortir vite avec des bugs, ajouter un boss, écouter le stagiaire.
- À la sortie : une note, des critiques, puis **une borne à ses couleurs, avec son écran à elle**.
- La difficulté se règle en trois crans : facile (familles), équilibrée, corsée (compétiteurs et records).
- Un jeu se démode : on fait une suite, on vend sa licence à une autre salle, ou on le garde comme classique.

### L'atelier : la trouvaille du dimanche

- **Restaurer** : chaque semaine, le marché propose de vieilles bornes, parfois une rareté. On enchérit, on la répare, on l'expose.
- **Améliorer** : trois emplacements par machine (écran, son, monnayeur), à payer en pièces détachées.
- **Recycler** une machine rend des pièces.

### Le snack : le carburant

- On compose **une carte de trois à six plats**. Certains vont ensemble, d'autres plaisent à un public.
- Le service se fait seul. En plein coup de feu, on peut donner un coup de main au comptoir.
- Un client nourri reste plus longtemps, donc rejoue.

## 5. Les clients

| Client | Il aime | Il n'aime pas |
|---|---|---|
| **Les ados** | La danse, la nouveauté, les prix bas | Attendre |
| **La famille** | Les jeux à tickets, le snack, la propreté | Le bruit, les jeux corsés |
| **Le nostalgique** | Les bornes rétro et les raretés du marché | Les prix premium |
| **Le compétiteur** | Les jeux corsés, les records, les tournois | Les bugs |
| **Le créateur de vidéos** | Les jeux maison et les beaux décors | Une salle vide |
| **Le collectionneur** | Les gros lots | Une vitrine dégarnie |

Des **habitués** ont un nom et une petite histoire, qui sert de fil aux quêtes.

## 6. La progression

| Étoile | Le lieu | Ce qui s'ouvre |
|---|---|---|
| 1 | **Le garage** : huit bornes, un distributeur | Bornes, flippers, réparations à la main |
| 2 | **La salle de quartier** | Snack, premier employé, jeux à tickets et lots |
| 3 | **L'arcade** | Studio, atelier, marché aux vieilles bornes |
| 4 | **Le palace du jeu** | Simulateurs, danse, tournois, licences |
| 5 | **La légende** | Salle VR, scène, bornes en or, finale face à la salle rivale |

- Chaque étoile demande trois objectifs au choix parmi cinq : on avance à sa façon.
- **Pas de faillite sèche** : la tante Gilda prête de l'argent, avec des conditions amusantes.
- Après la finale, on continue librement, avec un nouveau départ possible dans une autre ville (plage, montagne, mégapole).
- Visé : 12 à 15 heures pour la cinquième étoile, à régler avec un joueur automatique, comme pour Korinville.

## 7. Les événements

Ceux qu'**on lance** : battle de danse, tournoi, anniversaire, nuit rétro, happy hour. Ceux qui **arrivent** : une vidéo virale,
une coupure de courant (tout s'éteint, sauf le flipper), un bus de touristes, l'inspecteur, un joueur à un point du record.

Un bug est aussi un événement : la borne qui rend trop de tickets attire une foule. La réparer, ou en profiter une heure ?

## 8. L'image et le son

- **Caméra et rendu** de Korinville, avec un éclairage d'intérieur : jour clair, soir au néon, écrans qui brillent.
- Mur du fond haut, façade basse : rien ne cache la salle. Moquette, damier, béton et parquet disent où l'on est.
- **Les gens jouent vraiment** : ils s'assoient, dansent, lancent, sautent de joie ou tapent la borne. C'est le gros du travail neuf.
- Chaque machine a son bruit ; la musique gagne des couches avec le monde, et se feutre au snack.
- Interface sombre et néon, avec les icônes tirées des modèles. En français et en anglais.

![La salle](img/arcade-salle.jpg)

![Le snack et l'atelier](img/arcade-snack.jpg)

## 9. Contenu visé

| | Nombre |
|---|---|
| Machines | 28, en cinq familles, plus les jeux du studio et 12 raretés à restaurer |
| Snack, lots | 14 plats, 18 lots |
| Décors, sols et murs | 45 |
| Objectifs et quêtes d'habitués | 50 |
| Médailles, événements | 20, 14 |

## 10. Ce qui existe déjà, ce qui est à faire

| Repris de Korinville | À adapter | Neuf |
|---|---|---|
| Rendu, ombres, halo, vignettes, interface, polices, synthé, sauvegardes, bancs d'essai | Outil des modèles (KayKit lu en plus), joueur automatique | Foule et chemins, files, postures, pièces et cloisons, studio, clients |

- La maquette compte 213 000 triangles. Korinville en affiche jusqu'à 390 000 avec le même moteur, « très fluide » sur le PC de
  l'utilisateur. La foule animée reste le point à mesurer : 120 clients visés.
- Les kits couvrent les machines courantes et tout le snack. Simulateurs, skee-ball, murs à néons, peluches, écrans de jeu et
  bureaux n'y sont pas : la maquette en contient déjà une première version.

## 11. Ordre de réalisation

1. **La salle vit** : placer, clients, files, argent, réparations. Rien ne suit tant que ces dix secondes ne sont pas agréables.
2. **Le snack, les lots, l'équipe**, la journée et son bilan.
3. **Le studio et l'atelier.**
4. **Étoiles, événements, habitués, rivale**, équilibrage par le joueur automatique.
5. **Finitions** : apprentissage, sons, anglais, essais dans Korin, paquet.

## 12. À décider

1. **L'allègement** : approvisionnement automatique, prix à trois crans, pas de fatigue. *Conseillé : oui.*
2. **Le studio** en trois cartes et quelques dilemmes, plutôt qu'une production à piloter. *Conseillé : oui.*
3. **Le nom** : *Arcade Tycoon* est déjà un jeu vendu sur Steam depuis 2021 (<https://store.steampowered.com/app/750520>).
   *Conseillé : « Korin Arcade »*, qu'une recherche rapide n'a trouvé nulle part.
