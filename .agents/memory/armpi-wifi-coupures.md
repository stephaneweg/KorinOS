---
name: armpi-wifi-coupures
description: "Debit Wi-Fi irregulier du Pi (31/10/2026) : coupures PC vers appareils Wi-Fi, hors de netd et du pilote ; sondes de fin de rafale ajoutees ; cause exacte non tranchee"
metadata:
  node_type: memory
  type: project
  originSessionId: 74caf4e5-1f38-4e1e-9ffb-ee266b51c1eb
  modified: 2026-10-31T20:01:47.024Z
---

Etabli le 31/10/2026 (fusionne dans main, 83bbb3c) : les RTO en envoi viennent d'accuses du PC perdus dans des coupures de 100 a 200 ms du sens PC vers Pi, pas de donnees perdues. Le Pi joint tout le monde sans perte sauf le PC ; les deux PC (meme modele, Intel AX201, Windows) perdent vers tout ce qui est en Wi-Fi, pas vers la box. Le meme chemin fonctionne depuis le Pi. Reste a trancher : relais de la box ou couple AX201/Windows ; test attendu : `ping -c 60 192.168.0.16` depuis le Mac en Wi-Fi.

**Why:** evite de rechercher dans le pilote : `roam_off`, `ampdu_rx` 0, `txbf_bfe_cap` 0 et l'arret des lectures periodiques de la puce n'ont rien change. Une television ou une imprimante en veille repond mal aux pings : seule la cible Pi est probante.
**How to apply:** les mesures de debit depuis ces PC sont bornees par ces coupures ; comparer toujours en alternance A/B, car elles varient de 2 a 55 % selon le moment. Voir [[armpi-chantier-perf]], docs/RESEAU.md « Performances du Wi-Fi ».

Taille d'ecran ecartee le 31/10/2026 : 10 tours, envoi / reception en Mo/s : 1920x1080 8,7 / 5,8 ; 640x480 6,3 / 3,8 ; 800x600 7,0 / 3,4 puis 5,1 / 5,2. Deux series a la meme taille different autant que deux tailles ; un grand ecran ne freine pas. Pas d'alternance A/B, une serie par taille grande ou petite. Aller-retour a 2,0 ou 3,0 ms selon les moments, a toutes les tailles, cause inconnue. Vus une fois chacun : tour d'envoi a 0,00 Mo/s sans RTO, reseau vivant juste avant et apres, sur un tcpbench tout juste lance ; FTP `425 Pas de connexion de donnees` apres un delai sur le port de donnees.

Reseau de la maison : .1 box, .2 second PC, .3/.5 sans doute les smartphones, .6 sans doute decodeur TV, .7 sans doute le Mac, .8 Switch, .9 PC, .13 television Sony, .14 imprimante HP, .16 Pi.

**09/12/2026 soir, lenteur du Wi-Fi du Pi (0,25 Mo/s)** : tcpbench : réception 0,3 Mo/s, débits PHY 5,5 à 21,5 Mb/s
(5,5 = 802.11b : 2,4 GHz). Journal de l'utilisateur : pays BE (options.txt et wifi.txt), « rien en 5 GHz » 1,9 s après
l'essai forcé (statut 3 de SET_SSID, E_NOENT), puis toutes les bandes : canal 11, -71 dBm ; `wifi scan` : Wegener_Wifi
canal 42 à -66 dBm. Correctif (chip.inc, 40465541, publié dans armpi Pi 2026.11.54) : connexion visée sur le point d'accès du balayage
(wl_join_params, BSSID + chanspec 20 MHz d11ac, wl_ctl_chanspec), table du balayage : 5 GHz > -78 dBm d'abord
(wl_bss_score), SE_CSPEC à l'octet 44. Pas essayable sous QEMU (pas de puce) : à confirmer par l'utilisateur avec
`journal` (« point d'accès visé, canal … ») et tcpbench. Piège : `journal` écrit dans le dossier courant (sudo à /).
Retour de l'utilisateur sur armpi .54 : « point d'accès visé, canal 42 », connecté canal 42 (5 GHz). Mais l'essai
sans cible du démarrage a attendu ses 10 s (2,3 → 12,3 s) : wl_join balaie maintenant d'abord quand le réseau n'est
pas dans la table (connecté vers 3 s attendu) ; essai visé raté sur une table ancienne : nouveau balayage, puis toutes
les bandes ; réseau absent du balayage (caché) : la puce cherche (wl_band), puis toutes les bandes.
tcpbench après .54 (5 GHz, canal 42) : PHY 175 à 234 Mb/s, aller-retour 1,9-2,0 ms, le Pi envoie 4,57 puis 7,06,
reçoit 5,12 puis 3,82 Mo/s : retour aux chiffres du 31/10. a456fa2c (balayage d'abord) commité, publication à demander.

**10/12, claude-code toujours à 200 Ko/s en 5 GHz** : writebench (/home, ext4 de la carte) 1,9 Mo/s par 64 Ko, 200 secteurs
isolés en 1,4 s (7 ms par opération). Cause : l'écriture, pas le réseau (la mesure python du réseau seul n'a pas été
rapportée). pkglib FileSink écrivait chaque enregistrement TLS (1,4 à 16 Ko) : un write() = superbloc ×3, bitmap,
descripteur, inode, puis chaque bloc de 4 Ko en requête séparée (1,5 à 2 ms chacune). Correctifs : FileSink par 64 Ko
(flush() vérifié avant taille et SHA) ; ext4w_set_wrn (facultatif ; ext4fs : une requête par suite de blocs, 1 Mo au
plus, CMD25 sur le Pi) ; ext4w_write n'écrit plus le superbloc (ext4w_sync le fait après chaque opération).
run_write.sh passe deux fois (EXT4_WRN=1) : e2fsck propre. Le superbloc « propre » après chaque opération est gardé :
l'arrêt du Pi ne synchronise pas forcément les volumes (init2 tue les services). Publié le 10/12 : armpi Pi
2026.11.56 (sys/svc/ext4fs, ext4fs.mod), pkgman Pi 1.0.15 (bin/pkg, sys/pkgd). PC pas fait (ext4fs dans l'initrd du
noyau, pkg et pkgd du PC construits mais non publiés) : à faire avec un essai sur le ZBook.
writebench sur le Pi après armpi .56 (/home, ext4) : fichier neuf 5,1 Mo/s (1,9 avant), sur place 7,2 Mo/s (2,0),
200 secteurs isolés 1,1 s (1,4). Vitesse du téléchargement de claude-code avec pkgman 1.0.15 : à demander.

## 10/12/2026 : téléchargement de claude-code
- Après armpi .56 + pkgman 1.0.15 : 1,5 à 4 Mo/s, mais « réception coupée » au premier essai ; le second essai
  a installé claude. Cause de la coupure inconnue (serveur, netd TCP ou Wi-Fi).
- Commit ed5ef941 (pkglib http_get) : reprise par Range (5 fois) et cause affichée. Essayé sur l'hôte (HTTP, TLS).
  Pas encore publié (pkgman 1.0.16 Pi : bin/pkg, sys/pkgd ; aussi le PC à faire).

## 19/12/2026 : débit du ZBook (speedtest dans Jet) et TCP de netd
- Mesure de l'utilisateur, même PC, même Wi-Fi : Windows 195,5 / 7,4 Mb/s (réception / envoi), Korin 67,7 / 0,9.
  Les 7,4 Mb/s de Windows = la montée de la box : en envoi, le goulot est la box, pas le Wi-Fi.
- Banc hôte `tools/nettest/tcpsim` (stack.c tel quel face à un pair façon Linux, goulot, file, pertes, octets
  vérifiés) : sans SACK, une rafale de pertes au démarrage se réparait à un trou par aller-retour ; 4 plages
  hors ordre ; RTO ≥ 1 s ; évitement de congestion par accusé. Fait (branche claude/gifted-rubin-bh3zvt) :
  SACK des deux côtés (RFC 2018/6675 simplifié), 64 plages hors ordre, 256 plages SACK triées, accusé immédiat
  qui comble un trou, renvoi de tout le vol après RTO, RTO RFC 6298 (min 300 ms), ABC ; iwl : netif_rx_put_wait
  (2 ms) au lieu de jeter une trame quand l'anneau vers netd est plein. Banc : réception 82 → 175 Mb/s (file de
  128, sans perte), envoi à 7,4 Mb/s avec 0,5 % de pertes 3,9 → 6,9. Docs : RESEAU.md « TCP de netd : SACK ».
- Piège du banc : `op_socket` met `rto = 1000` ; un socket créé sans lui a un RTO de 0 (expiration à chaque tick).
- Pas essayé sur le ZBook ni le Pi (même netd). Si fausses expirations avec un PC Windows : remonter TCP_RTO_MIN.
  Le banc ne reproduit pas les 0,9 Mb/s (au pire ~2 Mb/s à 2 % de pertes) : si l'envoi reste lent, mesurer hors
  navigateur (tcpbench) pour séparer Jet/curl du reste. Reste dans iwl : HE.
- iwl, émission agrégée (même jour, même branche) : avec le TLC la puce ouvre seule les sessions TX block ack
  (mvm : TX_AMPDU_SETUP_IN_HW, tid_disable_tx reste 0xffff) ; iwl ignorait BA_NOTIF (0xc5, compressed BA), qui
  rend les places des trames agrégées → file pleine, attentes de 200 ms, trames jetées : cause probable des
  0,9 Mb/s. Fait : BA_NOTIF traitée, places rendues sans reculer (txq_reclaim, ht.c), file des données à 256.
  Journal : « émission agrégée : la puce envoie des A-MPDU », « en A-MPDU » dans `lien :`. Pas essayé sur le ZBook.
- iwl, A-MSDU à l'émission (même jour) : formé par l'hôte (sta_tx_eth/sta_tx_flush, amsdu_add dans mlme.c),
  permis par la notification du TLC (bit 1, taille +12, TID +16) une fois max_mpdu_len donné au TLC ; trames
  d'un même tour groupées (8 max, 4 Ko : places de la file des données à 4 Ko), rien retenu au-delà du tour.
  TX cmd : OFFLD_AMSDU (bit 14), TB1 non arrondie. /etc/iwl.txt amsdu=0 pour l'enlever. Pas essayé.
- iwl, 802.11ax (même jour) : lc.he en plus de HT/VHT ; HE cap d'iwlwifi (AX201 2x2, HR) sans 160 MHz dans la
  demande d'association ; MAC_FILTER_IN_11AX ; STA_HE_CTXT_CMD v2 (88 o : HTC, PPE, couleur, PE, RTS, MU EDCA) ;
  TLC mode 3. Repli : sans HE puis a/g. norme=ax par défaut, norme=ac pour s'en passer. Pas essayé sur le ZBook.
- 2e mesure de l'utilisateur (19/12, ZBook, avant 802.11ax) : envoi 4,5 Mb/s (0,9 avant), réception 62,7 (67,7 avant ;
  Windows 195,5). Réception pas expliquée : iwl écrit maintenant toutes les 10 s « réception : … » (débit du point
  d'accès lu à +28 du descripteur, jetées par cause, réordonnancement) ; RO_POOL 512. À lire dans le journal du
  prochain essai. Sous QEMU raspi4b, ancien et nouveau netd égaux (tcpbench par hostfwd, wget 16 Mo) ; le
  `> /dev/tcp/` de bash n'envoie rien (ancien netd aussi).
- 3e mesure de l'utilisateur (19/12, après pc 2026.11.156/157 : 802.11ax, bilan de réception, réserve 512) :
  speedtest de Google, réception **134 Mb/s (190 en pointe)** contre 62,7 ; Windows 195,5. Envoi pas redonné.
- Pi après armpi 2026.11.62 (netd SACK/RTO, 20/12) : speedtest, réception **60-90 Mb/s (pointe 10 Mo/s)**. Avant :
  tcpbench local 3,8-5,8 Mo/s en réception (31/10, meilleure série 8,6), 5,1 puis 3,8 Mo/s après .54 (5 GHz),
  claude-code 1,5-4 Mo/s (10/12) ; aucun speedtest du Pi noté avant. Mesures pas de même nature (Internet / local).
- **Publiés le 19/12 depuis le cloud** (pub.py --only, main 05856b2e) : pc 2026.11.156 (bin/iwl, sys/svc/iwl,
  sys/svc/netd, korin/initrd.tar : membres iwl et netd seuls remplacés dans l'initrd publié), armpi 2026.11.62
  (sys/svc/netd ; reconstruit identique au publié depuis l'ancien source avant le changement). Le PC : un
  korin/… se donne par --boot DOSSIER à pub.py (sinon pris dans build/pc/esp).
- **Pilote wifi du Pi (20/12, demande « SACK et agrégation sur le wifi du pi »)** : SACK déjà là (netd, armpi .62).
  Fait dans src/svc/wifi : (1) `wl_rx_frame` lit une trame en une seule CMD53 quand l'en-tête précédent annonce sa
  longueur (octet 6 × 16, len_nxtfrm de brcmfmac ; sinon en-tête 12 o puis reste) : le bus SDIO est en PIO et
  coûtait deux commandes par trame ; journal une fois « réception en une commande par trame ». (2) `ampdu_tx` remis
  à 1 (il était à 0 d'après la recette d'Onyx, jamais mesuré ici) ; `ampdu_tx=0` dans /etc/wifi.txt pour revenir
  (lu avant WLC_UP, gardé par cfg_save). (3) Bogue : les clés avec `_` n'étaient jamais reconnues (orr 0x20 → 0x7F).
  (4) `wifi country` en simulation faisait planter le service. Essayé seulement en simulation QEMU (wifi.txt) ;
  rien sur la puce. Fusionné dans main et publié le 20/12 : armpi 2026.11.63 (sys/svc/wifi seul ; korin-package 747cf95).
  **.63 cassé** : le pilote tombait à la mise en route (faute FAR=0 après « [t=…] »), 3 relances puis abandon : le
  message ampdu était choisi dans x0 AVANT `bl stamp`, qui ne garde pas x0 (save_caller garde x1…). Piège : après
  stamp ou kputs, x0 est perdu. Corrigé le 20/12 (bea18dd6) ; la simulation QEMU ne passe pas par wl_setup.
  armpi .64 (publiée par l'utilisateur, ext4fs) garde ce pilote cassé : le corrigé ira dans la .66 (la .65 du 20/12 = .64 + les mots français du copilote de Koton seulement, pilote toujours cassé). Réparation
  sans réseau : copier le pilote sur la carte depuis Windows (partition 1 FAT32, sys\\svc\\wifi, ou
  korinARM\\sys\\svc\\wifi sur une carte double) ; fichiers donnés dans build/pi-wifi-fix/.
- **Réparation par /boot (20/12)** : / du Pi de l'utilisateur est en **ext4**, /boot seul en FAT32 (pas la carte
  FAT32 unique). init.c : `boot_fix()` lit le module `fix.txt` (« module /chemin ») et recopie vers / avant init2,
  une fois (/etc/bootfix.done). tools/pi/mkfix.py fait les modules ; donnés à l'utilisateur dans un zip avec un seul
  init.mod (init + fix.txt + fix0 = wifi corrigé, à la suite : pas de changement de config.txt). Essayé sous QEMU
  (copie identique, second démarrage sans copie). À faire : armpi .65 avec le wifi corrigé (et init.mod, init.c).
- **armpi 2026.11.66 publié le 20/12** (korin-package 78a206f) : sys/svc/wifi corrigé + init.mod (init avec fix.txt,
  sans modules de réparation). .64 et .65 (publiées par l'utilisateur : ext4fs, res/lang/fr.txt) portaient encore
  le wifi cassé. Le Wi-Fi remarche chez l'utilisateur après la réparation par init.mod. Speedtest Google du Pi
  ensuite : 37,8 Mb/s affiché, jusqu'à 88 ; le 37,8 n'est que la fin du test (le speedtest de Google montre la plus
  basse ; 90 % du temps haut, dit l'utilisateur) : pas un creux à chercher. Journal
  (« réception en une commande », « émission agrégée ») pas encore vu ; essai A/B ampdu_tx=0 à faire.
  Mesure suivante (20/12) : **110 Mb/s** au speedtest Google, pointe **15 Mo/s** (avant : 90 Mb/s, pointe 10 Mo/s).
