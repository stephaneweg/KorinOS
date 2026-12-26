# Korin EDK

Korin EDK est un client du réseau **eD2k** (eDonkey), à la manière d'aMule, d'eMule et de Shareaza : il se connecte à
un serveur eD2k, y cherche des fichiers et les télécharge depuis les autres utilisateurs, plusieurs à la fois.

## Les onglets

- **Serveurs** : les serveurs connus, leur nombre d'utilisateurs et de fichiers. Choisissez-en un puis **Connecter** ;
  sans choix, le premier qui répond est pris. Le journal, dessous, dit ce qui se passe.
- **Recherches** : tapez des mots, choisissez un **type de fichier** (Audio, Vidéo, Images, Documents, Archives,
  Programmes, Images disque, Autres), puis **Rechercher**. Un double-clic sur un résultat, ou **Télécharger**, l'ajoute
  aux transferts. Les résultats sont triés par nombre de sources.
- **Transferts** : l'avancement, la vitesse et les sources (actives / en file / connues) de chaque téléchargement.
  **Pause** et **Reprendre**, **Annuler** (le fichier partiel est supprimé), **Ouvrir le dossier**.
- **Lecteur** : **Aperçu** lit le début d'un fichier pendant qu'il se télécharge (les blocs sont demandés dans
  l'ordre). Vidéo : WebM, MKV et MP4 en VP8, VP9 ou AV1 ; son : MP3, FLAC, Ogg, WAV… H.264, H.265 et AAC ne sont pas lus.

## Les fichiers

Les téléchargements vont dans **HOME:/downloads/korinedk** (Téléchargements, dans Fichiers). Un fichier en cours y est
gardé en `.part`, avec son état dans `.part.met` : au lancement suivant, il revient dans les transferts, en pause, et
reprend où il s'était arrêté. Chaque partie de 9,28 Mo est vérifiée par son hash MD4 ; une partie abîmée est refaite.

## Ce qui manque encore

- Derrière une box sans redirection du port 4662, le serveur donne un **Low ID** : seules les sources **High ID**
  sont joignables.
- Pas encore de **Kad**, ni de **partage** (rien n'est envoyé aux autres) ; l'identité de l'utilisateur change à
  chaque lancement.
