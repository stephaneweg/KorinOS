# Grimoire : le jeu de rôle de table

Une image vue du dessus, projetée sur la table. Un maître du jeu (MJ) joué par un LLM, Mistral ou Claude, raconte et joue
les personnages **à voix haute** ; les joueurs lui répondent au micro. Le moteur garde l'état, les règles et les dés : le MJ
n'agit que par des outils, et un appel impossible est refusé avec sa raison.

Le moteur (`src/apps/grimoire`) ne contient aucun jeu. Un jeu est un dossier (`games/corbeaux`) ou une archive `.grim`,
comme les `.wad` de Doom. Deux jeux, aux règles classiques à vingt faces :

- **« Le Pont aux Corbeaux »** (`corbeaux`) : une petite demi-heure, pour découvrir ;
- **« La Montagne de braise »** (`braise`) : écrite pour une heure et demie à deux heures. Un dehors enneigé de sept scènes, le
  donjon des nains (sept scènes), et l'antre du dragon Vharok ; trois niveaux, sept combats dont la plupart s'évitent, des
  alliés, et trois belles fins (le tuer, l'endormir, faire la paix). Un groupe battu est secouru une fois.

## Jouer

1. Lancer Grimoire une fois : il écrit `HOME:/grimoire/config.ini`.
2. Y mettre `mistral_key` (le MJ, sa voix, l'écoute), et `claude_key` avec `brain = claude` pour Claude. **La clé Mistral
   sert dans tous les cas** à la voix et à l'écoute. Au lancement suivant, les clés passent dans le coffre à secrets et
   quittent le fichier.
3. Choisir les héros dans l'ordre des joueurs (1 à 8 ; « Corbeaux » en propose six).

| Touche | |
|---|---|
| Espace (maintenu) | parler ; relâcher pour envoyer |
| Tab | passer son tour de parole (ou s'abstenir, pendant un vote) |
| O, N | voter oui ou non |
| 1 à 8 | donner la parole à un autre joueur |
| clic sur la table | le héros qui a la parole y va, seul |
| Entrée | écrire au lieu de parler |
| flèches | mener le groupe à la scène voisine, sans vote : la table a déjà décidé |
| R | réessayer après une panne |
| I | les sacs : ce que chacun a en main et porte |
| F2 | la mire du projecteur (flèches : la marge) |
| F9, Échap | plein écran, pause |

**La vue** est du dessus, presque à la verticale, en perspective : la table projetée se lit de tous les côtés, et chaque héros
porte le numéro de son joueur. Pause > « Vue » passe à la vue du dessus à plat (orthographique), puis à la vue inclinée. Dans `config.ini`, `view` est l'angle (85 ; de 70 à 88
du dessus, en dessous inclinée et sans perspective) et `fov` la force de la perspective en degrés (38 ; 10 à peine, 60 beaucoup, 0 à plat).

Le micro est **ignoré tant que le MJ parle** ou réfléchit. Un appui de moins de 0,3 s ne compte pas ; à 20 s
l'enregistrement part tout seul. Le son n'est gardé nulle part. Le micro USB du Pi doit être de classe UAC1.

### La parole, les votes, la place de chacun

Le moteur tient ces trois choses (`party.cpp`), parce qu'un petit modèle s'adresse toujours au même et oublie qui a dit oui.

- **Chacun à tour de rôle.** Hors combat, la parole va à celui que nomme la dernière question du MJ, sinon à celui qui attend
  depuis le plus longtemps ; jamais deux fois de suite au même. Si le MJ finit sans interroger personne, le moteur pose la
  question : « Et toi, Mira, que fais-tu ? ». Un joueur peut toujours prendre la parole avec sa touche : l'autre reste le suivant.
- **Ce qui engage le groupe se vote** : changer de scène, entrer ou descendre quelque part, et toute proposition (« je propose
  de… », « et si on… », « on devrait… »). L'auteur compte pour un oui, les autres répondent à tour de rôle ; il faut plus de oui
  que de non, l'égalité rejette. Un oui ou un non clair est compté sans appeler le MJ ; une question ou une hésitation va au
  MJ, qui répond et redemande. À la dernière voix, le moteur fait lui-même le départ voté, et le MJ raconte. Pas de vote en
  combat, ni quand un joueur attaque : c'est son geste.
- **Chaque héros se déplace seul** dans la scène, vers un objet, un personnage, une case ou un élément du décor (« je vais me
  mettre derrière le pilier »). Les autres ne bougent pas ; un compagnon s'écarte s'il occupe la seule place. Une action sur un
  objet n'y amène que son auteur, et lui seul déclenche les pièges du chemin. Le groupe se rassemble au changement de scène.

**Claude Code** (`brain = claude-code`) mène la partie avec le compte Claude de l'utilisateur, sans clé d'API : il faut le
paquet `claude-code`, et avoir tapé `claude` une fois dans un terminal pour se connecter. Le bouton « Maître du jeu » de l'écran
titre passe d'un MJ possible à l'autre. `claude_code_model` vaut `opus` (ou `sonnet`, `haiku`) ; `claude_effort` compte aussi.
La clé Mistral reste nécessaire pour la voix et l'écoute.

**La voix du MJ** se choisit dans la pause (Échap), avec un essai : celle du jeu (Baptiste, choisi par l'utilisateur), Julien,
Marie (`fr_marie`, la seule qui change de ton), une autre Marie, Manon, Léa, Camille (`narrator` dans `config.ini`). Le MJ et son modèle sont écrits en bas de la pause et
dans le journal de la partie.

**Les imitations** (`mimic.cpp`) : Voxtral ne suit pas de consigne de jeu (il la refuse, ou la lit). Le moteur transforme donc
lui-même la voix du MJ quand un personnage parle : grave, rauque, aigu, enfant, jeune, femme, douce, vieille, vieux, caverneux,
géant, pierre. Le jeu la choisit par `"mimic"` (personnage d'une zone, ou monstre de `rules.json`) ; pour les autres, le MJ la donne
à l'outil `parler` (`imitation`), et elle reste au personnage. Le réglage `mimic` (pause, « Personnages ») : 1, le MJ imite tout le
monde ; 2, la voix `woman` (`fr_marie`) fait les femmes et les enfants ; 0, chacun a sa `voice`.

**Les cases** : chaque vignette montre en icônes l'arme en main, puis le sac. `"bag": 4` (`rules.json`, 0 : sans limite) en fixe les
cases ; le même objet en double tient sur une, et un objet `"quest": true` n'en prend pas (cadre bleu). Un objet trouvé avec un sac
plein va à un compagnon qui a de la place ; si tous sont pleins, il est pris quand même (case rouge), pour ne jamais bloquer
l'histoire. `donner_objet` (avec `contre` pour un échange) refuse un sac plein, `jeter_objet` fait de la place, sauf pour l'arme en
main et la quête. L'icône est un modèle de `models.pak` : `"icon": "i_potion"` (à la fin des `models.py`, `frame_icons` les cadre).

**Les sacs** : le moteur tient ce que chacun a en main et porte ; `has.objet` est vrai si un seul du groupe l'a. Le MJ reçoit les sacs
à chaque parole, les relit par l'outil `inventaire`, et un refus lié à un objet dit qui l'a (`World::owns`).

Sans clé, « le conteur » mène la partie : pas de voix, il comprend quelques mots (aller, ouvrir, fouiller, parler, attaquer).

`HOME:/grimoire/<jeu>.log` garde les répliques, le délai du premier son et, à la fin, les jetons, les secondes de son et le
coût. Le coût demande les prix (`price_*` de `config.ini`) : ils sont à 0, aucun prix n'est écrit d'avance.

### Essayer sur Korin PC

Construire (`sh tools/pc/apps.sh grimoire`, après OpenSSL et le GlKit du PC : [CONSTRUIRE.md](CONSTRUIRE.md)), puis installer
l'app ou son paquet : `pkg add grimoire`, ou `pkg add` suivi du fichier `.opk`. Lancer Grimoire une fois, le quitter, écrire la clé dans
`HOME:/grimoire/config.ini` (`mistral_key = …`), relancer, choisir « La Montagne de braise ».

### Les modèles de Mistral

`mistral_model` est une liste : si le compte refuse le premier (429, 403, 404), le suivant prend le relais. Par défaut
`mistral-small-latest, voxtral-small-latest` pour le MJ, `voxtral-mini-tts-3-1` pour la voix, `voxtral-mini-latest` pour
l'écoute. Une voix est un nom à émotions (`fr_marie`, complété en `fr_marie_sad`…) ou un numéro (`voice_3161`).

## Ce que retient le MJ

Pas les transcriptions. La conversation vit cinq minutes au plus ; ensuite elle repart d'un **condensé** : l'état du jeu,
les statistiques de chaque joueur, les décisions et les observations que le MJ a notées par l'outil `noter` (40 notes au
plus), et les deux dernières minutes et demie. La sauvegarde, après chaque tour, contient le même état.

## Faire un jeu

```
games/monjeu/
  game.json          titre, consignes du MJ, départ, objectifs, fins, effets, lumières, légende des cartes
  rules.json         expressions des règles, héros, monstres, objets, sorts
  areas/*.json       les zones : une grille de scènes, leurs cartes, leurs habitants
  assets/models.pak  les modèles et les animations (models.py et palette.py, leurs sources)
```

```sh
KENNEY_KITS=~/kits python3 tools/grimoire/pack.py games/monjeu      # les modèles
python3 tools/grimoire/mkgame.py games/monjeu monjeu.grim           # l'archive, à poser dans HOME:/grimoire/games
grimoire --game monjeu.grim --mod variante/                         # un mod ne contient que les fichiers qu'il remplace
```

`"decor"` de `game.json` donne un nom à ce qui n'est pas un objet du jeu : le début d'un nom de modèle ou de sol, et le mot que
diront les joueurs (`"snowrock": "rocher"`). Un héros peut alors s'y placer.

Les fichiers JSON admettent les commentaires `//`. `grimoire --selftest --game X` vérifie un jeu : modèles, armes, sorts et
monstres cités existent, chaque scène a une place pour tous les héros.

### Les scènes

`grid` range les scènes d'une zone (64 × 62 cases au plus) ; en sortant de l'une, la vue défile vers sa voisine. Chaque
scène a `name`, `description` (ce que voient les joueurs), `gm` (ce que seul le MJ sait), `map`, `props`, `objects`,
`actors`, `zones`, `light`, et peut se fermer par `when` et `blocked`. `border` : ce qui entoure la zone. Dans la légende,
`block` arrête la marche, `see` laisse passer le regard, `jitter` décale, `cut` abaisse un mur qui cacherait le sol.

Les `actions` d'un objet ou d'un personnage (`on`) sont ce que le MJ peut appeler par `interagir` :

```json
"on": { "crocheter": { "once": false, "when": "not open.coffre", "refuse": "C'est déjà ouvert.",
	"do": [{ "test": "crochetage", "dc": 14, "why": "Crocheter", "pass": [{ "open": "coffre" }], "fail": [{ "hurt": "1d4" }] }] } }
```

### Les effets (`do`)

| Effet | |
|---|---|
| `tell` | ce que le MJ apprend, et raconte avec ses mots |
| `flag`, `value` | un fait de l'histoire |
| `give`, `take` | un objet |
| `open`, `close`, `show`, `remove`, `reveal` | un objet, un personnage, une zone |
| `side`, `to` | change de camp (`foes`, `neutral`, `heroes`) |
| `spawn`, `count` | fait apparaître des monstres (`count` : une expression, avec `players`) |
| `dismiss` | fait partir tous les monstres d'une sorte |
| `level` | tout le groupe passe à ce niveau (`levels` des héros, dans `rules.json`) |
| `rest` + `revive` | un repos ; avec `revive`, les morts reviennent |
| `wield` | un objet devient l'arme de la cible, et se voit dans sa main |
| `armor` | change l'armure de la cible |
| `anim` | joue une animation |
| `hurt` + `type`, `heal`, `rest`, `condition`, `cure` | |
| `test`, `dc`, `why`, `pass`, `fail` | un jet, et ses deux suites |
| `goto` | une autre scène, une autre zone |
| `combat`, `end` + `text` | commence un combat, finit la partie |
| `fx`, `sound`, `light`, `say` + `by` | |

Une condition (`when`) lit les faits et `has.objet`, `dead.personnage`, `open.objet`, `combat`, `players`, `foes`, `hp.personnage` (en
pour cent), `in.scene`, `minutes`. `to` choisit la cible : un id, `all`, `who`, ou `seen` (les héros que voit celui qui agit, à
`range` cases au plus ; un pilier abrite).
`tools` de `game.json` ajoute un outil au MJ (dans « Corbeaux » : `rendre_la_paix`). `effects` et `lights` se décrivent en
quelques nombres.

### Les monstres et le boss

Dans `rules.json` : `hp` peut être une expression (`"20 + 10 * players"`), `big` élargit le monstre (1 : trois cases sur
trois), `attacks` est son nombre de coups, `steady` les états qui ne le prennent pas. `turns` lui donne des manches spéciales
(`every`, `from`, `when`, `do` ; `instead: false` s'il attaque quand même) et `hurt` ce qui arrive une fois sous une part de
ses forces (`below`). Vharok inspire à la deuxième manche et souffle à la troisième : la table a un tour pour s'abriter.

### Aider le MJ, et s'en méfier

Un petit modèle oublie, en dit trop ou se trompe. Ce que le jeu et le moteur font pour lui :

- `secrets`, d'une scène ou du jeu (`{ "when", "text" }`), ne lui donne l'intrigue qu'à mesure : ce qu'il ne sait pas, il ne
  peut pas le dire trop tôt ; avec `minutes`, il reçoit aussi des consignes de rythme ;
- après une parole de joueur, il doit appeler au moins un outil, et voit la liste des actions possibles ici (Mistral) ;
- la première fois qu'il fait parler un personnage, le moteur lui rend ce que ce personnage sait (`on.parler`) ;
- son ton (un animateur chaleureux, parfois drôle, sobre devant un deuil) est dans les consignes communes à tous les jeux, et
  rappelé à côté de chaque parole de joueur ; le `gm` de `game.json` y ajoute le ton propre au jeu ;
- il ne peut pas retirer de points de vie en combat (les outils les ont comptés) ; ailleurs, une blessure par parole, sans mettre
  à terre ; le tour d'un héros qui a agi finit dès qu'un autre joueur parle ; après cinq séries d'outils sans un mot, il doit raconter (Mistral) ;
- `words` et `without`, sur une action, cherchent des mots dans la parole du joueur : une énigme se juge là, pas chez le MJ ;
- le nom du personnage, les apartés et les redites ne sont pas lus à voix haute ; un appel d'outil écrit dans le texte est
  exécuté au lieu d'être lu.

### Les modèles

`models.py` d'un jeu peut reprendre celui d'un autre. Dans `palette.py`, `ALIAS` donne un autre nom à une couleur ; dans `models.py`,
`ONLY_USED` ne garde que ceux que citent les fichiers du jeu.

## Le code

| Fichier | |
|---|---|
| `core` | les fichiers empilés, les expressions, les dés |
| `world`, `tools` | l'état, les règles, le combat ; les outils du MJ et leurs refus |
| `master`, `net` | Mistral, Claude, le conteur ; HTTPS et flux SSE |
| `talker.h`, `claudecode` | ce que les LLM ont en commun ; Claude Code : `claude -p` en stream-json, lancé par le jeu, qui lui sert ses outils par MCP (serveur `sdk`, par les tubes : ni port, ni fichiers, ni shell) |
| `voice` | la synthèse et la transcription (Mistral) |
| `stage` | la scène en 3D, qui joue les événements dans l'ordre |
| `game` | le tour de parole, l'écran titre, les fiches, les sous-titres |
| `gfx`, `ui`, `main` | ceux de Korinville, inclus |

## Essayer sans Korin

```sh
sh tools/grimoire/host.sh
echo selftest | build/grimoire/host 640 360 src/apps/grimoire/data /tmp/parties games/corbeaux
python3 tools/grimoire/mock.py 8911      # un faux Mistral et un faux Claude, stricts sur ce qu'ils reçoivent
```

## État au 29/12/2026

Vérifié sur le banc Linux : les règles, les refus, la sauvegarde ; « Corbeaux » jusqu'à ses deux fins ; « Braise » jouée 40 fois
par des joueurs automatiques, de deux à six, jusqu'à ses quatre issues (`BALANCE=1` les raconte) ; les échanges avec le faux
Mistral et le faux Claude. L'application se construit et se lie pour le Pi et pour le PC.

Essayé avec le vrai Mistral (voxtral-small pour le MJ, voix de Marie et des personnages), en écrivant les paroles des joueurs :
premier son en 2 à 4 s le plus souvent, 15 s quand un combat s'ouvre ; 5 500 à 6 600 jetons lus par appel, dont les trois quarts
en cache. **Un compte gratuit limité à 50 000 jetons par minute laisse 7 à 9 appels par minute**, juste assez pour une table calme.

Le filtre de contenu de Mistral refuse parfois de dire une phrase innocente (« Vous n'avez pas le droit d'être ici. ») : elle
s'affiche alors sans être dite, et la partie continue.

**Pas vérifié** :

- le Pi : rien n'y a tourné. Sur un PC sous Korin, le conteur, la voix et le micro marchent ; les images par seconde, le coffre à
  secrets et la perte du GPU n'y ont pas été mesurés ;
- la durée de « Braise » avec de vrais joueurs (elle est estimée), et la partie entière avec le vrai MJ ;
- `mistral-small` : le compte d'essai le refuse (0 requête par minute) ;
- Claude Code dans Korin même (essayé avec le vrai Claude sur le banc Linux seulement) ;
- Claude par son API et une clé ; `claude-opus-5-6` demande un compte qui accepte 30 jours de conservation des données, sinon
  `claude-opus-5-5`.

Reste à faire : une icône, l'anglais, le plein écran d'office sur le projecteur, et les campagnes sur plusieurs séances avec
leur serveur et leur « Précédemment… » ([étude](etude/GRIMOIRE-CAMPAGNES.md)).
