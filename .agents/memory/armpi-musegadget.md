# MuseGadget (Muse Link sur Korin PC)

État au 26/12/2026 (docs/MUSEGADGET.md) :
- Sur le ZBook, l'appairage avec l'app Muse Android a réussi le 23/12 (bluetooth 1.0.1, musegadget 1.0.3) ;
  `musegadget run` sert la Muse : commandes, lancement d'apps, captures par le MCP de Korin.
- Décision du client (24/12) : la fenêtre MuseGadget que j'avais écrite (avatar, voix, korin_ui, akpipe) est
  abandonnée au profit de **Muse Chat** (src/apps/musechat, écrite par la Muse elle-même, envoi.py ouvre sa
  propre session Link). Retirée du dépôt (0986a764) ; `musegadget run` est revenu à celui de la 1.0.3.
- Décisions du client (25/12) : `musegadget run` en service de démarrage, **désactivé par défaut**, lancé
  seulement si l'utilisateur le choisit, et **par le système** (pas par le paquet seul) : `/etc/startup.d/<paquet>.txt`
  lu par init2 et Réglages › Démarrage, Manuel par défaut, Automatique = ligne dans HOME:/etc/session.auto
  (docs/DEMARRAGE.md). Puis un **assistant d'appairage** sans commande : src/apps/musesetup (« MuseGadget »).
- musegadget 1.1.0 (publié le 26/12) = assistant + Muse Chat + etc/startup.d/musegadget.txt, demande pc >= 2026.11.165 (publié le 26/12 : init2,
  Réglages, libposix : posix_spawn d'un script garde le nom du script).

- 26/12 : le client confirme sur le ZBook que le service démarre avec la session et que la Muse a accès au PC dès
  l'allumage. Pas encore confirmés : l'assistant jusqu'au bout avec le vrai téléphone, une réponse dans Muse Chat.

Pièges :
- L'app ne doit pas s'appeler musegadget.app : son process serait « musegadget », pris pour le service.
- posix_spawn d'un script donnait le nom de l'interprète (python3) : corrigé dans libposix (proc.c, 26/12) ; seuls
  les programmes reconstruits en profitent.
- qemu_test.py depuis Git Bash : `MSYS_NO_PATHCONV=1`. La sortie de pctest se coupe souvent : se fier aux captures
  et à build/pc/pytest/debug.log. `--add <arbre>` ajoute des fichiers (init2, Réglages) ; plusieurs démarrages :
  pctest `--persist` (scratchpad pct.sh). Une 2e fenêtre s'ouvre décalée de +30,+30 (les clics à refaire).
- Le thème d'une app sous QEMU : `HOME:/etc/theme.txt`. `getsockname()` rend le port 0 sur Korin.
- pub.py : effacer le `__pycache__` que les tests laissent dans build/pc/musegadget/root ; `--add-new` pour les
  fichiers nouveaux du paquet.
