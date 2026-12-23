# Manuscrit

L'atelier du roman : le plan à gauche, le texte au centre, la scène ou le copilote à droite.

## Commencer

- **Nouveau roman** crée une page blanche ; **Importer** prend un fichier `.md` ou `.txt`, un dossier avec ses sous-dossiers, ou un dépôt git.
- Avant l'import, chaque genre de ligne (`#`, `##`, `###`, `***`...) reçoit un rôle, que l'on change à droite. Vos fichiers ne sont que lus.
- Un roman est un dossier de `HOME:/documents/manuscript` : un fichier Markdown par scène, le plan dans `novel.md`. Il s'enregistre tout seul.

## Écrire

- `*italique*` et `**gras**` (Ctrl+I, Ctrl+B) ; les marques ne se voient que dans le paragraphe où l'on est. `-- ` en tête de ligne donne le tiret de dialogue.
- Ctrl+Entrée : nouvelle scène. Alt+Haut, Alt+Bas : scène précédente, suivante. F9 : seulement le texte. Ctrl+F : chercher dans tout le roman.
- Clic droit sur une scène, un chapitre ou une partie du plan : renommer, déplacer, ajouter.
- La bande du bas est le roman vu par la tranche : un bloc par scène, plein quand elle est relue, vide quand elle reste à écrire.

## Les tomes

- Un roman peut avoir plusieurs tomes : **Roman, Nouveau tome**, ou clic droit sur un chapitre, puis **Commencer un tome ici**. Les chapitres se comptent dans chaque tome.
- Le plan ouvre le tome où l'on écrit ; un clic sur un autre y va. Clic droit sur un tome : renommer, déplacer, réunir au précédent.
- À l'import d'un dossier, chaque sous-dossier devient un tome, une partie ou un chapitre, au choix. Ceux des personnages et des lieux donnent des fiches ; notes et README sont laissés de côté. Le choix se change au bout de la ligne de chaque fichier.

## Le dépôt git

- **Fichier, Importer depuis un dépôt git** copie le dépôt. Si vos chapitres y sont, le roman va dans son dossier `manuscript` : vos fichiers d'origine ne changent pas.
- **Dépôt git** (Ctrl+G) : **Envoyer** enregistre une version et l'envoie, après avoir pris ce qui a changé ailleurs ; **Récupérer** prend seulement. Pour un roman qui n'a pas de dépôt, créez-en un vide sur votre serveur et collez son adresse.
- Le même passage changé des deux côtés : rien n'est fusionné ni perdu, et les fichiers en cause sont nommés.
- Il faut le paquet `git` et une adresse `https://`. Le mot de passe est le jeton d'accès créé sur le site du dépôt.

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
