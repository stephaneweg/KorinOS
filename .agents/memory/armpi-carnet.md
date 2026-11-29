---
name: armpi-carnet
description: Carnet de notes classe OneNote (nom proposé Binder) : étude et maquettes du 29/11, en attente de validation ; demandes de l'utilisateur (presse-papiers complet, chiffrement d'un passage, morceaux de documents)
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
https://claude.ai/artifact/MJTXVQNPANVdhUxQsyH3m8. **Rien n'est validé, rien n'est codé.**

**Demandes de l'utilisateur, ajoutées en cours d'étude (29/11)** :
- Ctrl+X / C / V de tout : textes, images, URL (qui ouvrent Jet), fichiers…
- **Chiffrer une portion de texte** : sélection, « Sécuriser », mot de passe ; double-clic + mot de passe pour la voir
  en clair. Proposé : Argon2id + AES-256-GCM par OpenSSL, comme le coffre (`src/svc/keyvault`).
- **Morceaux de documents** sur la page (plage de Sheet calculée, diapositive, passage de Letters…) : « un conteneur de
  bouts de documents, un patchwork de données ». Proposé : incorporés par défaut, liés sur demande.

**Questions ouvertes** (§12 de l'étude, avec recommandations) : nom (Binder recommandé, sinon Folio, Notebook),
navigation B (deux colonnes à gauche) ou A (onglets en haut), page sombre en Onyx Noir, surface libre, import OneNote
(.docx/PDF en v2, `.one` seulement s'il y a de vrais carnets), protection de section, Notes « Envoyer au carnet »,
`HOME:/carnets`, équations plus tard.

**Écarts trouvés par le designer** : `FRAME_CAP_W` = 102 px + 5 de marge (pas 96) ; barre de menus de 30 px ; fenêtre
agrandie 1920 × 1050 (plus de panel en vue normale depuis le 23/11). Sheet, Slides et Letters ne copient que du texte
brut aujourd'hui (`ui_clip_set`) : les formats `x-sheet`, `rtf`… sont à ajouter.
