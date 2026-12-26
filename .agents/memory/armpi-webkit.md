---
name: armpi-webkit
description: "Portage de WebKit (Jet d'Onyx) sur ARMPI : état au 30/10/2026, scripts, IPC du noyau (0x70-0x7D), Jet commencé"
metadata:
  node_type: memory
  type: project
  originSessionId: 5720a561-b887-4de4-aad5-6b04aff7366c
  modified: 2026-10-30T00:47:01.910Z
---

- Scripts WSL : tools/webkit (env.sh, build-deps, build-jsc, build-webcore, build-wctest, build-wk2test, build-jet, build-media, build-ui, stage.sh) ; sorties ~/armpi-webkit-build ; build.ps1 recopie build/webkit/sdroot (dans un worktree : copier build/webkit du depot principal).
- Fait et vérifié QEMU : deps, jsc C_LOOP, WebCore (wctest), son -> AudioKit, uikit.h généré, chargeur d'images.
- 30/10/2026 (branche worktree-agent-a12527a311bc7a638) : IPC entre process dans le noyau (src/kernel/ipc.asm, appels 0x70-0x7D : poignees par process, canaux SEQPACKET/STREAM/DGRAM avec anneau 64 Ko, SCM_RIGHTS, HANDLE_WAIT = poll noyau, memfd/shm_open + SHM_MAP en regions VMK_SHARED, heritage HANDLE_INHERIT/HANDLE_LIST) + libposix (ipc.c...). posixtest ipc 27 PASS. WebKit2 tourne : wk2test (UI+web+reseau) peint page1.html. libWebKit.a n'a pas eu besoin d'etre recompile (en-tetes posix inchanges).
- Jet commence : src/extra/onyxports/jet (engine_webkit.cpp d'Onyx, main.cpp habillage UIKit ecrit pour ARMPI, present.c sur la surface attachee ui_surface) ; build-jet.sh -> SD0:/apps/jet.app. Verifie QEMU (pages locales, molette). Reste : menus, redimensionnement, telechargements/console, reseau reel https sur le PocketTerm.
- Adresses WebKit : /chemin (file://SD0:/x invalide). Essai QEMU de Jet : mettre SD0:/apps/jet.app/main dans sdroot/etc/startup.txt (sh n'a pas de &), puis le remettre.
- armpi_remote telnet : "@600 commande" pour une attente > 60 s (preload de 95 Mo).

**21/11 : fluidité de Jet (PC) sur Netflix/Disney+** (l'utilisateur : défilement et agrandissement des vignettes
saccadés ; Spotify, Wikipédia fluides). Analyse dans docs/WEBKIT.md « Fluidité sur Netflix et Disney+ » : le GPU ne
fait que composer ; dessin Skia logiciel, relecture glReadPixels, copies d'Elegant ; tout sur le fil principal du
process web (pas d'async scrolling) ; pas de couche pour les transforms 3D. Bug trouvé : les interrupteurs
SD:/etc/web-gpu-* sont morts depuis l'arbre unique (vfs refuse « NOM: ») ; patch 0012-switch-paths appliqué à
~/korin-webkit-x86_64/webkit-gl (cloud), pas construit. Les variables ONYX_WEB_GPU_* marchent. En attente : les
journaux de l'essai A/B (ONYX_WEB_GPU_3D=1) sur le ZBook.
**22/11 : mesures sur le ZBook** (Claude Code sous Korin, docs/agents/JET-MESURES.md) : la composition GPU attend
(15-45 ms/image, CPU 1 ms, NOCORES 1-8 ms) ; piste intelgpu (un lot à la fois, attente du CSB « repos » jusqu'à 50 ms).
Deuxième série demandée (journal du service, intelgpu status avant/après). Disney+ : 2 × 25 s d'attente dans le cadre
login.disney.com. Symboles : ~/korin-webkit-x86_64/webcore/bin/jet = paquet jet 1.4.3 (cloud). Pièges : lancée du
Terminal, une app écrit sur sa sortie (pas au journal) ; `journal` écrit /journal.txt ; `>` seul : les process de Jet
s'écrasent (position non partagée ?), passer par un tube.
**22/11 (suite) : publié** pc 2026.11.89 (intelgpu : temps des lots dans `intelgpu status` + IG_OP_TIMES, repos
attendu sur place 200 µs, attente finie répondue tout de suite ; hidmanager Ctrl+lettre), jet 1.4.4 (libposix de
pc .88, patch 0012, ligne `web: gpu: gl:` avec ONYX_WEB_GPU_DEBUG ou /etc/web-gpu-debug), claude-code 2.1.330.5
(Ctrl+Q rendu, libposix neuve). Méthode pc sans tout reconstruire : l'initrd publié modifié membre par membre
(tarfile ustar), `pub.py pc --tree <dossier> --boot <dossier avec korin/initrd.tar> --only …` (sans --boot, pub
prend build/pc/esp, périmé ici). Rust : cargo ne relie pas après un libposix neuf (toucher main.rs). En attente :
mesures du ZBook (lignes gl:, intelgpu status avant/après un défilement de Netflix).
**22/11 : mesure du ZBook avec pc .89** : `intelgpu status` après Netflix : attentes des clients 26 ms en moyenne,
50,7 au pire ; « moteur » 7,7 / 50,7 ms ; fin -> repos 0 (le repos suit tout de suite). Cause : le fil du moteur
dormait 50 ms (délai décidé avant le lot) et une fin de lot arrivée pendant le traitement de la précédente est perdue :
**le noyau du PC (src/kernel/core/hw.c) remet `raised` à zéro dans sys_irq_wait et sys_irq_ack** — un défaut qui
peut toucher tous les pilotes (nvme, usbd, hda, iwl…) ; pas corrigé dans le noyau (autre session, risque). Contourné
dans intelgpu (d57ee0f) : 1 s après une activité, sommeil de 1 ms ; publié pc 2026.11.91. À mesurer de nouveau.
Pour recueillir les messages d'une app lancée au Terminal : `2>&1 | cat > fichier` (grep peut garder sa sortie).
**22/11 : pc .91 mesuré sur le ZBook (Netflix)** : attente des clients 0,22 ms en moyenne (3,7 au pire), moteur
0,27 ms (au lieu de 26 / 50 ms et 7,7 ms) : le contournement d'intelgpu marche. Restent des 50 ms pour le premier lot
après plus d'une seconde de repos (le défaut de sys_irq_wait, noyau).
**Régression libposix trouvée (pour la session des tubes, d552ab2)** : après un `execv` (app web Netflix -> Jet), la
sortie d'erreur des process lancés ensuite par posix_spawn (le process web de Jet) ne passe plus par le tube hérité du
Terminal (`/apps/netflix.app/main 2>&1 | cat > f` : seules les lignes du process UI) ; Jet lancé directement : bon.
Reproduit sous QEMU (jet 1.4.4, libposix de pc .88). Avec jet 1.4.3 (libposix d'avant), ça passait.
**22/11 : Disney+ (investigation de l'utilisateur, autre session)** : les 2 × 25 s = le WebSocket du SDK de Disney
dans Jet ; le SDK attend deux fois 15 s avant de se rabattre (puis recommence sur /fr-fr/home). La même poignée de
main en Python reçoit 101 Switching Protocols : suspect, la vérification de la réponse par le client WebSocket du port
curl (Connection: Upgrade en TLS avec ALPN h2) — WebCore/platform/network/curl. Écartés : OneID, worker Datadog,
workers de blob, cookies tiers, en-têtes du navigateur.
**22/11 : Disney+ corrigé (patch 0013)** : WebSocketExtensionParser::consumeToken n'avançait pas m_data (consumeSpan
sur une copie) : toute réponse avec Sec-WebSocket-Extensions échouait. Vérifié sous QEMU (serveur local, contre-essai
1.4.4 en échec). jet 1.4.5 construit dans le cloud, pas publié (accord de l'utilisateur). Détails :
docs/agents/JET-WEBSOCKET-DISNEY.md. Apps web 1.0.1 (fenêtre normale) et claude-code 2.1.330.6 (volet, terminal,
cloud, file) publiés.
**22/11 : SDK de Jet publié** (docs/agents/JET-SDK.md) : jet-sdk-1.4.6-{1,2,3}.zip dans la Release « packages »
(workflow release-upload.yml étendu aux .zip). Installé par tools/webkit/jet-sdk-get.sh dans /devtools/jet-sdk ;
jetbuild (un lot unifié) et jetlink (-> /tmp/jet-main) avec le GCC de Korin. Pièges de sa construction : en-têtes de
libposix retirés (le GCC de Korin a les siens), liens symboliques -> en-têtes d'une ligne, cmake_pch.hxx et
onyx-cc.specs réécrits. Lier sous QEMU vers le disque : délai dépassé du service de fichiers (170 Mo) -> /tmp.
**22/11 : TF1+, résultats de l'agent local** (docs/agents/JET-TF1-ETAPES-RESULTATS.md) : « other » ≈ 400 ms par
mise à jour lourde ; compositing layout, layer flush, observateurs innocents. « other » = surtout le layoutIfNeeded()
du milieu de Page::updateRendering (après les requestAnimationFrame), non chronométré dans 0014. Patch 0015
(style/mise en page séparés, partout) construit dans le cloud.
**22/11 : jetlink vérifié dans Korin** (QEMU, 8 Go, sortie dans /tmp) : ld code 0 en ≈ 8,5 min, le Jet obtenu
démarre. jet 1.4.7 publié (0015) ; note pour l'agent local : docs/agents/JET-TF1-ETAPES-2.md.

**27/11/2026, WOFF2** : le WebKit de Jet était construit sans WOFF2 (`USE_WOFF2 0` d'OptionsOnyx.cmake) : les polices
web WOFF2 ne se chargeaient pas (texte retombé sur DejaVu, icônes de claude.ai en rectangles). Jet 1.4.19 : woff2 1.0.2
de Google (tools/webkit/ports/woff2/build.sh, patch 0019 : USE_WOFF2 ON + find_package(WOFF2)), lié (woff2dec,
woff2common avant brotlidec : build-jet.sh, jet-sdk.py). Dans le cloud : UnifiedSource-platform-45 et -58 recompilés
(jetobj.sh) avec cmakeconfig.h du SDK à USE_WOFF2 1, libwoff2dec.a dans le sysroot du SDK, `ar s` sur libWebCore.a.
**27/11 soir, icônes de claude.ai** : leur police (« Anthropicons », variable wght/opsz, 516 icônes en PUA) est déclarée
`format("woff2-variations")` ; sans ENABLE_VARIATION_FONTS (0 chez Onyx), supportsFormat de FontCustomPlatformDataSkia
refusait tout format « -variations » : police jamais chargée (« preloaded but not used »), rectangles. Patch 0020 :
ces formats acceptés (Skia applique les axes quand même). Jet 1.4.20 ; UnifiedSource-platform-58 recompilé.

**Plantage à voir (29/11/2026, journal du ZBook)** : glisser des fichiers (de Fichiers) vers la barre de saisie de
Claude (claude.ai) dans Jet : le process de l'**interface** (pas le process web) s'arrête sur une faute de page à
une adresse nulle (« process 65 (jet) arrêté : exception 14 … à 571b01a9ab, cr2 0 ») ; les autres process de Jet
finissent proprement. Adresse dans la zone des kits et bibliothèques (ASLR) : à reproduire sous QEMU (glisser-déposer
de Fichiers vers une zone de saisie de fichiers d'une page) pour la rattacher à une fonction.

**02/12/2026, Messenger lent** : WebSockets `wss` de Jet, les messages arrivés groupés restaient dans les tampons TLS
jusqu'au paquet suivant ; envoi retardé de 20 ms. Patch 0021 (essayé sur le ZBook avec le SDK 1.4.8, publié dans jet 1.4.24) ;
essai : tools/webkit/tests/latency/run.sh ; docs/WEBKIT.md « Messenger lent ».
Même jour : Messenger restait en chargement (aussi avec 1.4.22) : dans un worker, `WebAssembly.instantiate` ne
répondait jamais (boucle du fil jamais tournée : patch 0022, `OS(ONYX)` à côté de `OS(WINDOWS)`) ; après, le code PIN
s'affiche. SDK 1.4.8 sur le ZBook : un essai à jour demande les surfaces (0017), les sources de Jet et skia-dev.
Même jour, lenteur face à Linux : cache HTTP disque toujours vide (std::filesystem::space non implémenté ; patch 0023
+ modèle de cache navigateur) ; malloc très lent à plusieurs fils (verrou de libposix sans attente active ; réserve par
fil prototypée dans tools/webkit/tests/latency/tcache.c) ; numberOfProcessorCores rend 1. docs/WEBKIT.md « Plus lent
que sous Linux ».
02/12 (suite) : le premier 0023 faisait mourir le processus réseau à la relecture du cache (pas de lien physique ;
fileTimes sans branche) : corrigé et commité (branche claude/jet-messenger). libposix : réserve par thread
(malloc_cache.c) et verrous à attente active, essayés sur le ZBook, commités (c1617780), publiés dans gcc 1.0.17 PC (docs/POSIX.md).
Piège des essais : netd garde le port d'un serveur qui vient de finir ; les messages d'abort des process de Jet sont
au journal du noyau, pas dans la sortie.

02/12 (arrêt) : état et reste à faire dans docs/agents/JET-MESSENGER.md. self_path par /proc/self/exe : corrigé dans jet 1.4.25 (25/12 : lu avant le chdir ("/") de main.cpp).
24/12/2026 : **jet 1.4.24 et gcc 1.0.17 publiés pour le PC** (cloud, essayés sous QEMU : ws/wss, feat, cache disque ; pas
sur le ZBook). Pièges : les pages d'essai doivent être en https depuis l'invité (10.0.2.2 n'est pas une origine sûre) ; construit
sans build/pc/linux/cdmhost, pub.py garde cdmhost et cdmupdate déjà publiés.
25/12/2026 : **pc 2026.11.164** : ses 18 programmes liés à libposix refaits (tools/pc/apps.sh, OpenSSL, libsmb2), --only ces
fichiers. glkit.so et vkkit.so n'ont pas libposix : ils prennent malloc et le reste au programme (glkit_imports.c), pas de
Mesa à refaire.
**08/12/2026, menu du clic droit (jet 1.4.23, fe9f38d3, publié 8f21992a)** : demande de l'utilisateur (copier texte
et image, ouvrir dans un nouvel onglet, enregistrer sous). WebKit a ENABLE_CONTEXT_MENUS 0 : le menu est fait dans
main.cpp (cx_*), d'après engine_hit_urls et un script (texte choisi, champ) ; octets par engine_resource
(WKFrameGetResourceData), images décodées par Skia (engine_decode_image : PNG, JPEG, WebP ; pas de GIF), repli :
téléchargement caché dans HOME:/jet/cache. main.cpp est compilé avec le préfixe de WebKit : pas de new/delete hors
de config.h. Essayé sous QEMU (`tools/llamacpp/pctest.py prep --app … --home …`, spawn2:, rclick:), pas sur le ZBook.
**Construire Jet dans WSL (ce PC), pièges du 08/12** : l'arbre local datait du 20/11. (1) les patchs vont dans
`~/korin-webkit-x86_64/webkit` (fetch.sh), webkit-gl n'est qu'une copie faite si absente (puis enable-webgl.py) :
appliquer à la base et refaire la copie ; (2) le cache de CMake garde USE_WOFF2=OFF et les drapeaux sans Tiger Lake
(build-webkit.sh passe maintenant -DUSE_WOFF2=ON ; les drapeaux : CMAKE_C/CXX_FLAGS du cache) ; (3) `build-deps.sh`
complet avant (Skia : polices dans /res/fonts, sinon pages sans texte) ; (4) FFmpeg de Jet vit dans
/tmp/korin-ffmpeg-jet-x86_64 (perdu au redémarrage de WSL : build-media.sh). Reconstruction complète : ≈ 2 h à -j6
(11 Go de mémoire dans WSL).
**09/12/2026 : Jet du Pi avec le JIT de JSC** (Baseline, DFG, FTL, Wasm BBQ et OMG ; tools/mesa/build-webkit.sh,
avant : OptionsOnyx.cmake coupait tout, LLInt seul). Construit dans le cloud (JOBS=4 : 65 min pour WebCore, ~/armpi-mesa/out/webcore),
Jet 125,6 Mo. Sous QEMU raspi4b, page de calcul (fib, boucles, crible, mandelbrot, objets, tri) : 4028 ms sans JIT
(javascript=sans) -> 704 ms avec (javascript=complet), mêmes résultats ; le noyau note « w^x : jet … 16392 Ko » (journal).
Pas encore sur le vrai Pi (fautes de cache du JIT invisibles sous QEMU). webapp.txt : « javascript = complet » pour
Spotify, Netflix, Disney+, Prime Video, TF1+ (webapp.cpp l'applique avant les process web) ; le Jet du PC l'ignore tant
qu'il n'est pas reconstruit avec webapp.cpp du 09/12.
**10/12/2026 : claude.ai plante dans le Jet du Pi (JIT)** : journal « FATAL: Thread::suspend(): Onyx cannot suspend a
thread », process web code -6, Jet revient à l'accueil. Cause : sur ARM, CalleeGroup::installOptimizedCallee (Wasm
BBQ/OMG/OSR) appelle barrierInstructionCacheOnAllThreads -> Thread::suspend (no-op sur x86-64 : le PC n'est pas
touché). Pas les VMTraps (HAVE(MACHINE_CONTEXT) est off pour ONYX : traps par sondage). Correctif 13cf096c : jit.h
met JSC_useBBQJIT/useOMGJIT=false sur aarch64 (Wasm par IPInt). QEMU : page Wasm, Jet publié tué en 11 s, nouveau OK.
Vrai correctif à faire : appel noyau type membarrier(SYNC_CORE) (IPI aux cœurs qui font tourner le process :
sched_cpu_runs + arch_cpu_kick) et Thread::barrierInstructionCache pour OS(ONYX) dans WTF.
26/12/2026 : **jet 1.4.26 et spotify 1.1.2 publiés pour le PC** (cloud, arbre WebKit refait de zéro : 1 h 25 sur 4 cœurs, dont
75 min pour WebKit) : la carte de lecture rend la fenêtre (src/lib/minicard). Essayé sous QEMU avec une fausse page de lecteur
(url de webapp.txt changée dans le disque d'essai, éléments data-testid de Spotify), jamais avec le vrai site ni un compte.
pub.py jet : --only apps/jet.app/main (l'icône rendue dans le cloud diffère de celle publiée).
