# Donjon SARL : proposition de design

27/12/2026. État : **accord donné le 27/12/2026, réalisé** (docs/DONJONSARL.md) (`src/apps/donjonsarl`, `tools/donjonsarl`). Demande de l'utilisateur : après Korin Arcade, un jeu de
gestion « un peu déjanté », avec des modèles de Kenney ou de KayKit.

## 1. L'idée

> **Les héros croient vivre une vraie aventure. Vous dirigez le théâtre qui la leur vend.**

Le donjon est une entreprise. Les squelettes pointent, le dragon a un agent, le trésor est en location. Un groupe de héros
entre, traverse les salles, « triomphe » et ressort ravi. Derrière les murs, l'équipe court remonter les squelettes, réarmer
les pièges et remplir les coffres **avant l'arrivée du groupe suivant**.

Trois règles tranchent chaque question :

1. **Le spectacle avant les chiffres.** Une salle ratée se voit : un héros bâille, un squelette arrive en retard en
   remettant sa tête.
2. **Toute erreur est drôle avant d'être coûteuse.** Pas de défaite sèche.
3. **Jamais d'attente imposée.** Pause, x1 et x3, comme dans Korin Arcade.

### Ce qui existe déjà

*Dungeon Tycoon* (Goblinz Publishing, Steam, septembre 2024) part de la même idée : un donjon géré comme une société, des
monstres employés. Refaire « placer des monstres et vendre des objets » n'apporterait rien. Ce qui nous distingue :

| Le genre habituel | Donjon SARL |
|---|---|
| Des monstres qui se battent pour de vrai | Des **acteurs** qui font semblant, et peuvent rater leur scène |
| Un seul lieu | Deux mondes séparés par un mur : **la scène et les coulisses** |
| Régler la difficulté | Régler **une histoire** : la montée, la surprise, le final |
| Des clients au courant | Des héros qui **ne doivent jamais comprendre** |

## 2. La boucle

| Durée | Ce qu'on fait |
|---|---|
| **10 secondes** | Remonter les squelettes, réarmer un piège, remplir un coffre, souffler son texte à un acteur. À la suite : un **combo** |
| **2 minutes** | Suivre un groupe, ajuster une salle, choisir le programme du suivant |
| **Une journée (environ 5 min)** | Une dizaine de groupes, le coup de feu de midi, la **grande séance** du soir, puis le bilan et les avis |
| **Une semaine** | La Guilde classe les donjons ; le rival débauche ; la brocante aux objets maudits |
| **Une étoile** | Un nouvel étage du donjon, de nouveaux monstres, de nouveaux héros |

**Le geste central** : tenir le bouton et passer sur les tas d'os. Clac, clac, clac : les squelettes se relèvent d'un trait.
C'est l'équivalent de « vider les caisses », avec une échéance : le groupe suivant est déjà dans le couloir.

## 3. La scène : construire une aventure

Le parcours est une suite de salles reliées par des portes, que l'on pose et réordonne librement.

- **La courbe de frissons.** Chaque salle donne du **danger**, de la **surprise** ou du **répit**. Trois combats de suite
  lassent ; un répit avant le final le rend deux fois plus fort. La courbe du parcours s'affiche en une ligne.
- **Les enchaînements**, à découvrir et à noter dans un carnet : couloir trop calme + coffre = *Le piège évident* ;
  squelettes + pont qui s'écroule = *La fuite héroïque*.
- **L'embranchement** : deux chemins, donc deux publics, et deux fois plus de mise en place.
- **La sortie passe par la boutique.** Toujours.

| Famille | Exemples |
|---|---|
| Combats | patrouille de squelettes, embuscade, duel, gobelins maladroits |
| Pièges | herse, piques en mousse, boule géante, dalle qui bascule |
| Énigmes | leviers, statues à tourner, porte qui parle (et qui s'ennuie) |
| Répits | fontaine, feu de camp, marchand « égaré », vue panoramique |
| Trésors | coffre, mimic, tas d'or de location |
| Finals | le dragon, la liche dépressive, le chevalier noir intermittent |

## 4. Les coulisses : ne pas se faire prendre

- **Un couloir de service** longe les salles. Une salle sans accès aux coulisses doit être remise en place par la scène,
  sous le nez du groupe suivant : c'est le casse-tête de placement.
- **Le doute.** Un héros qui voit un squelette boire son café, une étiquette de prix ou un piège que l'on graisse se met à
  douter. S'il doute trop, il raconte tout dehors.
- **Rattraper le coup** : on fait diversion (chauve-souris, tremblement, cri lointain) en un clic, avec une recharge.
- **Les lieux** : la loge (repos), l'atelier (pièges et costumes), l'infirmerie, le bureau des réclamations, la cantine.

## 5. L'équipe

Quatre métiers, trois niveaux, un trait de caractère, comme dans Korin Arcade. **Pas de jauge de fatigue.**

| Métier | Rôle | Traits possibles |
|---|---|---|
| **Figurants** (squelettes) | Combattent et tombent en beauté | *Cabotin* : meurt en quinze secondes, le public adore |
| **Régisseurs** | Remettent les salles en place | *Discret* : jamais surpris |
| **Vedettes** (les finals) | Portent la note du donjon | Un caprice par semaine : une loge, un éclairage, un contrat |
| **Accueil** | Billets, taverne, boutique, infirmerie | *Bagout* : vend une torche à un aveugle |

Le syndicat des squelettes présente ses revendications, en **dilemmes** : pause-café à heure fixe, ou nouvelles rotules ?

## 6. Les héros

| Héros | Il aime | Il n'aime pas |
|---|---|---|
| **Le barbare** | Les combats, casser le décor (facturé) | Les énigmes |
| **La magicienne** | Les énigmes et les secrets | Les foules |
| **Le voleur** | Les coffres ; repart avec les couverts | Les salles sans butin |
| **Le chevalier** | Les finals grandioses, les photos | La poussière |
| **La famille** | Les pièges doux, la boutique | Le vrai danger |
| **Le vétéran** | Les parcours variés | Revoir deux fois la même chose |

- Ils viennent **par groupes de deux à quatre**, avec des envies différentes : on ne plaît jamais à tous.
- **Trop dur** : ils finissent à l'infirmerie et demandent un remboursement. **Trop facile** : ils bâillent et négocient.
- **Les avis** du soir font la réputation : « Dragon correct, mais j'ai vu la fermeture éclair. 3 étoiles. »
- Des **habitués** nommés portent les quêtes, dont un héros qui vient sauver une princesse depuis onze ans.

## 7. La progression

| Étoile | Le lieu | Ce qui s'ouvre |
|---|---|---|
| 1 | **La cave de l'oncle Aldric** : trois salles, quatre squelettes | Combats, coffres, gestes à la main |
| 2 | **L'attraction du village** | Coulisses, régisseurs, taverne, pièges |
| 3 | **Le donjon conventionné** | Énigmes, atelier, boutique, embranchements |
| 4 | **La destination de l'année** | Vedettes, grande séance, objets maudits |
| 5 | **La légende** | Le dragon titulaire, finale contre le rival **Oubliettes & Fils** |

- Trois objectifs sur cinq par étoile, comme dans Korin Arcade. Visé : 10 à 15 heures, à régler avec un joueur automatique.
- **Pas de faillite** : la banque des nains prête, contre un nain comptable qui reste dans vos couloirs.
- Ensuite, on recommence ailleurs avec un bonus : pyramide, château hanté, grotte de glace.

## 8. Les événements

**Qu'on lance** : nuit de l'horreur, enterrement de vie de barbare, tournoi, journée des familles.

**Qui arrivent** : l'inspecteur de la Guilde (déguisé, mal), un **vrai monstre** égaré que les héros trouvent « très
réaliste », une grève des squelettes, un héros élu par une prophétie, une panne de magie : les illusions s'éteignent, et tout
le monde voit le carton-pâte.

## 9. L'image et le son

- La caméra et le rendu de Korin Arcade. **Pierre sombre et lumière chaude** côté scène, néon blafard et affiches de
  sécurité côté coulisses : on sait d'un coup d'œil où l'on est.
- Sol et murs homogènes par monde (demande de l'utilisateur sur Korin Arcade) ; murs du fond hauts, cloisons basses.
- Le travail neuf est dans **les corps** : combattre, tomber en morceaux, se remonter, trembler, triompher.
- Musique en couches : elle suit la courbe de frissons du groupe qu'on regarde, et devient une bossa-nova en coulisses.
- Français et anglais.

## 10. Les kits

**Ils ne sont pas encore dans le bac à sable, et leurs sites y sont inaccessibles** : l'utilisateur devra les envoyer, comme
pour Korin Arcade. D'après une recherche du 27/12/2026 (le contenu exact reste à vérifier dans les archives) :

| Kit | Apport | Licence annoncée |
|---|---|---|
| KayKit *Dungeon Remastered* (version gratuite) | plus de 200 modèles : murs, sols, portes, escaliers, coffres, pièges, tables, bannières | CC0 |
| KayKit *Skeletons* (version gratuite) | 4 squelettes articulés, plus de 10 armes et accessoires | CC0 |
| KayKit *Adventurers* | les héros (non vérifié) | à vérifier |
| Kenney *Mini Dungeon* | une vingtaine de modèles, dans le style des personnages de Korin Arcade | CC0 |
| Déjà ici : *Restaurant*, *Furniture*, *Food Kit*, *Mini Characters* | taverne, loge, bureau, cantine | CC0 |

**À faire nous-mêmes** : le dragon, la liche, le mimic, la boule géante, les gobelins, tout ce qui est carton-pâte.

**Le risque principal** : le moteur anime des membres rigides dans le shader, pas des squelettes d'animation. Les personnages
de KayKit devront être découpés en membres à la conversion. À essayer **en premier**.

## 11. Contenu visé

| | Nombre |
|---|---|
| Salles et pièces de coulisses | 24 et 8 |
| Enchaînements à découvrir | 30 |
| Figurants et vedettes | 10 et 6 |
| Types de héros, habitués nommés | 8, 6 |
| Quêtes, médailles, événements | 32, 20, 14 |

## 12. Ce qui existe, ce qui est à faire

| Repris de Korin Arcade | À adapter | Neuf |
|---|---|---|
| Rendu, interface, sons calculés, sauvegardes, langues, bancs d'essai | Équipe, étoiles, quêtes, événements, prix, joueur automatique | Groupes et parcours, combats de théâtre, remise en place, doute, courbe de frissons |

## 13. Ordre de réalisation

1. **Un squelette tombe et se remonte** : la conversion des personnages et le geste central. S'il n'est pas agréable, on
   s'arrête là et on change.
2. **Un groupe traverse trois salles**, avec les réactions, la courbe et l'avis.
3. **Les coulisses** : régisseurs, remise en place, doute.
4. **L'entreprise** : équipe, taverne, boutique, étoiles, quêtes, événements, rival.
5. **Finitions** : équilibrage, apprentissage, sons, anglais, essais dans Korin, paquet.

## 14. À décider

1. **Le secret** : les héros ignorent que tout est faux. *Conseillé : oui*, c'est ce qui distingue le jeu.
2. **Le parcours** : libre, avec embranchements, ou en ligne droite. *Conseillé : ligne droite d'abord, embranchements à la
   troisième étoile.*
3. **Le nom** : « Donjon SARL ». Une recherche rapide n'a trouvé aucun jeu de ce nom ; en anglais, un titre reste à choisir.
