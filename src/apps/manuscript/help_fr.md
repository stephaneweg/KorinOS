# Manuscrit

L'atelier du roman : le plan à gauche, le texte au centre, la scène ou le copilote à droite.

## Commencer

- **Nouveau roman** crée une page blanche ; **Importer** prend un fichier `.md` ou `.txt`, ou un dossier avec un fichier par chapitre.
- Avant l'import, chaque genre de ligne (`#`, `##`, `###`, `***`...) reçoit un rôle, que l'on change à droite. Vos fichiers ne sont que lus.
- Un roman est un dossier de `HOME:/documents/manuscript` : un fichier Markdown par scène, le plan dans `novel.md`. Il s'enregistre tout seul.

## Écrire

- `*italique*` et `**gras**` (Ctrl+I, Ctrl+B) ; les marques ne se voient que dans le paragraphe où l'on est. `-- ` en tête de ligne donne le tiret de dialogue.
- Ctrl+Entrée : nouvelle scène. Alt+Haut, Alt+Bas : scène précédente, suivante. F9 : seulement le texte. Ctrl+F : chercher dans tout le roman.
- Clic droit sur une scène, un chapitre ou une partie du plan : renommer, déplacer, ajouter.
- La bande du bas est le roman vu par la tranche : un bloc par scène, plein quand elle est relue, vide quand elle reste à écrire.

## Le copilote

- Sélectionnez un passage, puis **Référencer au copilote** (Ctrl+L) ; plusieurs passages, des scènes ou des chapitres se joignent au même message.
- Demandez une correction, une reprise, un avis. Il ne change le texte que si vous le demandez ; sinon il répond, ou laisse des remarques.
- Ctrl+Z annule d'un coup tout ce qu'un message a changé.
- Il utilise Claude Code (le paquet `claude-code`) et votre compte : connectez-vous une fois en tapant `claude` dans un terminal. Ce qu'il lit du roman est envoyé à Claude.

## Le plan en fiches

- **Fiches** (F5) montre tout le roman : une rangée par chapitre, une fiche par scène, avec son résumé ou ses premiers mots.
- Prenez une fiche et posez-la ailleurs : un trait montre où elle ira. Un chapitre se prend par son numéro ou son titre. Échap abandonne, Ctrl+Z remet en place.
- Double clic ou Entrée : ouvrir le texte. Flèches : passer d'une fiche à l'autre. Alt+Gauche, Alt+Droite : déplacer la fiche. Suppr : supprimer la scène.
- Les listes du haut ne montrent que les scènes à écrire, ou celles d'un personnage.
