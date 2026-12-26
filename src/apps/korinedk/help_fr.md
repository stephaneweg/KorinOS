# Korin EDK

Un client des réseaux **eD2k** (des serveurs) et **Kad** (sans serveur), à la manière d'eMule et d'aMule. Il échange
avec eux : mêmes liens, mêmes serveurs, mêmes files d'attente.

**Ce que vous téléchargez est aussitôt offert aux autres.** N'échangez que ce que vous avez le droit de partager.

## Se connecter

Au premier lancement, l'app propose de télécharger une liste de serveurs et de contacts Kad. Ensuite, le bouton
**Connecter**, en haut à gauche, connecte ou déconnecte tout.

### Ajouter des serveurs

Page **Réseaux** :

- **une adresse web** d'un `server.met` dans le champ, puis **Mettre à jour** ;
- **un fichier** `server.met` : **Ouvrir un fichier .met…**, ou le déposer sur la fenêtre, ou double-clic dans Fichiers ;
- **à la main** : adresse, port, **Ajouter** ;
- **un lien** `ed2k://|server|…|` ou `ed2k://|serverlist|…|` (Ctrl+L).

Les serveurs s'ajoutent à ceux de la liste. Bouton droit : priorité, *statique* (jamais retiré), retirer. Double-clic :
s'y connecter. N'ajoutez que des listes de confiance : un faux serveur donne de faux résultats.

L'onglet **Kad** montre les contacts ; un `nodes.dat` s'importe de la même façon.

### High ID, Low ID

Avec un **Low ID**, les autres ne peuvent pas vous joindre : moins de sources, des attentes plus longues. Il faut que les
ports **TCP 4662** et **UDP 4672** soient ouverts dans la box. Korin EDK le demande de lui-même (UPnP, NAT-PMP) ; si la
box refuse, ouvrez-les dans ses réglages.

## Chercher

**Serveur** (celui où vous êtes), **Global** (tous ceux de la liste) ou **Kad**. On peut limiter la taille, l'extension,
le nombre de sources. Chaque recherche a son onglet. En bleu : déjà en téléchargement ; en vert : déjà chez vous ; en
rouge : annulé avant, ou noté « Faux ».

## Télécharger

La barre d'un fichier : **gris** reçu, **bleu** disponible (plus foncé : plus de sources), **rouge** introuvable pour
l'instant, **orange** en cours ; le filet vert, en haut : l'avancement.

- « 2/5+1 (1) » : 2 sources utiles sur 5, 1 de plus occupée à un autre de vos fichiers, 1 qui envoie.
- Une source a une file d'attente : l'attente peut durer des heures, c'est normal. Partager la raccourcit (crédits).
- Bouton droit : pause, arrêt, priorité, catégorie, aperçu, commentaires, lien ed2k.
- Chaque partie de 9,28 Mo est vérifiée ; une partie abîmée est reprise, seulement là où il faut.
- Les téléchargements reprennent au prochain lancement.

Sur une carte ou une clé en FAT32, un fichier ne dépasse pas 4 Gio.

## Partager

Le dossier des fichiers reçus (`HOME:/downloads/korinedk`) est toujours partagé ; d'autres s'ajoutent par **Dossiers
partagés…**, avec tout ce qu'ils contiennent. Bouton droit sur un fichier : priorité d'envoi, note, commentaire.

## Messages

Bouton droit sur une source : l'ajouter aux amis, lui écrire, voir ses fichiers (s'il le permet). Un ami peut avoir une
**place d'envoi réservée** (un seul à la fois).

## Raccourcis

| Touche | Effet |
|---|---|
| Ctrl+L | ajouter un lien ed2k |
| Ctrl+O | importer une liste |
| F5 | relire les dossiers partagés |
| Ctrl+1 à Ctrl+7 | les pages |
| Ctrl+, | préférences |

## Ce qui n'y est pas

La réparation AICH, l'identification sûre des clients (SecIdent), la connexion chiffrée aux serveurs, et l'échange entre
deux clients qui ont tous deux un pare-feu (par un intermédiaire Kad).
