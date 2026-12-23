# WebStudio

WebStudio fait des sites web sur Korin, de l'éditeur au serveur. Un site est un **dossier** : rien à convertir, tout
dossier s'ouvre. Ce que WebStudio retient d'un site est dans son dossier `.webstudio/`, qui n'est jamais publié.

## Commencer

* **Nouveau site** : choisissez un modèle, ses couleurs, un nom. Vide, Page simple et Site vitrine sont toujours là ;
  le paquet **Modèles de sites** (webstudio-templates) en ajoute douze, complets, avec leurs polices et leurs photos.
  Le site est créé dans `HOME:/sites/<nom>`, avec un dépôt git et une base de données si vous les cochez.
* **Ouvrir un dossier** (Ctrl+O) : un site que vous avez déjà. Un dossier déposé sur la fenêtre s'ouvre aussi.
* **Depuis un serveur** : récupérer un site par FTP, ou cloner un dépôt git.

## Voir le site

* **F5** enregistre tout, lance le serveur du site et ouvre la page dans **Jet**. Ensuite, chaque **Ctrl+S** recharge
  la page. **Maj+F5** arrête le serveur.
* Le **Journal**, en bas, montre chaque demande. Une ligne 404 : *Créer le fichier* fait la page qui manque.

## Écrire

* La **complétion** s'ouvre en écrivant, ou par **Ctrl+Espace** : balises et leurs attributs, propriétés CSS et leurs
  valeurs, classes et id du site, fichiers et images (avec leur aperçu et leur taille), couleurs. Entrée ou Tab prend
  le choix, Échap ferme.
* **Ctrl+clic** sur un lien ouvre le fichier ; sur une classe, sa règle dans la feuille de style.
* Une **pastille** à côté d'une ligne de CSS montre sa couleur ; un clic la change.
* Les **problèmes** sont soulignés : rouge, une erreur ; jaune, un avertissement. La souris dit lequel, le clic droit
  propose la correction. Ils sont tous dans l'onglet *Problèmes*.
* **Ctrl+F** cherche, **Ctrl+H** remplace, **Ctrl+Maj+F** cherche et remplace dans tout le site, **Ctrl+P** va à un
  fichier, **Ctrl+G** à une ligne.
* **Alt+Haut / Bas** déplace les lignes, **Maj+Alt+Bas** les copie, **Ctrl+/** les commente, **Maj+Alt+F** refait le
  retrait.
* Dans le volet, **F2** renomme (et propose de corriger les liens qui mènent au fichier), **Suppr** supprime ; des
  fichiers déposés y sont copiés.

## Bases de données

Une base est un fichier SQLite du site. Placez-la dans le dossier `.data/` : le serveur de Korin ne le sert pas.

* Un double-clic modifie une case ; Entrée l'enregistre aussitôt. Un clic sur le titre d'une colonne trie.
* **Nouvelle requête** : du SQL, exécuté par F5 (ou seulement le texte sélectionné). *Copier pour la page* met le
  résultat en tableau HTML dans le presse-papiers. Une requête enregistrée reste avec le site.
* *Importer un CSV* crée la table ou remplit une table qui existe : tout, ou rien.

## Rapports

**Nouveau rapport** lit chaque page comme un visiteur : liens cassés, HTML mal fermé, accessibilité, référencement,
vitesse, sécurité. Chaque remarque dit pourquoi elle compte, comment la corriger, et mène à la ligne. *Autre adresse*
fait le rapport d'un site en ligne.

## Publier

* **Distant › Réglages** : l'adresse FTP, le nom et le mot de passe donnés par votre hébergeur, et le dossier du site.
  Le mot de passe va dans le coffre de Korin, jamais dans le dossier du site.
* **Publier** compare d'abord, puis montre ce qui sera envoyé. Rien n'est envoyé ni effacé avant le bouton
  *Publier (n)*. Un fichier changé des deux côtés vous est demandé.
* **Comparer** montre aussi ce qui a changé sur le serveur ; *Récupérer* le prend. Un fichier remplacé ici est gardé
  dans `.webstudio/kept/`.
* **Serveur web…** (Ce PC) : servir ce site depuis ce PC, même quand WebStudio est fermé.

## Code source

Avec git : les fichiers changés sont marqués dans le volet. **Valider** fait un commit des fichiers cochés, **Pousser**
et **Tirer** échangent avec le serveur. Pour GitHub, le mot de passe demandé est un jeton d'accès. Quand les mêmes
lignes ont changé des deux côtés, rien n'est fusionné : cela se règle dans un terminal.

## Un modèle à vous

Un dossier dans `/apps/webstudio.app/templates/` avec son `template.ini` (`name`, `description`, `order`, et une ligne
`palette = id | Nom | #couleur #couleur…` par palette, dont le fichier est `palettes/<id>.css`), et une image
`preview.png` de 480 × 300. `{{SITE}}` devient le nom du site dans les pages.

En ligne de commande : `webstudio DOSSIER`, ou `webstudio --new NOM MODÈLE [PALETTE]`.
