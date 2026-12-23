# MuseGadget (Muse Link sur Korin PC)

État au 24/12/2026 (docs/MUSEGADGET.md) :
- Sur le ZBook, l'appairage avec l'app Muse Android a réussi le 23/12 (bluetooth 1.0.1, musegadget 1.0.3) ;
  `musegadget run` sert la Muse : commandes, lancement d'apps, captures par le MCP de Korin.
- Avant, l'appairage restait bloqué après `TX wifi_scan_result` (la commande `provision_v2` n'arrivait pas). La
  cause n'est pas connue : c'était passager. La 1.0.3 note chaque écriture BLE (taille, morceau i/n) pour le
  dire la prochaine fois.
- 1.1.0 (commitée, publication à demander) : la fenêtre `/apps/musegadget.app`
  (src/apps/musegadget/main.c) et `musegadget ui` (korin_ui.py). Essayée sous QEMU avec un faux pont
  (tools/musegadget/fake_bridge.py) et en WSL (test_ui.py) ; jamais avec la vraie Muse. akpipe n'a jamais tourné.

Pièges :
- Lancer qemu_test.py depuis Git Bash avec `MSYS_NO_PATHCONV=1`, sinon `X=/home/...` devient `C:/Program Files/Git/...`.
- La sortie de pctest se coupe après un `spawn:` (des lignes perdues) : se fier aux captures.
- Le thème d'une app sous QEMU : `HOME:/etc/theme.txt` (`theme = Onyx Noir`), pas `/etc`.
- `getsockname()` rend le port 0 sur Korin : korin_local tire lui-même le port.
- Le heredoc NOTICE de build.sh n'est pas protégé : pas d'apostrophes inverses dedans.
- pub.py : effacer le `__pycache__` que test_wsl.py laisse dans build/pc/musegadget/root.
