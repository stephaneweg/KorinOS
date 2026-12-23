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

* Enregistré deux secondes après un changement ; seuls les fichiers changés sont écrits, à côté puis renommés, le plan en dernier.
* Rien n'est effacé : une scène supprimée va dans `removed/`, et la version d'un fichier changé par un autre programme aussi (`other-…`).
* Une scène que le plan cite et qui ne se lit pas arrête l'ouverture (sinon l'enregistrement suivant perdrait son texte).

## 3. Le code

| Fichier | Rôle |
|---|---|
| `novel` `import` `page` `tools` | le modèle et le dossier, l'import, la mise en lignes et le curseur, les outils du copilote : **sans UIKit** |
| `main` `write` `side` `home` | la fenêtre et les commandes, la page et le plan, la scène et le copilote, l'accueil et l'import |
| `cards` | le plan en fiches (§5) |
| `src/lib/copilot/claude` | la conversation avec Claude Code, réutilisable par une autre app (`copilot::Host` : nom, consignes, outils) |

Le banc : `sh tools/manuscript/check.sh` (sous ASan, avec un faux `claude`, `fake_claude.py`) ; les textes anglais manquants :
`python3 -I tools/manuscript/strings.py`.

## 4. Le copilote

* Le protocole de Koton : un `claude -p` en stream-json par conversation, sans aucun outil à lui ; les outils `mcp__manuscript__*`
  sont servis par l'app sur ses tubes. Ni fichiers, ni shell.
* Une référence garde le texte du passage et sa place : elle le retrouve quand le texte bouge, et le dit quand il a changé. Le
  message part avec un bloc `[References]` (scène, paragraphe, texte exact) et la scène ouverte.
* Il ne réécrit que sur demande ; sinon il répond ou accroche des **remarques** (`add_remark`). `replace_text` exige un passage présent
  une seule fois. Un outil refusé ne laisse rien derrière lui.
* Un message, une étape d'annulation. Les passages changés restent teintés jusqu'au message suivant.

## 5. Le plan en fiches

L'onglet « Fiches » (F5) prend la place de la page : une rangée par chapitre (qui passe à la ligne), une fiche par scène, avec son
résumé, sinon ses premiers mots. Choisir une fiche ouvre la scène dans les volets de droite ; double clic ou Entrée va au texte.

* À la souris : une fiche (`move_scene`) ou un chapitre pris par son titre (`move_chapter`, d'une partie à l'autre aussi). Un trait
  montre la place, une étiquette la dit, le bord de la vue fait défiler. La place se calcule sur le vrai plan, même filtré.
* Chaque vue garde son volet de droite (`App::otherSide`). Un passage à montrer (recherche, copilote) ramène à la page.

## 6. Reste à faire

1. L'écran Personnages et lieux (aujourd'hui deux dialogues), le rappel sur un nom.
2. Réviser : les remarques de tout le roman, les versions (git).
3. Exporter en docx, pdf, epub (`docx.h`, `odt.h`, `pdfwrite.h` de Letters) ; aujourd'hui, un seul `.md`. Importer docx et odt.
4. Voir la fin de la scène précédente au-dessus du texte ; joindre des fichiers au copilote.
5. Koton pourrait passer à `src/lib/copilot`.
