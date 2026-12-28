# Grimoire : le jeu de rôle de table

Une image vue du dessus, projetée sur la table. Un maître du jeu (MJ) joué par un LLM, Mistral ou Claude, raconte et joue
les personnages **à voix haute** ; les joueurs lui répondent au micro. Le moteur garde l'état, les règles et les dés : le MJ
n'agit que par des outils, et un appel impossible est refusé avec sa raison.

Le moteur (`src/apps/grimoire`) ne contient aucun jeu. Un jeu est un dossier (`games/corbeaux`) ou une archive `.grim`,
comme les `.wad` de Doom. Le premier est « Le Pont aux Corbeaux », une petite demi-heure, règles classiques à vingt faces.

## Jouer

1. Lancer Grimoire une fois : il écrit `HOME:/grimoire/config.ini`.
2. Y mettre `mistral_key` (le MJ, sa voix, l'écoute), et `claude_key` avec `brain = claude` pour Claude. **La clé Mistral
   sert dans tous les cas** à la voix et à l'écoute. Au lancement suivant, les clés passent dans le coffre à secrets et
   quittent le fichier.
3. Choisir les héros dans l'ordre des joueurs (1 à 8 ; « Corbeaux » en propose six).

| Touche | |
|---|---|
| Espace (maintenu) | parler ; relâcher pour envoyer |
| 1 à 8 | changer de joueur |
| Entrée | écrire au lieu de parler |
| flèches | mener le groupe à la scène voisine |
| R | réessayer après une panne |
| F2 | la mire du projecteur (flèches : la marge) |
| F9, Échap | plein écran, pause |

Le micro est **ignoré tant que le MJ parle** ou réfléchit. Un appui de moins de 0,3 s ne compte pas ; à 20 s
l'enregistrement part tout seul. Le son n'est gardé nulle part. Le micro USB du Pi doit être de classe UAC1.

Sans clé, « le conteur » mène la partie : pas de voix, il comprend quelques mots (aller, ouvrir, fouiller, parler, attaquer).

`HOME:/grimoire/<jeu>.log` garde les répliques, le délai du premier son et, à la fin, les jetons, les secondes de son et le
coût. Le coût demande les prix (`price_*` de `config.ini`) : ils sont à 0, aucun prix n'est écrit d'avance.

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
| `spawn` | fait apparaître un monstre |
| `hurt` + `type`, `heal`, `rest`, `condition`, `cure` | |
| `test`, `dc`, `why`, `pass`, `fail` | un jet, et ses deux suites |
| `goto` | une autre scène, une autre zone |
| `combat`, `end` + `text` | commence un combat, finit la partie |
| `fx`, `sound`, `light`, `say` + `by` | |

Une condition (`when`) lit les faits et `has.objet`, `dead.personnage`, `open.objet`, `combat`, `players`, `foes`.
`tools` de `game.json` ajoute un outil au MJ (dans « Corbeaux » : `rendre_la_paix`). `effects` et `lights` se décrivent en
quelques nombres.

## Le code

| Fichier | |
|---|---|
| `core` | les fichiers empilés, les expressions, les dés |
| `world`, `tools` | l'état, les règles, le combat ; les outils du MJ et leurs refus |
| `master`, `net` | Mistral, Claude, le conteur ; HTTPS et flux SSE |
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

## État au 28/12/2026

Vérifié sur le banc Linux : les règles, les refus, la sauvegarde, l'histoire jusqu'à ses deux fins, et les échanges avec le
faux Mistral et le faux Claude (outils, panne et reprise, voix, micro, coupure à 20 s, condensé après cinq minutes).
L'application se compile et se lie pour le Pi ; pour le PC, elle se compile (l'édition de liens demande le GlKit du PC).

**Pas vérifié** :

- rien n'a tourné sous Korin : ni les images par seconde, ni un vrai micro, ni le coffre à secrets, ni un GPU perdu ;
- aucun vrai service : ni la qualité du MJ, ni les 3 s avant le premier son, ni le prix ;
- les noms de modèles de Mistral de `config.ini` (`mistral-large-latest`, `voxtral-mini-tts-3-0`, `voxtral-mini-latest`) et
  les voix `fr_marie_*` viennent de la note de conception : à corriger dans `config.ini` ou `game.json` s'ils sont refusés ;
- `claude-opus-5-6` demande un compte qui accepte 30 jours de conservation des données ; sinon, `claude-opus-5-5`.

Reste à faire : une icône, l'anglais, le plein écran d'office sur le projecteur.
