# Korin EDK (prototype)

Client eD2k/eDonkey **natif en C++ pour Korin OS**, ecrit de zero pour Onyx
(pas un portage d'aMule, pas de Python). Implementation originale ; seules les
constantes d'interoperabilite du protocole (opcodes, tags) suivent le
comportement public des clients eMule/aMule et des serveurs Lugdunum.

## Ce qui marche (teste en vrai le 2026-12-26)

- Connexion TCP a un serveur eD2k, login, ID recu (Low ID derriere la box).
  Serveurs connus codes en dur : eMule Sunrise, emule-qt.org eNode, ed2k-rust,
  eDonkey Server 1, eMule Cosmic. Le premier qui repond est utilise.
- Recherche par mots-cles sur le serveur (expression AND), resultats tries par
  sources : nom, taille, sources, sources completes, hash.
- Demande de sources (OP_GETSOURCES) et telechargement depuis une source
  High ID : HELLO, demande de fichier, file d'attente, blocs de 180 Ko,
  parties compressees zlib acceptees, ecriture sur disque.
- Verification du hash eD2k complet (MD4 maison, vecteurs RFC 1320 dans
  `--selftest`). Test reel : un .torrent Ubuntu libre de 10 261 octets
  telecharge en entier, hash `d8f1208ea51849926117da186b9dd6d3` verifie.
- Parseur de liens `ed2k://|file|...` et `ed2k://|server|...`.
- Fenetre Korin native (UIKit) : etat de connexion, recherche, resultats,
  telechargements avec avancement, journal. Reseau dans des threads.

## Lancer

    ~/projects/korinedk/lancer.sh            # fenetre
    ~/projects/korinedk/korinedk --selftest  # MD4 + liens
    ~/projects/korinedk/korinedk --search "debian iso"
    ~/projects/korinedk/korinedk --download-test "ubuntu torrent"
    KORINEDK_DEMO="debian torrent" ~/projects/korinedk/korinedk   # recherche auto

Les fichiers telecharges vont dans `~/projects/korinedk/downloads/`.

## Recompiler

    cd ~/projects/korinedk
    /devtools/gcc/bin/g++ -std=gnu++20 -O2 -Wall -I/devtools/gcc/include \
        -I/devtools/gcc/include/kits main.cpp -luikit -lz -o korinedk
    chmod +x korinedk

## Architecture

- `md4.h` : MD4 (RFC 1320), hash eD2k des fichiers et des parties.
- `ed2k.h` : moteur reutilisable hors UI - tampons/tags/paquets, client
  serveur (login, recherche, sources), telechargement pair a pair, liens.
- `main.cpp` : fenetre UIKit + modes console de test.

## Limites connues

- **Low ID** : derriere la box sans redirection du port 4662, seules les
  sources High ID sont joignables directement (pas de callback serveur
  implemente, pas d'UPnP). Aucune ouverture de port n'a ete faite.
- Une seule source a la fois par telechargement, pas de reprise, pas de
  verification partie par partie en cours de route (hash complet a la fin).
- Pas de Kad, pas d'upload/partage (rien n'est publie), pas d'AICH, pas
  d'obfuscation, pas d'echange de sources, pas de credits, pas de
  Secure User Identification.
- Le hash utilisateur est regenere a chaque lancement (pas d'identite stable).
- Recherche sur un seul serveur (le premier joignable), pas de recherche
  globale UDP.

## Prochaines etapes recommandees

1. Multi-sources en parallele + reprise + verification par partie (9,28 Mo).
2. Identite stable, liste de serveurs editable / server.met, choix du serveur.
3. Upload et partage d'un dossier, publication des fichiers (OP_OFFERFILES).
4. Kad (bootstrap nodes.dat, recherche par mot-cle et par hash).
5. AICH, obfuscation, echange de sources, callback pour les Low ID.
6. Integration au depot KorinOS (src/apps/korinedk) et paquet, si Stephan le veut.

## Interface a onglets (26 dec. 2026, soir)

La fenetre reproduit l'esprit aMule/eMule/Shareaza : barre d'outils en haut
(Connexion/Deconnexion, Kad grise "bientot", Serveurs, Recherches, Transferts,
Partages grise, Lecteur), onglet courant souligne, barre de statut en bas
(serveur, Low/High ID, vitesses down/up, nombre de telechargements).

- **Serveurs** : les 5 serveurs connus (nom, adresse, utilisateurs, fichiers,
etat), boutons Connecter (serveur selectionne, ou premier joignable sans
selection) et Deconnecter, journal de connexion. Connexion automatique au
premier serveur joignable au lancement.
- **Recherches** : champ mots-cles, tableau Nom / Taille / Sources /
Complet(es) / Type / Hash eD2k, double-clic ou bouton Telecharger.
- **Transferts** : tableau Nom / Taille / Avancement (barre + %) / Vitesse
mesuree / Sources / Etat, boutons Apercu-Lire, Pause, Annuler, Ouvrir le
dossier. Pause = arret du transfert (reprise non implementee).
- **Lecteur** : apercu audio/video integre, y compris pendant le
telechargement : le moteur demande les blocs dans l'ordre depuis le debut du
fichier, donc le debut est lisible avant la fin du transfert.
  - Audio via AudioKit : wav, mp3, ogg, flac, etc. Un fichier tronque se lit
    jusqu'au bout des donnees presentes (prouve sur un WAV a 40 %).
  - Video via MediaKit : WebM/Matroska/MP4/AVI en VP8/VP9/AV1, image dans la
    fenetre, son si piste decodable. Prouve sur un WebM VP8 tronque a 60 %
    (Big Buck Bunny, image affichee). **H.264, H.265 et AAC ne sont pas
    decodes par MediaKit** : message explicite, repli audio tente.

Compilation :

    /devtools/gcc/bin/g++ -std=gnu++20 -O2 -Wall -I/devtools/gcc/include \
      -I/devtools/gcc/include/kits main.cpp -luikit -lmediakit -laudiokit -lz \
      -o korinedk

Variables de test : KORINEDK_TAB=servers|search|transfers|player,
KORINEDK_DEMO="mots" (recherche auto), KORINEDK_AUTODL=N (telecharge le
resultat N), KORINEDK_PLAY=chemin (ouvre le lecteur sur un fichier).

Limites de cette iteration : Kad et Partages grises (pas encore codes),
pause sans reprise, annulation effective a la prochaine reception (max ~20 s),
une source a la fois, Low ID seulement (sources High ID), pas de recherche
globale UDP, pas d'upload. Les fichiers de test du lecteur dans downloads/
(Big_Buck_Bunny*.webm, test-audio*.wav) sont des medias libres places la pour
prouver la lecture partielle ; ils ne viennent pas du reseau eD2k (les sources
MP3 testees ce soir-la n'ont renvoye aucune source joignable).

## Multi-sources, reprise et types (26 dec. 2026, soir)

- **Multi-sources** (`multi.h`) : jusqu'a 8 pairs en parallele par fichier,
  chacun recoit jusqu'a 3 blocs distincts de 180 Ko (OP_REQUESTPARTS),
  assignes dans l'ordre croissant pour que le debut du fichier arrive en
  premier (apercu lecteur preserve ; pas de rarest-first). File d'attente
  chez les pairs (OP_QUEUERANKING), disponibilite par partie
  (OP_FILESTATUS), deconnexion = blocs orphelins reassignes, source
  deconnectee retentee apres 20 s, nouvelles sources redemandees au
  serveur (toutes les 60 s, et quand il ne reste aucun pair).
- **Verification par partie** : des qu'une partie de 9 728 000 octets est
  complete, son MD4 est compare au hashset (OP_HASHSETANSWER : hash du
  fichier, compteur, hash des parties). Partie fausse = blocs de cette
  partie effaces et retelecharges, pas tout le fichier. Hash final complet
  verifie avant renommage.
- **Reprise** : donnees dans `<nom>.part`, etat dans `<nom>.part.met`
  (texte : nom, taille, hash, hashset, bitmap des blocs, parties
  verifiees, sources connues), reecrit a chaque bloc (au plus toutes les
  2 s) et a la pause. Pause/Reprendre dans l'onglet Transferts, reprise
  apres fermeture/relance (les `.part.met` du dossier redeviennent des
  transferts en pause au lancement), Annuler supprime le partiel. Les
  blocs en cours de reception (< 180 Ko par pair) sont perdus a
  l'interruption. A la fin, `.part` est renomme et le `.met` supprime.
- **Types de fichiers** (onglet Recherches) : selecteur Tous, Audio,
  Video, Images, Documents, Archives, Programmes, Images disque, Autres.
  Filtre cote serveur via le tag FT_FILETYPE dans la requete
  (Audio/Video/Image/Doc/Arc/Pro/CD-Image), complete par un filtrage
  client par extension (certains serveurs ignorent ou classent mal ;
  « Autres » est filtre cote client seul). La colonne Type utilise les
  memes categories.
- **Transferts** : colonne Sources actives/en file/connues, etat avec
  parties verifiees, vitesse agregee, Pause/Reprendre et Annuler.

Tests : `--selftest` (MD4, liens, categories, aller-retour .part.met) ;
`test_multi.cpp` (3 faux pairs locaux : pic 3 sources actives, pause a
49 %, reprise exacte, file d'attente, deconnexion en plein bloc, partie
corrompue refaite, hash final verifie) a compiler a part ; recherches
typees reelles Audio/Video/Documents/Programmes et telechargement reel
avec reprise (Debian Administrator's Handbook). En Low ID, les serveurs
ne renvoient souvent qu'une source joignable par fichier : le
multi-sources reel simultane reste a prouver sur un fichier a plusieurs
sources High ID (Kad aiderait).

Modes console ajoutes : `--search-type Audio "mots"`,
`--download-type-test Video "mots"` (KORINEDK_DL_MIN/MAX pour la taille),
`--download-link "ed2k://|file|..."` (telecharge ou reprend),
`--part-info fichier.part.met`. Variables GUI : KORINEDK_TYPE,
KORINEDK_LINK, KORINEDK_RESUME=N, KORINEDK_SERVER=N.
