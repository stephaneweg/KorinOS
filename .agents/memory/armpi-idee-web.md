---
name: armpi-idee-web
description: "Idée du 13/11 pour plus tard : serveur web avec PHP sur Korin (porter Apache si possible) et un outil de développement web (HTML, XML, JS, CSS) qui lance ce serveur dans le dossier du projet, à la WebMatrix"
metadata:
  type: project
---

Le 13/11/2026, l'utilisateur a noté pour plus tard deux outils :
1. **Un serveur web avec PHP** : voir si on peut **porter Apache httpd** (avec PHP).
2. **Un outil de développement web** (HTML, XML, JavaScript, CSS) qui peut **démarrer ce serveur web dans le dossier du projet**, « un peu comme WebMatrix » (l'ancien outil de Microsoft livré par Web Platform Installer).

Pistes notées le 13/11 (pas encore étudiées) : Apache a besoin d'APR/APR-util, PCRE2, OpenSSL (mod_ssl ; OpenSSL déjà construit pour le PC), d'un MPM adapté à libposix (prefork demande fork, event demande epoll : peut-être worker sur poll) ; PHP en mod_php ou en FastCGI (php-fpm), et `php -S` (serveur intégré) peut suffire pour l'outil de développement. L'outil pourrait être une app UIKit en C++ ou une extension du Studio Avalonia ([[armpi-ide-avalonia]]), avec aperçu dans Jet ([[armpi-webkit]]).

**Why:** faire du développement web sur Korin, sur le PC comme sur le Pi.

**How to apply:** placé le 13/11 juste avant Godot (après le GPU NVIDIA). Dépend de Jet pour l'aperçu, et du réseau (Wi-Fi du PC). Voir [[armpi-x86-pc]], [[armpi-posix-par-necessite]].

**Précisions du 13/11 (soir)** :
- **.NET aussi** : le serveur web et l'outil de développement devraient supporter .NET (sites ASP.NET Core, Kestrel ou derrière Apache), puisque Korin aura .NET ; donc PHP **et** .NET.
- **Design d'abord** : faire appel à un designer (étude de design, maquettes) pour un outil « vraiment léché, bien pensé, pro et facile à utiliser » — même exigence que la finition du Studio ([[armpi-ide-avalonia-finition]]).
- **Puis l'analyse technique** décide de la technologie de l'outil : **Avalonia ou C++ natif** (UIKit) ; pas décidé d'avance.

**14/11 : décisions** : serveur web **maison** (pas Apache : plus facile à intégrer à Korin et à l'éditeur), PHP et .NET ; l'éditeur s'appelle **WebStudio** ; serveur + WebStudio **avancés avant SDL** dans le plan du PC (après .NET et Vibe), plus juste avant Godot.
**14/11, précisions** : un **applet du panneau de configuration** pour le serveur : ajouter des **sites** comme dans IIS (dossier racine, **plusieurs bindings** : nom d'hôte, port, schéma). **D'abord sans PHP ni .NET**, mais une interface de gestionnaires prévue dès la création pour les brancher facilement. **WebStudio couvre la syntaxe PHP et C#** (sites PHP et ASP.NET).
**14/11, certificats** (dans l'applet, sur OpenSSL) : générer un auto-signé, créer un CSR (avec sa clé privée), intégrer le certificat reçu du fournisseur (et sa chaîne), l'associer aux bindings https.
**14/11, Let's Encrypt** : client ACME intégré au serveur (HTTP-01 servi par lui, renouvellement auto à 30 jours de la fin, staging pour les essais ; DNS-01/jokers plus tard).
**14/11 (après-midi) : WebStudio en C++ natif sur UIKit** (choix de l'utilisateur, pas Avalonia/.NET). Étude de design faite :
`docs/DESIGN-WEBSTUDIO.md`, maquettes https://claude.ai/artifact/JrC2yQS1RtJsw71MjNFeS5 (six écrans : espace de travail A
avec aperçu intégré recommandé, accueil, nouveau site, variante B Jet à côté, 800x600, applet Serveur web). **En attente de
validation** : questions du §7 (A ou B, SD1:/sites, rechargement, rail, couleurs du code en Noir et WARNING sur blanc, icône,
écran 1920x1080). Contrat demandé au serveur maison (§5.4) : instance privée 127.0.0.1 port libre, journal structuré,
mode dev avec rechargement, configuration des sites partagée avec l'applet. Sources des maquettes : seulement dans l'artifact.
**14/11, réponses à l'étude** : aperçu SÉPARÉ (révisé le même jour, remplace « Jet intégré ») : F5 lance le serveur
et ouvre Jet juste à côté (maquette 4), onglet du site réutilisé, rechargement par script injecté par le serveur (SSE) ;
à faire : service jet (ouvrir dans le Jet lancé), placement des fenêtres (UIKit ne sait pas déplacer sa fenêtre) ; sites dans SD1:/home/sites ; rechargement à l'enregistrement seulement ;
à gauche l'arbre seul (double-clic dossier = déplier/replier, double-clic fichier = ouvrir ou montrer son onglet), pas
de rail ni de plan (recherche dans le panneau du bas, Git par Site › Git…) ; icône violette </> ; ZBook 1920x1080.
UIKit : UKC_LABEL prend ACCENT_VIVID en thème sombre (uk_area.c + uikit_area.inc, pas compilé) ; texte en WARNING =
mélange avec TEXTE1 par ui_mix (convention, pas de jeton nouveau).
**14/11 soir : serveur webd FAIT et PUBLIÉ** (docs/WEB.md) : src/sys/webd (C, libposix, OpenSSL), sys/webd (init2) + bin/webd
(commandes : un programme de SD0:/sys lancé par bash passe par init2, sortie au journal), SD0:/etc/web/sites.ini, certs dans
SD0:/etc/web/certs, `webd --dev` pour WebStudio. Volets installés de Réglages (décision utilisateur : découverts, installés
par le paquet, affichés dans Réglages) : SD0:/sys/applets/*.so, dlopen, control.h APPLET_ABI 1, Réglages en -rdynamic
(tools/pc/apps.sh). Vérifié sous Linux (curl, ASan) et Korin PC sous QEMU (usb-net, telnet, capture). Publié sur main :
webd 1.0.0 + pc 2026.11.2 (seul control remplacé, publication partielle, scratchpad pub_webd.py). Pas fait : Pi (build
AArch64, control hôte), clics du volet, Let's Encrypt, PHP/.NET. tools/sys/build_c.sh saute les dossiers avec posix.conf.
**14/11 : Let's Encrypt REPORTÉ** (demande de l'utilisateur : « à noter pour plus tard ») : pas de client ACME dans webd 1.0.0.
À faire alors : compte (conditions acceptées), commande, défi HTTP-01 servi par webd (/.well-known/ déjà laissé passer),
CSR, certificat et chaîne, renouvellement à 30 jours de la fin, bouton « Let's Encrypt… » dans le volet ; essais d'abord
avec Pebble en local puis staging, jamais la production sans l'utilisateur ; chez lui : domaine vers son IP publique et
port 80 de la box redirigé vers le ZBook.
**14/11 soir : WebStudio première version** (src/apps/webstudio, docs/DESIGN-WEBSTUDIO.md §8) : accueil, Nouveau site,
arbre, onglets, couleurs XML/C# d'UIKit, webd --dev (bin/webd, tubes : journal en bas, « reload » à Ctrl+S), F5 = Jet,
recherche, Git, Publier. Vérifié sous QEMU (captures), pas les clics ni Jet. Paquet PC webstudio 1.0.0 (needs webd) publié sur main le 14/11 (scratchpad pub_app.py : ajout d un paquet neuf).
**14/11 nuit : modèles de sites** : paquet webstudio-templates 1.0.0 (7 modèles : portfolio, restaurant, launch, blog,
resume, docs, event ; src/apps/webstudio/data/templates, {{SITE}} {{YEAR}} {{INITIAL}}) + webstudio 1.0.1 (Nouveau site
les découvre ; --new NOM MODELE), publiés sur main (eea0a91). packages-pc.ini : [webstudio-templates] puis [webstudio]
explicites (sinon [*apps] saute une app dont un fichier est déjà pris). Script scratchpad pub_app.py : ajout ou mise à
jour d'un paquet (--prefix, --exclude, --version). Session séparée lancée pour « renommer » dans Fichiers (F2).
**14/11 : modèles 2.0.0** : l'utilisateur voulait des modèles « vraiment beaux, comme le programme de Mac OS X »
(iWeb) : six thèmes riches et originaux (travel, chalkboard, darkroom, watercolor, gazette, studio) + resume et docs
gardés ; polices @fontsource (OFL), photos Commons CC0 (`incategory:CC-zero incategory:Quality_images`, en-tête UA),
textures numpy (bruit 1/f par FFT, sans couture). Tableau dans DESIGN-WEBSTUDIO §8. webstudio 1.0.2 : {{INITIAL}} UTF-8.
**14/11 soir : modèles 3.0.0 + palettes** : l'utilisateur a demandé d'autres modèles « inspirés de kotonstudio.com,
kotonviolins.com, le site de Korin » (ses sites) et des modèles paramétrables (palette de couleurs). Ajoutés : software,
maker, project, stage ; palettes pour les 12 (css/palette.css + palettes/<id>.css + lignes palette= de template.ini) ;
WebStudio 1.1.0 : liste et pastilles dans Nouveau site, Site › Palette…, --new NOM MODELE PALETTE. Outils (scratchpad,
pas dans le dépôt) : engine.py (les couleurs d'un CSS -> variables, vérifié pixel à pixel), mock.py (captures « Orbe »).
Piège : build/pc/apps/sdroot garde les dossiers de modèles retirés -> les effacer avant sysroot_apps.
**23/12/2026 : WebStudio 2 écrit** (à la WebMatrix 3, réécriture complète, carte blanche de l'utilisateur) : état, essais
faits et pas faits dans docs/DESIGN-WEBSTUDIO.md §9. Les nouveaux glyphes du ruban (`res/icons/glyph-tb-*`) sont dans le
paquet **pc** : publier `webstudio` 2 demande aussi `pc` (et `webstudio-templates`, dont les aperçus ont changé).
Piège trouvé en route : usbd jetait les envois USB vides sur xHCI, une trame réseau de 64 octets ne partait pas (corrigé).
Publié le 23/12/2026 : pc 2026.11.163 et webstudio 2.0.0 (PC), manuscript 1.4.1 (PC et Pi). `webstudio-templates` 3.1.0 (les
aperçus des modèles) est prêt mais va dans la Release : il faut la branche jetable `release-upload/…` (docs/PAQUETS.md).
Icônes de la bureautique refaites le même jour (tools/icons/art.py) : une tuile franche par app, une forme blanche, un
seul accent chaud ; Base, Diagram et Folio n'en avaient pas. Le modèle est celle de Manuscrit, que l'utilisateur aime.
