---
name: armpi-carnet
description: Folio, carnet de notes classe OneNote : étude et maquettes du 29/11, nom et choix tranchés, maquettes validées le 29/11 ; demandes de l'utilisateur (presse-papiers complet, chiffrement d'un passage, morceaux de documents)
metadata:
  type: project
---

Chantier commencé le 29/11/2026 à la demande de l'utilisateur : « une app type OneNote vraiment pro, comme celle de
MS Office », quatrième app de bureautique après Letters, Sheet et Slides (ligne « Carnet de notes » de
`docs/BUREAUTIQUE.md`, « À venir », demandée le 19/11).

**Méthode demandée par l'utilisateur** (29/11) : « comme pour les autres gros logiciels, un appel à un UX designer », et
des maquettes soumises à sa validation **avant le code**. Fait : un agent designer a écrit l'étude et les maquettes
(17 écrans a-q + jetons t, 40 états, Givre / Onyx Noir) ; la partie technique (§14) est de l'agent principal.
Étude : `docs/DESIGN-CARNET.md` ; maquettes : `docs/maquettes/carnet/maquettes.html` et
https://claude.ai/artifact/MJTXVQNPANVdhUxQsyH3m8. Validé le 29/11 ; le code commence par l'étape 0.

**Demandes de l'utilisateur, ajoutées en cours d'étude (29/11)** :
- Ctrl+X / C / V de tout : textes, images, URL (qui ouvrent Jet), fichiers…
- **Chiffrer une portion de texte** : sélection, « Sécuriser », mot de passe ; double-clic + mot de passe pour la voir
  en clair. Proposé : Argon2id + AES-256-GCM par OpenSSL, comme le coffre (`src/svc/keyvault`).
- **Morceaux de documents** sur la page (plage de Sheet calculée, diapositive, passage de Letters…) : « un conteneur de
  bouts de documents, un patchwork de données ». Proposé : incorporés par défaut, liés sur demande.

**Décisions de l'utilisateur (29/11, §12 bis)** : nom **Folio** (folio.app, .folio, x-folio ; pas Binder, la
recommandation) ; navigation **B** (deux colonnes à gauche) ; page **sombre en Onyx Noir** (suit le thème) ; import de
OneNote **prévu pour la compatibilité** sans carnet à reprendre (exports .docx/PDF étape 5, `.one`/`.onepkg` étape 6).
Aussi : surface libre ; protection du passage (étape 4) puis de la section (étape 6) ; mot de passe retenu 15 min en
mémoire ; objets incorporés par défaut, liés sur demande ; **aucun lien entre Notes et Folio** (« deux finalités
différentes », Notes = post-its) ; carnets par défaut dans **`HOME:/documents/folio`** ; équations après la version
complète. **Maquettes validées le 29/11** (« les maquettes me conviennent »).

**Écarts trouvés par le designer** : `FRAME_CAP_W` = 102 px + 5 de marge (pas 96) ; barre de menus de 30 px ; fenêtre
agrandie 1920 × 1050 (plus de panel en vue normale depuis le 23/11). Sheet, Slides et Letters ne copient que du texte
brut aujourd'hui (`ui_clip_set`) : les formats `x-sheet`, `rtf`… sont à ajouter.
