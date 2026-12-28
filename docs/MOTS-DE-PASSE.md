# Mots de passe : le gestionnaire de mots de passe

`src/apps/passwords` (PC). Des fiches (titre, identifiant, mot de passe, site, catégorie, notes, anciens mots de passe)
au-dessus du coffre à secrets de Korin (`docs/KEYVAULT.md`).

## Où sont les secrets

`HOME:/passwords/vault.kpw`, un fichier à l'app, et non un secret du coffre par fiche : une fiche ne se perd pas si le
coffre est vidé, et la sauvegarde est le même format.

- Le contenu (JSON) est chiffré en AES-256-GCM par une **clé des données** tirée au hasard ; l'en-tête est authentifié.
- Cette clé est dans l'en-tête, enveloppée une ou deux fois :
  - par une clé de 32 octets gardée dans keyvault (`vault-key`, que le coffre ne rend qu'à cette app) ;
  - par le **mot de passe de secours**, facultatif (Argon2id, 64 Mio, 3 passes).
- Un fichier que personne ne pourrait rouvrir (aucune enveloppe) n'est jamais écrit. Chaque enregistrement passe par un
  fichier à côté, renommé ; le précédent reste en `.bak`.
- Une **sauvegarde** (`.kpw`) : le même format, une clé neuve, la seule enveloppe du mot de passe choisi ; relue après
  l'écriture. Restaurer fusionne : la fiche changée le plus tard gagne.

| Ce qui arrive au mot de passe de la session | Les fiches |
|---|---|
| changé (`passwd`, Réglages, session ouverte) | rien : keyvault réenveloppe son coffre |
| remis à zéro sans l'ancien, coffre fermé | keyvault vide son coffre ; le mot de passe de secours rouvre, une clé neuve est rangée |
| pareil, sans mot de passe de secours | perdues, sauf une sauvegarde ; l'app propose de repartir à vide (l'ancien fichier est gardé) |

## Ouvrir, verrouiller

- L'app redemande le mot de passe de la session, même coffre ouvert (`KV_UNLOCK` avec ce mot de passe seul : keyvault
  le vérifie et compte les essais). Un coffre qui n'existe pas encore naît par sa carte : `KV_UNLOCK` le créerait
  avec n'importe quel mot de passe. Compte sans mot de passe : un bouton.
- Elle se verrouille sans activité (5 minutes), avec Ctrl+L, et quand keyvault se referme. Les fiches sont alors effacées
  de sa mémoire, ce qui l'a contenu aussi autant que possible ; les tampons des champs d'UIKit ne sont pas effacés
  octet par octet.
- keyvault, Argon2 et le disque : dans un fil à part (`guard.cpp`), jamais dans celui de la fenêtre.

## La copie secrète (clipd)

`CLIP_SECRET` (`src/sys/common/clip.h`) : clipd garde un texte à part, hors des dix copies de l'historique. Ctrl+V le
colle ; il est effacé après le délai (compté par clipd, même si l'app est fermée), à la copie suivante, ou par
`CLIP_CLEAR`. Pour un autre programme : `src/lib/keyvault/clipsecret.h`, `clip_secret (texte, octets, secondes)`.
Avec un clipd d'avant, l'app fait une copie ordinaire et la retire de l'historique après le délai.

Ce n'est pas une barrière : tant que le secret est là, tout programme du compte peut le coller.

## Remplir un champ, sans presse-papiers

Ctrl+Alt+P, dans n'importe quel programme (`src/sys/elegant/fill.c`, `src/apps/passwords/fill.cpp`) :

1. Elegant retient la fenêtre au clavier et lance `/apps/passwords.app/main --fill` ;
2. l'app montre sa petite fenêtre (les fiches qui vont avec le titre de la fenêtre d'abord), avec le nom du programme visé ;
3. la fiche choisie est donnée à Elegant (`WS_OP_FILL`, 43), qui l'envoie comme des frappes à cette fenêtre seule.

- **Qui peut** : ce programme seulement, reconnu par le chemin et l'empreinte de son image (`ws_is_exe`), comme les outils
  de la liste d'Elegant. Aucun autre programme ne gagne le droit de taper dans une fenêtre.
- **Où** : la fenêtre que l'utilisateur a désignée par le raccourci, pendant 5 minutes ; jamais une fenêtre sûre (carte
  d'élévation, connexion). Si elle se ferme, la frappe s'arrête et l'app le dit.
- La file d'un programme garde 64 événements et perd les plus anciens : Elegant demande d'abord combien attendent
  (`WS_POST` sans événement) et répond `E_AGAIN` à l'app tant que le programme n'a pas lu.
- Jamais de touche Entrée à la fin : c'est l'utilisateur qui valide.
- L'app est unique : un second lancement laisse sa demande dans `HOME:/passwords/request` et s'arrête ; l'app ouverte la
  prend (elle guette ce fichier) et se montre. Ouverte par le raccourci seul, elle reste sans fenêtre jusqu'au
  verrouillage, pour ne pas redemander le mot de passe à chaque champ.

Limite : le caractère tapé est lu par le programme visé, comme au clavier ; un faux programme à l'écran le recevrait aussi.

## Essais

- `tools/testing/passwords/run.sh` (PC, OpenSSL 3.2 ou plus) : chiffrement, mauvaises clés, fichier abîmé ou tronqué,
  secours, sauvegarde, fusion, corbeille, générateur.
- QEMU PC (26/12/2026) : premier usage, mauvais mot de passe, coffre vidé avec et sans secours, copie collée puis
  effacée, sauvegarde, verrouillage automatique, anglais, Onyx Noir.
- Remplissage, QEMU PC (28/12/2026) : identifiant, Tab et mot de passe dans un programme UIKit et dans une page de Jet ;
  mot de passe seul (32 caractères) ; app fermée, ouverte, ou avec un dialogue ouvert ; second remplissage sans redemander le
  mot de passe ; Échap revient au champ ; la même app copiée à un autre chemin est refusée. Pas essayé : un programme visé
  qui ne répond plus, une vraie machine.

## À faire

Importer Chrome, Firefox, Bitwarden, KeePass (CSV) ; remplissage dans Jet. Pas de version Pi : keyvault n'y est pas.
