---
name: armpi-second-cerveau
description: "04/12 : Cortex, second cerveau IA, mémoire des agents + séances Claude Code/Vibe, app neuve en Rust, portable Korin + Windows ; étude docs/etude/SECOND-CERVEAU.md, maquettes validées ; étapes 0 à 7 faites (moteur, commande cortex, briefing, import, serveur MCP, Claude Code et Vibe branchés, claude-acp, app cortex-ui sur le bureau et sous Korin, séances : cortex-agents et espace Séances) ; mémoire importée dans son dépôt CortexMemory"
metadata:
  type: project
---

Demande de l'utilisateur (04/12/2026) : un « second cerveau IA » dans Korin OS. Sa mémoire personnelle, structurée
par thèmes, que Claude ou Vibe connaissent **dès le démarrage d'une séance** (projet, connaissances, goûts, choix)
sans relire les fichiers du projet. Étude technique : `docs/etude/SECOND-CERVEAU.md`. L'étude de design et les
maquettes restent à faire, à valider avant le code (sa méthode habituelle).

Décidé par l'utilisateur pendant la discussion :
- **une app neuve**, ni un clone de claudecode.app ni de Vibe, pensée pour la mémoire ; **en Rust** (egui-korin) ;
- la partie mémoire s'inspire d'**Obsidian, Notion et OneNote** ; la fenêtre de conversation, de **claudecode.app** ;
- il crée lui-même notes, catégories, bouts de code et étiquettes ; l'IA cherche aussi par les étiquettes ;
- il y a des connaissances **transversales**, hors de tout projet ; la mémoire est **partagée entre agents** ;
- nom **Cortex** ; « À relire » : tout à relire au début, puis « accepter sans relire » par agent ; crochet hors de l'app demandé au premier lancement ;
- Windows : cadre le plus cohérent avec Windows (menu dans la barre de titre si elle n'a rien d'autre, sinon bande de titre de Korin avec icônes et menu dessous ou ☰) ; mémoire partagée = un Google Drive monté déclaré comme dossier, rien d'autre ;
- dossiers de mémoire : `HOME:/memory` par défaut, **paramétrable, un ou plusieurs** (dont `PUBLIC:/`) ;
- notes perso comprises, mais **seulement celles qu'il marque pour l'IA** (champ `ai:`, hérité de la catégorie) ;
- consolidation **à la demande**, par Claude ou l'agent à qui il la demande ;
- **ne pas toucher à claudecode.app** (pas de crate partagée) : Cortex a son propre code de conversation ;
- **portable : une version Windows au même design** (egui : egui-korin sous Korin, eframe sous Windows).

Proposé : `me/`, `domains/`, `projects/`, `personal/`, `inbox/` ; index SQLite FTS5 par compte et par machine ;
**briefing de démarrage** (`cortex brief`), commande `cortex`, serveur MCP stdio `cortex mcp`, compétence
`korin-memory` ; « À relire » (il ne savait pas : proposé tout à relire au début, puis « accepter sans relire » par
agent). Toutes les questions de l'étude technique ont leur réponse (§15).

**Why:** les agents perdent du temps et des tokens à refaire le contexte ; `.agents/memory` en est le prototype, mais
son index n'est qu'une liste.
Étude de design : docs/DESIGN-CORTEX.md ; maquettes docs/maquettes/cortex/maquettes.html et https://claude.ai/artifact/SEFVaoshcCrZt6j2FA4zxG (04/12, 14 écrans + jetons, vérifiées par Playwright). Ajouté le 04/12 : **un dépôt git comme dossier de mémoire** (clone, synchro auto ou à la main, conflits dans À relire, sous-dossier d'un dépôt).

Réponses du 04/12 au §9 du design : Windows B (fenêtre principale) et A (les autres), un seul rail, aperçu en direct comme Obsidian (plus Lecture Ctrl+E et Source), panneau « Ce que l'agent sait » ouvert par défaut.

**04/12 : maquettes validées, étape 0 faite** (§14.1 de l'étude) : espace Cargo `src/apps/cortex` (crates sous
`crates/`, comme claudecode, qui reste intact), `crates/cortex-core` = l'index SQLite FTS5 (la table fts garde le texte
pour snippet()), auto-essai `fts5check` 12/12 sur l'hôte et sous QEMU PC ; `tools/cortex/build.sh` (Korin : SQLite de
rusqlite bundled par la chaîne de Korin, LIBSQLITE3_FLAGS = config de dbkit, sans WAL/mmap/extensions ; deux verrous
Cargo.lock/Cargo.korin.lock ; TEST=1 ; WIN=1 mingw). Windows : fts5check 12/12 sur son PC (04/12 ; Wine KO dans le cloud).
**04/12 : étape 1 faite** (§14.2) : cortex-core complet (config/Places, en-tête, notes, synonymes, visibilité ai:,
secrets, index v2, verrou, git, moteur Memory : propositions, À relire, sync) ; 12 + 6 essais, verts sur l'hôte et
sous QEMU PC avec git (`CHECK=1` : cortex-unit, cortex-memory) ; zip Windows `cortex-etape1-windows.zip` envoyé.
Il a créé un dépôt GitHub privé **CortexMemory** pour sa mémoire (à déclarer `git =` ; pas encore touché, import
de .agents/memory à l'étape 2 s'il le veut). Piège QEMU : exécutable dans HOME:/ refusé → /bin de l'image.
**04/12 : étape 2 faite** (§14.3) : crate `cortex-cli` (commande `cortex`), `brief.rs` (projet par `paths:`, budget,
5 coupes), `import.rs` (`--from claude-memory`, `--from skills`), `cortex check` ; **les compétences dans la mémoire**
(demandé par lui : `skills/<catégorie>/<nom>/SKILL.md`, genre `skill`, catalogue dans le briefing, §2.6) ; compétence
`src/apps/cortex/SKILL.md` (korin-memory). Sans `--agent` : terminal = l'utilisateur, tube = agent inconnu.
QEMU PC : 13 + 2 + 6 verts, import réel 164 notes (63 s) + 31 compétences. Zip `cortex-etape2-windows.zip`.
Briefing de Korin OS (7 081 mots) envoyé à relire ; pas de `me/profile.md` à lui. Il a demandé si Cortex sera un
harnais : réponse = il orchestre les harnais existants (Claude Code, Vibe) et ajoute une couche autour ; un moteur
minimal pour un modèle local serait une étape facultative après la 7 (pas encore dans l'étude, en attente de sa
réponse). 
**05/12 : réponses** : **pas de harnais ni de moteur local** (Cortex orchestre les harnais existants) ; **import
dans CortexMemory fait** (stephaneweg/CortexMemory, main : 164 notes + 31 compétences, poussé avec son accord).
**05/12 : étape 3 faite** (§14.4) : `cortex mcp` (mcp.rs, 6 outils), `cortex setup claude-code|vibe` (le choix =
`[brief] outside` de config.toml, `brief --outside` ; Claude Code : crochet SessionStart + hors Korin `claude mcp
add`), `/etc/cortex/mcp.json` passé par /bin/claude (claude-code 2.1.330.11), libacp (serveur cortex dans
mcpServers, briefing de Vibe dans KORIN_VIBE_BASE_PROMPT via CORTEX_BRIEF_FILE, CORTEX_AGENT, KORIN_CORTEX=0 ; vibe
1.0.13, mai 1.0.2). Bancs sans vrai fournisseur : `tools/cortex/claudetest.py` (vrai Claude Code + faux modèle
fakeclaude.py ; Linux et `--pc` RÉUSSI ; Claude Code diffère les outils MCP : ToolSearch), `tools/cortex/acptest.py`
(libacp + faux agent ACP, Linux RÉUSSI). Vibe lui-même pas essayé (pas construit dans le cloud). Zip
`cortex-etape3-windows.zip` (essai-claude.cmd). Pièges trouvés sous Korin : `/bin/sh` de Korin perdait la sortie
des crochets (linuxhost 1.0.10 lance bash à sa place) ; « database is locked » quand le serveur MCP et le crochet
ouvrent l'index ensemble (busy_timeout avant tout, BEGIN IMMEDIATE). Claude Code 2.1.337 ne démarre pas sous
linuxhost (sincos…) : 2.1.330 épinglé.

**05/12 : étape 4 faite** (§14.5) : claude-acp sait le transport MCP **stdio** (`StdioServer` de claude_acp/mcp.py :
mcpServers de session/new et session/load, ou config.toml `transport = "stdio"` ; un process par serveur et par
dossier, relancé s'il tombe ; initialize 60 s) ; `CLAUDE_ACP_BRIEF` lu par `brief()` à la fin du bloc de la séance ;
libacp pose CORTEX_BRIEF_FILE + CLAUDE_ACP_BRIEF pour les profils claude et mai (vibe 1.0.14, mai 1.0.3 ; claude-acp
n'a plus de paquet à lui sur le PC, il est dans [mai]) ; `cortex setup claude-acp|mai`. Corrigé en passant :
session/load perdait les mcpServers de la façade. Essais : tools/claude/acptest.py (faux serveur stdio : lui-même
`--mcp-stdio`), oaitest.py, et tools/cortex/acptest.py `--acp-python PY` (le vrai claude-acp par libacp/acpdrive,
profil claude, sur fakeclaude.py) : tout RÉUSSI sur Linux. Il faut un Python avec le SDK anthropic 2.8.0 (un venv dans
le cloud). Pas essayé sous Korin (Python de Korin pas construit dans le cloud). Pour les essais sous la VM de
Korin, l'utilisateur dit (05/12) : prendre les dépendances (Python…) dans les paquets de Korin à installer sur la VM.

**05/12 : étape 5 faite** (§14.6) : `crates/cortex-ui` (egui pur : app.rs cadre, md.rs éditeur-lecteur, views/
note, category, review, snippets, tags, palette ; Givre/Onyx Noir, Inter + JetBrains Mono embarquées) et l'hôte
eframe `src/main.rs` (fonction `desktop` ; `--shot` comme claudecode/dev.rs ; `--frame app` = cadre B de Windows,
par défaut sous Windows). Moteur : liens par **titre** (find_by_name : slug puis titre replié ; rétroliens par titre),
`save` sans commit + `commit_note` en quittant la note. `tools/cortex/demo.py DIR` : mémoire des maquettes
(`CORTEX_HOME=DIR/home cortex-app`). Pièges egui 0.37 : un layouter de TextEdit ne doit rien ajouter au texte
(l'encadré `[!NOTE]` ajoutait son titre : panique du test) ; cases et liens réagissent à l'appui (au relâchement la
ligne est déjà active) ; un Panel dans un Panel (pied du rail) se place mal : dessiné à la main. Windows :
`cortex-etape5-windows.zip` (essai-app.cmd) construit, pas essayé sur le PC. Prochaine : étape 6 (egui-korin,
kh_token).

**05/12 : étape 6 faite** (§14.7) : hôte Korin dans `src/main.rs` (cfg korin : egui-korin, App faite à la 1re passe,
jetons `egui_korin::token(TJ_*)` -> `theme::Desktop` -> `Tokens::from_desktop`), barre de menus dans
`cortex-ui/src/menu.rs` (menu_text/menu_states/menu_command, Édition rendue par `menu::inject`), titre gardé
« Cortex ». Construit par `ARCH=x86_64 bash tools/cortex/build.sh` (patch hdrshot comme claudecode, `--exclude
cortex-app` pour les essais), essayé par `tools/cortex/pctest.py` (prep/run, THEME=onyx, compare ; la fenêtre fait
1264×754 à (12,42) de l'écran 1280×800). **Piège trouvé** : `menu::set_states` à chaque passe change le numéro de
série des menus d'Elegant -> choix de la barre refusés (E_AGAIN) ; corrigé dans egui-korin (n'envoie que si les états
changent). `CORTEX_TRACE=1` (export avant spawn:) + `out:S` de tools/python/pctest.py pour voir ce que fait l'app.
Prochaine : étape 7 (séances).

**05/12 : étape 7 faite** (§14.8) : `crates/cortex-agents` (moteurs Claude Code stream-json et ACP, `prep.rs` =
acp_home de libacp en Rust + recherche du programme et shebang sous Korin, comme korinstudio/agent.rs),
`cortex-ui/src/session.rs` (séance gardée en JSON dans <données>/sessions, `Live`, `--drive`) et
`views/seance.rs` (rail, fil, accords, `@note`, « Garder », panneau « Ce que l'agent sait », Nouvelle séance,
Clore). Essais : `tools/cortex/sessiontest.py` ici (claude + claude-acp d'un venv) et `--pc` (QEMU : Claude Code
2.1.330 par linuxhost, claude-acp sur les paquets **publiés** python 1.0.6 + vibe-data-1/2 téléchargés de la Release,
dépliés, puis `ARCH=x86_64 DEST=…/devtools BUILD_PYTHON=~/korin-cloud/python/…/python3.14 bash
tools/claude/build.sh`) : tout RÉUSSI. Pièges : exectest/run.sh demande `. ~/korin-cloud/env.sh` (sinon
mkkorindisk échoue sur FASM.EXE, silencieusement avec capture_output) ; le `grep` de Korin ne garde que le dernier
`-e` ; ne rien construire pendant un essai QEMU (TCG affamé : claude-acp s'arrête, les commandes dépassent leur délai). Windows construit, pas essayé (Wine KO). Vibe pas essayé (pas de faux Mistral). Prochaine : étape 8.

**05/12 : étape 8 faite** (§14.9) : vues de base de données (`views/dbview.rs`), graphe (`views/graph.rs`, nœuds
virtuels des catégories), « Ce que l'agent saura » (`views/brief.rs`, bouton d'un projet), consolidation à la demande
(`brief::consolidate_prompt`, une séance préparée, tout par propositions ; `[consolidate] agent`), capture rapide
(`views/capture.rs`, Ctrl+Maj+N ; Windows : Win+Alt+N global par `global-hotkey` ; Korin : à voir avec Elegant).
**Décision de l'utilisateur** : Vibe doit pouvoir prendre un point d'accès compatible OpenAI (URL, clé, modèle) :
`cortex-agents/src/vibe.rs` écrit `[[providers]]`/`[[models]]` dans config.toml de Vibe, la clé dans `.env` (600),
`VIBE_ACTIVE_MODEL` pour la séance ; essai sous QEMU par `tools/vibe/fakellm.py` (sessiontest `--tree` avec
bin/vibe-acp). **Piège** : ne **jamais** lancer `cargo fmt` dans `src/apps/cortex` (le code est mis en forme à la main,
lignes longues, pas de rustfmt.toml : tout le crate est reformaté) ; pour un fichier neuf,
`rustfmt --config max_width=160,use_small_heuristics=Max` s'en approche. Raccourcis de la capture d'écran
(`--key`) : noms d'egui (« Enter », pas « enter »). Prochaine : étape 9 (zip Windows, paquet Korin).

**06/12 : étape 9 faite** (§14.10) : paquet Korin `cortex` 1.0.0 (`[cortex]` avant `[pc]` dans packages-pc.ini ;
essai `tools/cortex/pkgtest.py` : dépôt d'essai signé d'une clé jetable, `sudo pkg add` avec un mot de passe de
shadow.ini, puis `pkg delete` ; `TELNET_USER` de exectest/run.sh pour le mode comptes de telnetd) ; zip Windows
`Cortex-1.0.0-windows.zip` (Installer.cmd + install.ps1, sans admin, menu Démarrer, PATH, désinstallation ; icône et
version par `build.rs`/windres). Retours de l'utilisateur, **décisions** : (1) les boîtes de choix de dossier sont
celles du système (`rfd` sur le bureau, celle d'Elegant sous Korin : `host::pick_folder`) ; (2) « invalid api key »
sous Windows avec Claude Code connecté à l'abonnement : en `-p`, ANTHROPIC_API_KEY passe devant la connexion ->
Cortex la retire quand ~/.claude/.credentials.json existe (`prep::ClaudeAccount`, `CORTEX_CLAUDE_AUTH=apikey` pour la
garder) ; (3) **sous Windows, seulement Claude Code et « Compatible OpenAI »**, sans Python : l'agent intégré
`cortex-agents/src/openai.rs` (Engine::OpenAi, ureq + native-tls, outils fichiers/commande avec accords, MCP par
`mcp.rs`, conversation dans `<id>.chat.json`) ; points d'accès au format de Vibe dans `<réglages>/agent/`
(`System::endpoints_home`) ; liste par plateforme `prep::agents()`. Essais : `fakeclaude.py` répond aussi en
`/v1/chat/completions` (même scénario) ; `tests/engines.rs` a un faux point d'accès et un faux MCP. **Piège** : l'app
de Korin n'a pas `--shot` (fenêtre ouverte : l'essai attend jusqu'au délai) ; `--drive inconnu` prouve qu'elle se
lance.

**07/12 : publié** (demande de l'utilisateur : « Cortex sur Korin pour PC ») : la branche fusionnée dans main, puis
`pub.py` : linuxhost 1.0.10 (sh -> bash), claude-code 2.1.330.11 (/bin/claude passe /etc/cortex/mcp.json), cortex
1.0.0 (`--new --tree build/pc/apps/sdroot`). Le cloud n'a pas `bin/linuxhost` ni `bin/claude` dans build/pc/sysroot :
un arbre minimal (`--tree`, linuxhost de `sh tools/linux/build.sh` strippé + src/sys/linuxhost/claude), claude-code
avec `--force` (ses besoins avaient changé). Pas fait : vibe 1.0.14 et mai 1.0.3 (libacp, claude_acp) restent à
publier (vibe : release = 1, l'envoi binaire passe mal par le proxy du cloud).

**07/12 : importer, choisir les dossiers** (§14.11 ; demandes : importer les compétences, « toutes les notes .md
d'un dossier de recherche (et ça les copie) », « comment choisir un dossier .git ») : `cortex skills [--import]`,
`cortex import DIR --from notes [--to] [--replace]`, `cortex folders add|remove` ; dans l'app, menu Fichier (I5 à I7)
et Ctrl+P : « Importer des compétences… », « Importer les notes d'un dossier… », « Dossiers de mémoire… ». Un dossier
local qui est un clone prend son `origin` dans `git =` (donc synchronisé) ; une adresse est clonée dans un fil, puis
`Memory::add_folder`. Captures : `--cmd import|import-notes|folders`, `--pick TAG=DOSSIER`. Publié le 07/12 : cortex
1.0.1 (`pub.py cortex --tree build/pc/apps/sdroot`). Puis la progression de l'import (`CopyJob`, `Memory::run_job` à chaque image,
« Arrêter » ; recherche des notes dans un fil ; `git commit --pathspec-from-file` au-delà de 100 chemins) : cortex
1.0.2, publiée le 08/12. 09/12 « la version windows est super lente » : git lancé à chaque image par la boîte des
dossiers (une console par lancement sous Windows). Corrigé en 1.0.3 : aucun appel système par image (vérifier avec
`cortex-app --bench N` sous strace, repères `/cortex-bench-start|end`), `git::no_window` partout, `Data::raw` (lectures
gardées jusqu'au rechargement), sonde `notify` (`cortex-ui/src/probe.rs`) au lieu du parcours toutes les 3 s (Korin le
garde). L'utilisateur avait demandé une réécriture en C# + Avalonia si la lenteur restait : à confirmer après essai. 17/12 (1.0.4) : sur le PC, l'app Vibe emporte les clés de
`.env` dans SON coffre (keyvault : un secret n'est rendu qu'au programme qui l'a rangé) ; Cortex garde sa copie dans
le sien par `/bin/secret` (`cortex-agents/src/vault.rs`), la passe à vibe-acp (`prep::vibe_key`), et la demande une
fois dans Nouvelle séance si elle manque. Essayé avec un faux `secret` seulement (le sysroot du nuage n'a pas le coffre).
Aussi : parties du briefing dépliables (texte gardé), supprimer une séance (menu Séance I43, « ··· », clic droit). Publiée le 17/12 : les paquets sont
maintenant dans le dépôt stephaneweg/korin-package (clone dans ../korin-package, `pub.py` y pousse) ; `pub.py` ne pousse
plus `main` de KorinOS si versions.ini est déjà à jour dans la branche (ne pas bumper versions.ini avant, ou fusionner
la branche dans main à part, avec l'accord de l'utilisateur). 19/12 (1.0.5) : « tremblement » du graphe : la relecture
de la mémoire relançait tout le placement ; maintenant reprise douce seulement si une note apparaît, premier placement
caché (barre), caméra qui glisse, répulsion par grille (`views/graph.rs`, essai `stays_still_when_reloaded`).

**How to apply:** suivre les étapes du §14 ; faire valider avant de passer aux écrans (étape 5). Correction faite en
discussion : korin-mcp est en **stdio**, pas en HTTP.

**01/01/2027 : évolution à l'étude**, `docs/etude/CORTEX-EQUIPE.md` (idée de FounderOS, pas son code) : faire de Cortex
« la mémoire et l'équipe » (Accueil, rôles, tâches, « À valider »). L'utilisateur veut deux usages : développement et
quotidien ; la gestion d'une petite activité, évoquée, est **laissée de côté** (sa décision du même jour). Rien n'est codé : attend ses réponses (§10), puis des maquettes.
Pour le développement, il veut confier **un projet complet** à une équipe d'agents (analystes fonctionnel et technique,
designer, UX designer, développeur, testeur…) : déroulement par phases et livrables validés, §4.1.
**Autonomie (décidé)** : les agents se parlent et décident entre eux ; ils ne viennent vers lui que si c'est absolument
nécessaire. Proposé : rendez-vous au cadrage et à la livraison seulement, décisions écrites, enveloppe et enfermement.
Maquettes du 01/01/2027 : docs/maquettes/cortex/equipe.html (7 écrans), https://claude.ai/artifact/Ekc9XC3DXzE33AoEMwrMW4 ; à valider avant de coder.
Maquettes validées le 01/01/2027 (« On peut continuer »). **Étape 1 faite** : l'Accueil (`cortex-ui/src/views/work.rs`, `Route::Work`,
écran d'ouverture), Ctrl+1 Accueil et Ctrl+2 Mémoire (avant : Mémoire, Séances). Ni construite ni essayée sous Korin et Windows ; rien de publié (versions inchangées).
**Piège** : les touches d'une séance (Entrée accorde, Échap refuse) se lisaient même sous une boîte ouverte : Entrée dans « Nouvelle séance »
ou la palette accordait la demande cachée derrière (1.0.5 et avant). Corrigé par `top_modal_layer` ; test `keys_of_a_dialog_do_not_answer_the_agent`.
