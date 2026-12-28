---
name: armpi-tampons-partages
description: "Apps qui ne s'ouvrent plus avec de la RAM libre : table des tampons partagés (BUF_MAX 128) pleine ; 2 688 depuis le 27/12/2026, commande buffers"
metadata:
  type: project
---

L'utilisateur (27/12/2026, PC) : après plusieurs onglets de Jet, des jeux et les services, plus aucun programme ne se
lance alors qu'il reste de la RAM, jusqu'à la fermeture d'un onglet. Il pensait à une limite de threads.

- Threads : 32 768 (piles du noyau, `arch/x86_64/paging.c` KSTK_MAX), pas en cause (139 au repos).
- Cause trouvée : `BUF_MAX` = 128 tampons partagés pour tout le système (`core/mm.c`). Une fenêtre en prend un, chaque
  process un par service de fichiers et un pour le réseau, un tube jusqu'à un, Mesa jusqu'à 64 par client du GPU, un onglet
  de Jet sa surface et ceux de son process web. 36 au repos sous QEMU, sans Jet ni GPU. Pleine : BUF_CREATE rend E_NOMEM, Elegant
  refuse la fenêtre, l'app sort sans un mot. Reproduit avec `buffers hold 4000`. **Le compte n'a pas été relevé sur son PC.**
- Correctif : numéros 0-127 (d'abord BUF_LOW : Jet range le numéro sur 7 bits, `webkit2_armpi.c`), puis 1536-4095
  (au-dessus de 512 Go, même formule). Entre 128 et 1535 : DMA, registres, écran, MAPC, images ; ne jamais les donner
  (premier essai à 384 : recouvrait MAPC_BASE ; `_Static_assert` depuis). Refus dit au journal (« mm : ... refuse »).
- Aussi : MAX_WINDOWS d'Elegant 32 -> 128, clients de netd et des services de fichiers 48 -> 256.
- Restent : 64 sockets (netd MAX_SOCK), 32 clients de nvgpu et 64 d'intelgpu, 64 services, 128 images d'exécutables,
  128 surfaces de Jet à la fois.

**Publié : pc 2026.11.166 (28/12/2026)**, quatre fichiers seulement (pub.py --only) : korin/kernel.elf, sys/elegant, sys/svc/netd,
bin/buffers. Pas dedans : les services de fichiers (toujours 48 clients : au-delà, transferts par petits messages), l'initrd.
**Le noyau PC publié n'est pas celui de main** : 165 était, à l'octet près, le commit c37a60e9 (09/12) ; 166 est c37a60e9 plus
le seul correctif (git diff 7d5f6433~1 7d5f6433 -- src/kernel). Les commits du noyau de e07b0529 à d9bfdf27 (pages au-dessus
de 1 Go, code de l'initrd copié, délai d'appel de 90 s) n'ont jamais été livrés ni essayés sur un vrai PC. Elegant : a3995b4e~1
plus MAX_WINDOWS. Retrouver la base d'un binaire publié : construire chaque commit et comparer avec cmp (5 s par noyau).

**How to apply:** une app qui ne s'ouvre pas : `buffers` au Terminal, puis le journal. Voir [[armpi-process-sans-plafond]].
