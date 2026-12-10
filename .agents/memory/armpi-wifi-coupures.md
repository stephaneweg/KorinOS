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
