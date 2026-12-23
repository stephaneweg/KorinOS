# Manuscrit : l'atelier du roman

Commencé le 23/12/2026. L'app est `src/apps/manuscript` ; les maquettes, `docs/maquettes/manuscrit/maquettes.html`.

## 1. Décisions

* L'utilisateur : un outil de rédaction de roman, qui importe des fichiers `.md`, avec **un copilote IA comme dans Koton et
  KorinStudio**, qui a accès au manuscrit ouvert et à qui l'on **référence des passages** pour demander des modifications, des relectures.
* Proposé et retenu faute d'avis contraire : le nom, Literata pour le texte (OFL, dans l'app : `data/fonts`), un fichier par
  scène dans un dossier lisible, `.md` et `.txt` d'abord (`.docx` et `.odt` ensuite).

## 2. Le dossier d'un roman

`HOME:/documents/manuscript/<nom>/` (format en tête de `novel.h`) : `novel.md` (titre, auteur, plan : `# Partie`, `## Chapitre`,
`- [Scène](scenes/0007-la-cle.md)`), `scenes/`, `characters/`, `places/`, `removed/`. Une scène a un en-tête (titre, état, résumé,
personnages, lieu, moment, note, remarques), puis son texte. Son numéro ne change jamais.

Un **tome** est une suite de parties : la première porte `**Book: Titre**` avant son `# Partie` (`Part::opens`, `Part::book`) ; une
version plus ancienne ignore cette ligne. Dès qu'il y en a un, la première partie du roman en ouvre un. Les chapitres se comptent dans
chaque tome à l'écran (`chapter_shown`), dans tout le roman pour les fonctions et les outils du copilote.

* Enregistré deux secondes après un changement ; seuls les fichiers changés sont écrits, à côté puis renommés, le plan en dernier.
* Rien n'est effacé : une scène supprimée va dans `removed/`, et la version d'un fichier changé par un autre programme aussi (`other-…`).
* Une scène que le plan cite et qui ne se lit pas arrête l'ouverture (sinon l'enregistrement suivant perdrait son texte).

## 3. Le code

| Fichier | Rôle |
|---|---|
| `novel` `md` `import` `page` `tools` | le modèle et le dossier, une ligne de Markdown lue et écrite, l'import, la mise en lignes et le curseur, les outils du copilote : **sans UIKit** |
| `main` `write` `side` `home` | la fenêtre et les commandes, la page et le plan, la scène et le copilote, l'accueil et l'import |
| `cards` | le plan en fiches (§5) |
| `git` `origin` `repo` | le dépôt git (§6) : le travail et les fichiers d'origine, sans UIKit ; les dialogues |
| `read` | le mode lecture (§7) |
| `src/lib/copilot/claude` | la conversation avec Claude Code, réutilisable par une autre app (`copilot::Host` : nom, consignes, outils) |

Le banc : `sh tools/manuscript/check.sh` (sous ASan, avec un faux `claude`, `fake_claude.py`) ; les textes anglais manquants :
`python3 -I tools/manuscript/strings.py`.

### La page mise en forme

L'utilisateur ne veut jamais voir de Markdown en écrivant (23/12/2026) : `Page` garde le texte seul, un octet de style par octet et un
genre par paragraphe (`Block`), et refait `Page::md` à chaque changement. C'est `md` que gardent la scène, les remarques, les recherches
et le copilote : `md_at` et `at_md` passent d'une place à l'autre.

* Un paragraphe que l'on ne touche pas garde sa source au signe près ; seules les listes voisines d'un changement sont renumérotées.
* Une espace n'a que le style commun à ses deux voisins (`even_spaces`) : « `** mot**` » ne serait pas du gras.
* `write_line` échappe ce qui aurait l'air d'une marque ; le banc vérifie au hasard que relire `md` redonne la même page.
* Le retrait d'un texte simple est une citation (`>`) : Markdown n'en a pas d'autre. Un intertitre neuf est un `####`.

## 4. Le copilote

* Le protocole de Koton : un `claude -p` en stream-json par conversation, sans aucun outil à lui ; les outils `mcp__manuscript__*`
  sont servis par l'app sur ses tubes. Ni fichiers, ni shell.
* Une référence garde le texte du passage et sa place : elle le retrouve quand le texte bouge, et le dit quand il a changé. Le
  message part avec un bloc `[References]` (scène, paragraphe, texte exact) et la scène ouverte.
* Il ne réécrit que sur demande ; sinon il répond ou accroche des **remarques** (`add_remark`). `replace_text` exige un passage présent
  une seule fois. Un outil refusé ne laisse rien derrière lui.
* Un message, une étape d'annulation. Les passages changés restent teintés jusqu'au message suivant.

### L'entretien (`interview.cpp`, `asking.cpp`, 1.5.0)

Le copilote interroge l'auteur, une question à la fois, par l'outil `ask_question` (la question, des réponses à cliquer).

* **Quatre phases** (`Tools::phase`) : hors entretien, questions, bilan, rangement. Pendant les questions et le bilan, `Tools::call` refuse tout
  outil qui change le roman ; au rangement, seuls `set_person`, `set_place`, `update_scene` et `add_remark` passent. C'est l'app qui
  verrouille, pas la consigne.
* **Le journal** : `interviews/0001-sujet.md`, écrit à chaque question et à chaque réponse. Claude Code ne garde pas la conversation : à la
  reprise, le message emporte ce qui a déjà été dit (`interview_prompt`). `get_interviews` le relit plus tard.
* Une question posée sans l'outil est reconnue à la fin du message (un « ? ») et entre au journal, sans boutons.

## 5. Le plan en fiches

L'onglet « Fiches » (F5) prend la place de la page : une rangée par chapitre (qui passe à la ligne), une fiche par scène, avec son
résumé, sinon ses premiers mots. Choisir une fiche ouvre la scène dans les volets de droite ; double clic ou Entrée va au texte.

* À la souris : une fiche (`move_scene`) ou un chapitre pris par son titre (`move_chapter`, d'une partie à l'autre aussi). Un trait
  montre la place, une étiquette la dit, le bord de la vue fait défiler. La place se calcule sur le vrai plan, même filtré.
* Chaque vue garde son volet de droite (`App::otherSide`). Un passage à montrer (recherche, copilote) ramène à la page.

## 6. L'import d'un dossier, et le dépôt git

`list_folder` descend dans les sous-dossiers, dans l'ordre naturel (« Livre IX » après « Livre V »). Chaque niveau de dossiers a une règle
(tome, partie, chapitre, rien), devinée d'après les noms, et chaque fichier un usage : roman, personnage, lieu, laissé de côté.

* `git.cpp` lance `/bin/git` dans un fil. Envoyer : commit des seuls fichiers du roman (sans `removed/`), `fetch`, fusion, `push`.
  Récupérer : pareil sans le `push`. Une fusion en conflit, ou qui donne un roman illisible, est défaite.
* Un dépôt de chapitres est copié dans `HOME:/documents/manuscript`, et le roman va dans son dossier `manuscript/`  : les fichiers
  d'origine ne changent que quand on publie (ci-dessous).
* Le compte : celui que git garde ; sinon un dialogue, et git relance l'app elle-même (`GIT_ASKPASS`) pour lire la réponse. Jamais le
  mot de passe dans une adresse ni dans un message. HTTPS seulement.
* Essai : `python3 -I tools/git/serve.py <dossier> <port> [nom:mot de passe]`, vu de QEMU en `http://10.0.2.2:<port>/`.

### Publier : les changements retournent dans les fichiers d'origine (`origin.*`)

* Chaque scène retient son fichier (`source:`), le roman retient les réglages de l'import (`import:`). `read_origin` relit les
  fichiers avec eux ; `to_files` compare paragraphe par paragraphe et ne réécrit que ceux qui ont changé (le reste du fichier garde
  ses octets : fins de ligne, puces, images). Scène neuve : dans le fichier de sa voisine ; chapitre neuf : son fichier.
* L'ordre : récupérer (fusion git), `take_files` (ce que le dépôt a changé entre dans le roman, à trois côtés ; un paragraphe changé
  des deux côtés garde la version du roman, l'autre en remarque), puis `to_files`, un commit de ces seuls fichiers, l'envoi. Un envoi
  refusé défait le commit local ; si le dépôt a bougé entre-temps (`GW_AGAIN`), on reprend.
* Le dossier `manuscript/` n'est envoyé que si on le demande, ou s'il est déjà suivi par le dépôt.
* Roman importé avant la 1.4 : `link_sources` retrouve le fichier de chaque scène par son texte.
* Limite : l'ordre des chapitres dans le dépôt vient du nom des fichiers ; publier ne les renomme pas.

## 7. Le mode lecture (`read.cpp`)

Un chapitre à la fois, coupé en pages de lignes entières ; une ou deux colonnes selon la largeur, texte justifié par `draw_row`
(`write.cpp`), que la page d'écriture emploie aussi. Tourner la page fait suivre la scène ouverte : en sortir ramène à cet endroit.

## 8. Reste à faire

1. L'écran Personnages et lieux (aujourd'hui deux dialogues), le rappel sur un nom.
2. Réviser : les remarques de tout le roman, les versions.
3. Exporter en docx, pdf, epub (`docx.h`, `odt.h`, `pdfwrite.h` de Letters) ; aujourd'hui, un seul `.md`. Importer docx et odt.
4. Voir la fin de la scène précédente au-dessus du texte ; joindre des fichiers au copilote.
5. Koton pourrait passer à `src/lib/copilot`.
