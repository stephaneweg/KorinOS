# Sauvegarde des campagnes et rappel « Précédemment… »

> Note de conception reçue le 29/12/2026, **à inclure plus tard** : rien de ce qui suit n’est fait. Ce que Grimoire a déjà
> (docs/GRIMOIRE.md) : une sauvegarde complète par jeu sur la table, à chaque rendu de parole, et un condensé écrit par le
> moteur (statistiques, décisions, observations). Manquent : le journal numéroté, les campagnes et leurs codes, le serveur de
> la salle, le verrou, la fin de séance et le rappel.
>
> Décision du 29/12/2026 : le serveur de jeu est d'abord **un programme natif de Korin**, qu'on peut lancer sur la même
> machine que le jeu, réglé alors sur `localhost`. Plus tard, le serveur pourra être une application Windows, Linux ou autre :
> le protocole est en **REST** (HTTP et JSON, section 6) et ne suppose rien du système qui le sert.
> Sécurité : une base suffit (pas de données personnelles ni financières, pas d'exposition à l'extérieur) : écoute locale ou
> sur le réseau de la salle, un jeton partagé ; le contact du groupe (section 3 et 11) reste donc hors du premier serveur.

Complément de la spécification du moteur de jeu RPG de table (Korin OS).

## 1. Objectif

Un groupe arrête sa partie, revient des jours ou des semaines plus tard, sur n'importe quelle table, et reprend exactement où il en était. La séance commence par un résumé raconté et rejoué sur la table.

**Règle de base, comme dans le moteur :** le moteur détient les faits, le LLM les raconte. Rien de ce qui compte ne vit seulement dans la conversation avec le LLM.

## 2. Architecture

```
 Table 1 --\
 Table 2 ----> Serveur de la salle ----> API (LLM, voix)
 Table 3 --/    base SQLite + cache audio
                       |
                       +--> copie chiffrée hors de la salle (chaque nuit)
```

- Un mini PC avec deux SSD en miroir et un onduleur.
- Les clés d'API restent sur le serveur. Les tables n'en ont pas.
- La table garde un tampon local : si le réseau de la salle coupe, elle renvoie les événements au retour. Sans Internet, la partie est conservée mais le MJ IA ne répond plus.

## 3. Identifiants

| Objet | Exemple | Support |
|---|---|---|
| Groupe | `G-7K3P-9QXM` | carte de groupe avec QR code |
| Personnage | `P-4TZ8` | carte de personnage |
| Séance | numéro d'ordre dans la campagne | interne |

Identifiants tirés au hasard (non devinables), sans les caractères ambigus 0, O, 1, I.

## 4. Ce qui est sauvegardé

### 4.1 Journal des événements

On ajoute, on ne modifie jamais. C'est le moteur qui écrit, à partir des outils exécutés.

```json
{
  "seq": 412,
  "seance": 3,
  "heure": "2027-03-12T20:41:07",
  "type": "combat",
  "lieu": "crypte",
  "case": [12, 7],
  "acteurs": ["P-4TZ8", "squelette_1", "squelette_2"],
  "issue": "victoire",
  "consequences": ["P-4TZ8 blessé"],
  "importance": 3
}
```

Types : `arrivee`, `combat`, `decouverte`, `objet`, `choix`, `rencontre`, `promesse`, `trahison`, `blessure`, `mort`, `niveau`, `fin_arc`.

Importance : 1 (détail), 2 (notable), 3 (majeur). Le moteur fixe la valeur selon le type. Le MJ peut la relever, jamais la baisser.

Pour ce que le moteur ne voit pas (une promesse faite à voix haute, un mensonge), le LLM dispose de l'outil `noter_fait`.

### 4.2 État

Photographie complète : lieu, cases révélées, positions, points de vie, inventaires, portes, pièges, personnages non joueurs et leur attitude, fils d'intrigue ouverts, position dans l'arc.

### 4.3 Résumés

- **Résumé de séance :** 150 à 250 mots, écrit par le LLM à la fin, à partir du journal.
- **Résumé de campagne :** 400 mots au maximum, mis à jour à chaque fin d'arc.

### 4.4 Quand sauvegarder

- chaque événement : immédiatement ;
- état complet : à chaque changement de lieu, fin de combat, et au moins toutes les 3 minutes ;
- fin de séance : état, résumé et rappel.

Restauration : dernier état valide, puis rejeu des événements suivants. Le rejeu **applique les résultats enregistrés** : les dés ne sont pas relancés et le LLM n'est pas rappelé.

## 5. Tables de la base

| Table | Colonnes principales |
|---|---|
| `groupes` | id, nom, scénario, contact (facultatif), créé le, dernière séance |
| `personnages` | id, groupe, pseudo, fiche (JSON), actif |
| `seances` | groupe, numéro, début, fin, table, résumé, coût |
| `evenements` | groupe, seq, séance, type, importance, données (JSON) |
| `etats` | groupe, seq, version du format, données (JSON) |
| `rappels` | groupe, séance, plan (JSON), fichiers audio |

Chaque état porte un **numéro de version** : une nouvelle version du moteur doit savoir lire les anciennes campagnes.

## 6. Protocole table ↔ serveur

| Appel | Effet |
|---|---|
| `POST /seances` (id groupe) | ouvre la séance, renvoie état, résumés et rappel ; **verrouille le groupe** |
| `POST /seances/{id}/evenements` | ajoute des événements, ignore les doublons (`seq`) |
| `PUT /seances/{id}/etat` | enregistre une photographie |
| `POST /seances/{id}/fin` | résumé, rappel, déverrouillage |
| `GET /sante` | contrôle du serveur |

Le verrou empêche d'ouvrir le même groupe sur deux tables. Il expire après 10 minutes sans nouvelle, et l'opérateur peut le lever.

## 7. Fin de séance

| Moment | Action |
|---|---|
| T − 20 min | le moteur prévient le MJ : conduire la scène vers une pause |
| T − 5 min | dernier événement fort, question laissée ouverte, plus de nouveau combat |
| T | `fin_seance` : sauvegarde, message aux joueurs, proposition de réserver la suite |

Si un combat n'est pas terminé, il est sauvegardé tel quel (ordre des tours compris).

## 8. Le rappel « Précédemment… »

### 8.1 Choix des événements

1. Prendre les événements de la dernière séance.
2. Garder 5 à 8 événements, les plus importants d'abord.
3. Toujours inclure les morts, les choix majeurs et les promesses non tenues.
4. Ajouter au plus 2 événements anciens s'ils reviennent dans la séance qui commence.
5. Les remettre dans l'ordre chronologique.

### 8.2 Animations

Une animation par type, réutilisable, qui reçoit le lieu, la case et les acteurs.

| Type | Animation |
|---|---|
| `arrivee` | la carte se dévoile, les pions entrent |
| `combat` | face-à-face, coups, chute des vaincus |
| `decouverte`, `objet` | halo sur la case, objet agrandi |
| `choix`, `promesse` | les deux personnages se rapprochent, symbole |
| `trahison` | l'éclairage change, le pion se retourne |
| `blessure`, `mort` | ralenti, assombrissement |
| `niveau`, `fin_arc` | éclat et titre |

### 8.3 Narration

Le LLM reçoit seulement la liste des événements choisis et les noms des personnages. Consigne :

> Raconte ces événements, dans l'ordre, au passé, en une ou deux phrases chacun. N'ajoute aucun fait, aucun personnage, aucune cause. Termine sur la situation actuelle et la question « Que faites-vous ? ».

Il renvoie un plan :

```json
{
  "etapes": [
    { "seq": 388, "texte": "Vous êtes descendus dans la crypte, à la lueur d'une seule torche." },
    { "seq": 412, "texte": "Deux squelettes vous attendaient. Aldric en garde la marque." }
  ],
  "relance": "La porte vient de céder. Que faites-vous ?"
}
```

Le moteur vérifie que chaque `seq` fait partie de la sélection, puis génère la voix.

### 8.4 Contraintes

- durée : 60 à 90 secondes ;
- généré à la fin de la séance, texte et audio mis en cache ;
- bouton « passer » ;
- sous-titres répétés sur les deux longs côtés de la table ;
- en cas d'échec de la voix : animations et sous-titres seuls.

## 9. Joueurs absents et nouveaux

- **Absent :** son personnage reste au camp ou suit sans agir. Il ne peut ni mourir ni perdre d'objet.
- **Nouveau :** il entre comme un personnage rencontré en route. Le moteur lui affiche le résumé de campagne.

## 10. Cohérence sur la durée

À chaque tour, le LLM reçoit : l'état utile à la scène, le résumé de campagne, le résumé de la dernière séance et les faits liés aux personnages présents. Jamais tout l'historique. La taille et le coût restent ainsi à peu près stables, même à la trentième séance.

Une campagne est découpée en **arcs de 4 à 6 séances**, chacun avec une vraie fin.

## 11. Vie privée

- Pseudos pour les personnages ; contact facultatif, avec accord.
- Aucun enregistrement de voix conservé.
- Effacement après 12 mois sans séance (durée à valider), avec un avertissement avant si un contact existe.
- Effacement ou copie des données sur demande du groupe.
- Mineurs : règles à faire vérifier avant l'ouverture.

## 12. Ordre de réalisation

1. Journal et état en JSON, sauvegarde et reprise sur une seule table.
2. Serveur SQLite et protocole.
3. Résumé de séance.
4. Rappel en texte seul.
5. Animations par type, puis voix.
6. Copie de nuit et essai de restauration.
7. Plus tard : monde partagé entre les groupes.

## 13. C'est réussi si

- [ ] on débranche la table en plein combat et la reprise perd moins d'une minute de jeu ;
- [ ] un groupe reprend sur une autre table ;
- [ ] le rappel démarre en moins de 3 secondes et ne contient aucun fait inventé ;
- [ ] la copie hors de la salle a été restaurée au moins une fois ;
- [ ] une campagne d'essai de 10 séances reste cohérente.

## 14. Le poste du gestionnaire et les sièges

> Demande de l'utilisateur, 29/12/2026, à faire plus tard. Son message s'arrêtait au milieu d'une phrase : la liste est à compléter.

Il faut pouvoir dire quel siège correspond à quel personnage. Deux possibilités, au choix de l'utilisateur : dans le moteur de
la table, ou depuis **le poste de travail du gestionnaire de la salle**. Depuis ce poste, le gestionnaire :

1. démarre la partie pour un groupe, existant ou nouveau ;
2. indique, pour chaque siège, le joueur s'il existe déjà ;
3. sinon, choisit la fiche d'un nouveau personnage et son nom, libre ou proposé.

## 15. Un petit écran devant chaque siège

> Demande de l'utilisateur, 29/12/2026, à faire plus tard. Rien n'est fait ni essayé ; le matériel n'est pas choisi.

Devant chaque siège (8 au plus), un petit écran montre la vignette du personnage : apparence, nom, jauge et points de vie, comme
sur l'image projetée aujourd'hui. Deux pistes de l'utilisateur :

- 8 écrans reliés à une carte branchée à l'ordinateur, avec du code pour y envoyer les images ;
- 8 écrans avec chacun un ESP32, qui demandent leur image au PC de temps en temps, par le port série ou autrement.

**Proposition : la seconde, par le Wi-Fi plutôt que par le port série.** Korin n'a pas de pilote de port série USB (cherché dans
le dépôt le 29/12/2026), alors qu'il sait servir sur le réseau. L'USB ne sert qu'à l'alimentation. Le jeu tourne aussi bien sous
Korin que, plus tard, avec un serveur sur un autre système.

- `GET /sieges/{n}/vignette?v={version}` sur le serveur du jeu : l'image toute faite, à la taille de l'écran (JPEG), ou « rien de
  neuf » (304). Un ESP32 demande une à deux fois par seconde ; l'image n'est refaite et envoyée que si elle change.
- L'ESP32 ne connaît que son numéro de siège et l'adresse du serveur : la mise en page reste dans le jeu, sans reprogrammer les
  écrans. Le lien siège → personnage est celui de la section 14.
- Sans personnage : « Siège 3 ». Serveur perdu : la dernière image reste, avec un signe discret.
- Côté moteur : dessiner la vignette hors écran, la relire (`glReadPixels`) seulement quand elle change, la compresser.
- Un écran tactile pourrait en plus servir à voter oui ou non, à prendre la parole ou à la passer.

À essayer d'abord : un seul écran, et le délai entre un coup reçu et la jauge qui baisse.

### L'inventaire en icônes (idée de l'utilisateur, 29/12/2026)

Sous la vignette, une barre de petites icônes : ce que le héros a en main et porte, dans 3 ou 4 cases. **Fait sur les vignettes projetées** : l'arme en main, 4 cases de sac (une vraie
limite), et les objets de quête à part. Il reste à la montrer sur les écrans des sièges. La question était : le sac est-il
vraiment limité à ce nombre (une règle, qui oblige à se répartir les objets), ou la barre montre-t-elle les premiers et « +2 » ?

## 16. Le poste de chaque joueur, tout en USB (idée de l'utilisateur, 29/12/2026)

À faire plus tard, rien n'est essayé. Par siège : un bouton d'arcade, un écran, un micro.

- **8 boutons d'arcade** sur un encodeur USB unique : 1 port. Chaque bouton est assigné à un siège.
- **8 écrans USB** : 8 ports.
- **8 micros USB** : 8 ports.

Total 17 ports sur le hub. Ce que dit le code de Korin à cette date :

| Élément | État | À faire |
|---|---|---|
| Encodeur | celui de l'utilisateur se présente en **manette USB** (il marchait sous Circle) ; Korin a le pilote `usbgamepad` | que Grimoire lise la manette, et l'assignation bouton → siège ; à essayer |
| 8 micros | chaque micro est une entrée de `sound` (`ak_rec_open (0x200 + n)`), mais `sound` n'a que 4 entrées (`SS_IN_MAX`), `usbd` 4 flux de son à la fois (`XH_ISO_MAX`), et `usbaudio` garde le sien ouvert après la première écoute | fermer le flux quand personne n'écoute, ou relever les deux limites ; micros UAC1 |
| 8 écrans | aucun pilote de port série USB ni d'écran USB | écrire un pilote (CDC-ACM), ou l'USB pour l'alimentation et le Wi-Fi pour l'image (section 15) |
| Nombre d'appareils | `usbd` en accepte 32 par contrôleur, hubs compris ; un hub de 16 ports et plus en contient plusieurs | à compter sur le PC choisi |

- **Un seul micro ouvert à la fois**, celui du bouton pressé : moins de débit, pas de voisin transcrit, et on sait qui parle.
- **Reconnaître les sièges** : 8 micros identiques ne se distinguent que par leur prise. Un écran d'assignation : « appuyez sur
  le bouton du siège 1, puis parlez dans son micro », gardé ensuite par prise du hub.
- **Hub alimenté par le secteur**, dimensionné pour les 8 écrans.
- Essai à faire avant d'acheter en nombre : 1 encodeur, 2 micros, 1 écran.

**Décidé par l'utilisateur (29/12/2026)** : tout passe par l'USB, images comprises, avec un pilote série USB écrit pour Korin (la
proposition du Wi-Fi, section 15, est abandonnée) ; hub à alimentation externe ; un **écran de réglage** assigne à chaque siège son
bouton, son micro et son petit écran.

- **Pilote série USB** : viser la classe standard CDC-ACM (un seul pilote pour tous les appareils conformes), et des écrans à puce
  USB intégrée (ESP32-S3). Une carte à convertisseur CH340 ou CP210x demanderait un pilote propre à cette puce, et sa vitesse série
  limite l'envoi : 320 × 240 en 16 bits font 150 Ko, soit plus d'une seconde et demie à 921 600 bauds. N'envoyer que ce qui change.
- **Réglage, siège par siège** : un des petits écrans affiche « Ce siège : appuyez sur votre bouton » ; l'appui lie l'écran et le
  bouton ; puis « Parlez » lie le micro qui entend le plus fort. L'opérateur donne le numéro du siège, ou l'accepte dans l'ordre.
- **Retrouver les appareils** : un écran par son numéro de série USB s'il en a un, sinon par sa prise ; un micro par sa prise ; un
  bouton par son rang sur l'encodeur. Le réglage se garde avec la table, pas avec la partie, et peut se refaire siège par siège.
- **Ordre proposé** : 1. boutons et écran de réglage ; 2. micros (limites à 8) ; 3. pilote série et un premier écran.
