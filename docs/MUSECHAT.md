# Muse Chat : écrire à la Muse depuis le bureau

`/apps/musechat.app` (sources : `src/apps/musechat`, C++20 sur l'UIKit ; paquet `musegadget` à partir de la 1.1.0)
est une petite fenêtre de conversation avec la Muse, pour le PC fait gadget Muse par le paquet `musegadget`
([MUSEGADGET.md](MUSEGADGET.md)) : un historique, un champ de saisie et les yeux animés de PocketQI. Elle demande un PC déjà appairé (`musegadget pair`) ; elle n'a pas besoin que `musegadget run` tourne.

## L'avatar

Les yeux de PocketQI (depuis le 26/12/2026) : `src/apps/pocketqi/core/pocket_visage.c` et `pocket_humeur.c`, compilés
tels quels dans Muse Chat (`tools/pc/apps.sh`). Chaque humeur est une pose, et tout bouge par ressorts : le passage
d'une humeur à l'autre est une transition continue, même interrompue ; par-dessus, clignements, regards au hasard
et respiration. Les yeux suivent la souris 3 s après chaque mouvement. Les expressions de Muse Chat deviennent des
humeurs de Pocket : content (neutre), curieux, perplexe, amusé (rieur), fâché (colère), amoureux ; la réflexion
(l'attente de la réponse) est l'état « réfléchit » (deux points qui sautent). Un message court ou commençant par
« sois » qui nomme une humeur (« sois fâché ») la montre tout de suite, puis la garde après la réponse ; sinon
l'expression vient de la réponse (« haha » : amusé…). Comme dans PocketQI, les yeux ont la couleur d'accent du thème
sur son fond sombre.

L'image est faite en pixels dans un canevas de l'UIKit (le back buffer), le titre écrit par-dessus, puis montrée
d'un coup, 25 fois par seconde au plus : avant, le panneau était repeint directement dans la fenêtre à chaque
mouvement de la souris et scintillait. Le canevas étant un widget qui prend la souris, l'UIKit ne
déplaçait plus la fenêtre par le haut : Muse Chat le fait lui-même (`ui_window_drag`) pour un appui n'importe où
sur le panneau de l'avatar, sauf sur les boutons du cadre.

## Le programme d'aide

Sous Korin, `musegadget send-user-msg` ne joignait pas le service local (pas de prise `AF_UNIX` nommée) quand le
prototype a été écrit. `envoi.py` (posé dans `/apps/musechat.app/`, retrouvé par `/proc/self/exe`) ouvre donc sa
propre session Link, comme `musegadget voice-call` (`register_device=False` : l'enregistrement du gadget n'est pas
remplacé), envoie le message lu sur son entrée et attend la réponse 120 s (`service.send_and_wait` du SDK).
L'app le lance dans un thread : la fenêtre ne fige pas.

- Sortie : la réponse. Sortie d'erreur : les reprises du SDK et, en dernière ligne, la raison d'un échec (la seule
  ligne que l'app montre, et seulement sans réponse). Codes : 0 réponse, 1 erreur, 2 message vide, 3 réponse
  partielle ou absente.
- **La conversation** est un « side chat » de la Muse, distinct du chat principal : son identifiant est dans
  `~/.musegadget/musechat_session` (0600, créé au premier envoi ; une Muse qui ne le connaît pas ouvre une nouvelle
  conversation), ou dans `MUSECHAT_SESSION`. Aucun jeton n'est lu par l'app : l'appairage est chargé par les modules
  du SDK (`/lib/musegadget`, `MUSEGADGET_LIB` pour un autre dossier).

## Construire et essayer

- Dans l'OS : `pibuild app src/apps/musechat musechat` ; sur le PC de développement : `sh tools/pc/apps.sh
  musechat`, puis `tools/musegadget/build.sh` le met dans le paquet `musegadget`.
- Essayé sur Korin PC le 24/12/2026 : construit par pibuild, fenêtre lancée et capturée (avatar, historique,
  champ), `envoi.py` seul contre la vraie Muse (réponse reçue après trois connexions coupées à la recherche des VM,
  le défaut connu du Wi-Fi, [MUSEGADGET.md](MUSEGADGET.md)). Le prototype avait reçu une vraie réponse dans la
  fenêtre.

## Limites

- Une connexion par message (quelques secondes de négociation TLS à chaque envoi) ; pas de réponse au fil de
  l'eau : le texte arrive en entier.
- Fenêtre de taille fixe (780 × 660) ; pas d'icône (le lanceur en dessine une).
