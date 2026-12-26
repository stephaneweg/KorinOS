# Korin EDK : un client eD2k et Kad

26/12/2026. `src/apps/korinedk`, essais dans `tools/testing/korinedk`. Le prototype savait chercher sur un serveur et
prendre un petit fichier à une source ; la demande : les mêmes fonctions et la même interface qu'eMule et aMule, et
l'ajout de serveurs par `.met`.

## Pourquoi pas un portage d'aMule

aMule demande wxWidgets, Crypto++ et Boost, et sa boucle suppose des centaines de sockets non bloquants. Korin a 64
sockets pour toute la machine et un `connect` qui attend. Un moteur écrit pour ces limites est plus petit.

## Le moteur

Un seul fil tient tout l'état. Les connexions sortantes, le disque et les empreintes ont leurs fils. L'interface lit
des copies.

* **Serveurs** : `server.met`, essais successifs, High ID et Low ID (rappel par le serveur), recherche locale et globale
  (UDP), sources, état.
* **Clients** : protocole étendu d'eMule, compression, obfuscation, échange de sources, crédits, files d'attente et
  numéros, commentaires, messages, liste de fichiers, fichiers de plus de 4 Gio.
* **Fichiers** : parties de 9 728 000 octets vérifiées une à une ; reprise ; ICH pour une partie abîmée ; la source unique
  d'une partie fausse est mise de côté. Ordre : parties rares, et si on le veut début et fin.
* **Kad** (version 8) : recherche de mots, de sources et de notes, publication, test du pare-feu, `nodes.dat`.
* **Ports** : UPnP puis NAT-PMP.

Une source ne nous sert qu'un fichier à la fois : les autres fichiers qu'elle a sont notés, elle y passe quand le premier
est fini (le `+N` de la colonne Sources).

## Les fichiers

`HOME:/korinedk/` : `settings.ini`, `identity.txt`, `server.met`, `nodes.dat`, `ipfilter.dat`, `known.txt`, `temp/`.
Fichiers finis : `HOME:/downloads/korinedk` (toujours partagé). Une deuxième instance passe ce qu'on lui a demandé
d'ouvrir à la première par `open.txt`.

**Le fil de la fenêtre ne touche pas au disque** dans sa boucle : une simple lecture y a attendu 17 s (QEMU) pendant qu'un
fichier de 40 Mo s'agrandissait.

## Vérifié

| Essai | Résultat |
|---|---|
| `amule.sh` : télécharger trois fichiers d'aMule 2.3.3 (obfuscation, message, liste) | identiques |
| `amule_up.sh` : aMule télécharge trois fichiers de nous, à 900 Ko/s | identiques, 4 fois sur 4 |
| `swarm.sh` : six clients, Low ID, arrêt et reprise | identiques |
| `corrupt.sh` : une source abîmée | le fichier finit juste |
| `kadtest` : 60 nœuds simulés | mots, sources, notes |
| QEMU (PC) : serveur et clients sur l'hôte | recherche, réception, envoi, `.met`, filtre zip, pages |

**Pas vérifié** : le vrai réseau eD2k et Kad avec ce moteur, une vraie box (UPnP), une vraie machine, le Pi.

## Pas fait

AICH, SecIdent (RSA), obfuscation vers les serveurs, intermédiaire Kad (deux clients derrière un pare-feu), paquets
groupés (*multipacket* : non annoncé). Deux recherches eD2k lancées coup sur coup : seule la dernière reçoit les réponses.

Défaut d'aMule 2.3.3, vu aux essais : il ne termine jamais un fichier d'exactement 9 728 000 octets.
Et une limite, cause non trouvée : à plusieurs Mo/s sur la boucle locale, il cesse environ une fois sur deux de lire sa
connexion (400 à 550 Ko restent dans son tampon TCP, le nôtre est vide). Nous fermons un tel client après une minute.
