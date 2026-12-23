# Manuscrit

L'atelier du roman : le plan à gauche, le texte au centre, la scène ou le copilote à droite.

## Commencer

- **Nouveau roman** crée une page blanche ; **Importer** prend un fichier `.md` ou `.txt`, un dossier avec ses sous-dossiers, ou un dépôt git.
- Avant l'import, chaque genre de ligne (`#`, `##`, `###`, `***`...) reçoit un rôle, que l'on change à droite. Vos fichiers ne sont que lus.
- Un roman est un dossier de `HOME:/documents/manuscript` : un fichier Markdown par scène, le plan dans `novel.md`. Il s'enregistre tout seul.

## Écrire

- La barre au-dessus du texte met en forme : genre du paragraphe (texte, intertitre, citation, liste), gras (Ctrl+B), italique (Ctrl+I), barré, puces, numéros, retrait. Le menu **Format** a les mêmes commandes.
- Sans sélection, gras, italique et barré prennent le mot où est le curseur, ou ce que vous allez taper.
- Dans une liste : Entrée ajoute une ligne, deux fois Entrée en sort, Tab et Maj+Tab changent le retrait.
- En tapant : `-- ` donne le tiret de dialogue, `- ` une puce, `1. ` un numéro, `> ` une citation ; Ctrl+Z si ce n'était pas voulu.
- Les fichiers restent en Markdown, mais ses signes ne se voient jamais dans la page.
- Ctrl+Entrée : nouvelle scène. Alt+Haut, Alt+Bas : scène précédente, suivante. F9 : seulement le texte. Ctrl+F : chercher dans tout le roman.
- Clic droit sur une scène, un chapitre ou une partie du plan : renommer, déplacer, ajouter.
- La bande du bas est le roman vu par la tranche : un bloc par scène, plein quand elle est relue, vide quand elle reste à écrire.

## Les tomes

- Un roman peut avoir plusieurs tomes : **Roman, Nouveau tome**, ou clic droit sur un chapitre, puis **Commencer un tome ici**. Les chapitres se comptent dans chaque tome.
- Le plan ouvre le tome où l'on écrit ; un clic sur un autre y va. Clic droit sur un tome : renommer, déplacer, réunir au précédent.
- À l'import d'un dossier, chaque sous-dossier devient un tome, une partie ou un chapitre, au choix. Ceux des personnages et des lieux donnent des fiches ; notes et README sont laissés de côté. Le choix se change au bout de la ligne de chaque fichier.

## Lire

- **Lire** (F4, ou en haut de la fenêtre) montre le roman en pages, comme un livre : deux côte à côte si la fenêtre est large.
- Les flèches, Espace, la molette ou un clic sur un bord tournent la page ; Début et Fin vont aux bouts du chapitre.
- **Sommaire** (F6) montre les chapitres ; Ctrl++ et Ctrl+- changent la taille du texte ; F9 enlève tout le reste.
- Échap ou Entrée revient écrire, à la page que vous lisiez.

## Le dépôt git

- **Fichier, Importer depuis un dépôt git** copie le dépôt et lit vos chapitres. Vos fichiers ne changent que lorsque vous publiez.
- **Publier sur git** (Ctrl+G) réécrit dans vos fichiers d'origine les passages changés, et eux seuls, puis les envoie. La fenêtre montre d'abord quels fichiers vont changer.
- Ce que d'autres ont changé dans le dépôt est pris avant. Si le même passage a changé des deux côtés, votre version reste et l'autre devient une remarque de la scène. **Récupérer** prend sans envoyer.
- Un chapitre neuf reçoit son propre fichier. L'ordre des chapitres vient du nom des fichiers : les déplacer dans le plan ne renomme rien dans le dépôt.
- Résumés, remarques et fiches vont dans le dossier `manuscript` du dépôt si vous cochez la case.
- Pour un roman qui n'a pas de dépôt, créez-en un vide sur votre serveur et collez son adresse.
- Le même passage changé des deux côtés : rien n'est fusionné ni perdu, et les fichiers en cause sont nommés.
- Il faut le paquet `git` et une adresse `https://`. Le mot de passe est le jeton d'accès créé sur le site du dépôt.

## Le copilote

- Sélectionnez un passage, puis **Référencer au copilote** (Ctrl+L) ; plusieurs passages, des scènes ou des chapitres se joignent au même message.
- Demandez une correction, une reprise, un avis. Il ne change le texte que si vous le demandez ; sinon il répond, ou laisse des remarques.
- Ctrl+Z annule d'un coup tout ce qu'un message a changé.
- Il utilise Claude Code (le paquet `claude-code`) et votre compte : connectez-vous une fois en tapant `claude` dans un terminal. Ce qu'il lit du roman est envoyé à Claude.

## L'entretien

- **Copilote > Entretien** : le copilote vous interroge sur l'intrigue, l'univers, une scène, un personnage ou un sujet à vous. Il lit d'abord ce qui est déjà écrit.
- Une question à la fois : cliquez une réponse, ou écrivez la vôtre. **Passer cette question** change d'angle.
- **Terminer** demande le bilan : ce qui est décidé, ce qui reste ouvert, et où le ranger. Rien n'est écrit dans le roman avant votre accord, et le texte des scènes n'est jamais touché.
- L'entretien est gardé dans le dossier `interviews` du roman : vous pouvez fermer l'app et le reprendre plus tard.

## Le plan en fiches

- **Fiches** (F5) montre tout le roman : une rangée par chapitre, une fiche par scène, avec son résumé ou ses premiers mots.
- Prenez une fiche et posez-la ailleurs : un trait montre où elle ira. Un chapitre se prend par son numéro ou son titre. Échap abandonne, Ctrl+Z remet en place.
- Double clic ou Entrée : ouvrir le texte. Flèches : passer d'une fiche à l'autre. Alt+Gauche, Alt+Droite : déplacer la fiche. Suppr : supprimer la scène.
- Les listes du haut ne montrent que les scènes à écrire, ou celles d'un personnage.
