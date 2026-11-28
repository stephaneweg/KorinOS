---
name: armpi-mail-irc-telegram
description: "ports mail, irc, telegram d'Onyx, dans main (4eea956, 01/11/2026), serveurs d'essai tools/nettest ; mail (Gmail, Outlook) et telegram essayés par l'utilisateur sur ses vrais comptes, ils marchent (28/11)"
metadata:
  node_type: memory
  type: project
  originSessionId: fe758f82-6f1c-4681-8c1d-22efb16a772b
  modified: 2026-11-28T12:00:00.000Z
---

Ports de `mail`, `irc`, `telegram` dans main depuis le 01/11/2026 (fusion 4eea956). **28/11/2026 : l'utilisateur a essayé Mail sur Gmail et Outlook, et Telegram sur son compte : ils fonctionnent.** Ne plus les décrire comme « QEMU seulement » ; iCloud, Yahoo, GMX et irc sur un vrai réseau restent sans retour.

**Why:** les essais se font sur `tools/nettest/` (`ircd.py`, `mailsrv.py`, `tgsrv.py`), pas sur de vrais comptes ; deux essais ont touché un serveur public par accident (libera.chat par le serveur par défaut d'irc, pool.ntp.org par netd).

**How to apply:** sous QEMU, ne jamais lancer ces apps sans cible locale : telegram sans `test_host` joint la production dès le lancement ; mettre `ntp=10.0.2.2` dans `/etc/options.txt` de la carte d'essai. Les écritures carte et la lecture de TTF attendent le préchargement de Jet (~130 s) : scénarios à `wait 135`. mail et telegram ne se lient que sur le PC (OpenSSL hors de /gcc), irc reste compilable en natif. Reste à faire quand le chrome sans barre arrive dans main : ces trois apps ne laissent pas `FRAME_CAP_W` libres, voir [[armpi-chrome-notitle]]. Voir aussi [[armpi-ports-sans-pont]], [[armpi-retrait-tlskit]].

Même jour : l'utilisateur a aussi essayé l'**impression** sur sa vraie imprimante HP, elle marche (docs/IMPRESSION.md mis à jour).
