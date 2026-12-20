---
name: armpi-koton-ia
description: "Koton : « Composer avec l'IA » porté d'Onyx (15/11), /bin/llm sur OpenSSL, barre du haut placée à gauche des boutons de la fenêtre ; sur claude/x86-64-pc, publié (PC), posé sur D:, pas encore essayé dans l'OS"
metadata:
  type: project
---

15/11/2026, demande de l'utilisateur (sur le ZBook, Koton disait « SD:/bin/llm est celui d'Onyx ») : l'IA de Koton est portée.
`engine/ai*.cpp` d'Onyx tels quels (modèle Claude par défaut : claude-opus-5-5) ; `ui/ai_dialog.h` refait sur UIKit, suit
`llm` par `Dialog::onIdle` (ajouté dans view.h/.cpp) ; `src/bin/llm/main.cpp` = protocole d'Onyx + réseau POSIX/OpenSSL,
certificat vérifié. Paquet `llm` (avant [pc] / [armpi], qui prennent bin/), `app.koton` le demande ; koton 1.0.4, llm 1.0.0.

Barre du haut (`ui/chrome.h`) : le MASTER recouvrait le bouton d'IA (déplacé pour les boutons de la fenêtre sans lui) ;
maintenant placée depuis la droite avec `FRAME_CAP_W`, ce qui ne tient pas s'en va (DSP, libellé long de l'IA, bouton).

Publié le 15/11 (main 3547471, index du PC seul) : koton 1.0.4 (seul main remplacé dans l'archive publiée) et llm 1.0.0.
Les mots français sont dans res/lang/fr.txt, donc dans le paquet pc : ils n'arrivent qu'avec la prochaine publication de pc
(posés à la main sur D:). Le checkrepo de main refuse board = pc : le lancer avec le board accepté.

15/11 (suite, demande de l'utilisateur) : plusieurs clés par fournisseur, fenêtre « Clés d'API » (KeysDialog dans ui/ai_dialog.h :
fournisseur, nom, clé), liste déroulante des clés du fournisseur dans le dialogue d'IA ; settings.json `aiKeys`, l'ancien
`aiKey` repris. koton 1.0.5 publié (main 563034d, seul main remplacé). « Key » est traduit « Tonalité » (musique) : dire « API key ».

Piège (15/11, faute de page au démarrage de koton 1.0.5 chez l'utilisateur) : g_settings.load () tourne avant uikit_open ;
tout appel à un kit (TR = ui_tr) y saute par une table encore nulle. Corrigé en 1.0.6 (nameKeys après applyTheme).

**How to apply:** llm essayé seulement compilé pour Linux contre un faux service local (simple, chunked, 503, téléchargement,
-o) ; TLS réel et le dialogue dans Korin restent à essayer. Le Pi : build-koton.sh construit llm s'il trouve build/openssl, pas
essayé. Voir [[armpi-x86-pc]], [[armpi-pocketqi]].

**16/12/2026 : fournisseur « Claude Code »** (demande de l'utilisateur : utiliser claude cli plutôt qu'une clé d'API). `/bin/llm`
accepte `provider = "claude-code"` : il lance `claude -p --output-format json --no-session-persistence --tools "" --system-prompt …
[--model …]` (CLI = CLAUDECODE_CLI | /bin/claude | PATH, texte utilisateur sur stdin, CLAUDECODE et CLAUDE_CODE_CHILD_SESSION
retirés de l'env) et rend `result` dans la même ligne JSON. Koton : 8e fournisseur (ai.h/ai.cpp, `aiProviderKeyless`), liste
des clés désactivée pour lui. Essayé sur Linux avec le vrai claude 2.1.347 et un faux (erreur) ; pas essayé dans Korin (paquet
claude-code + connexion du compte requis, `llm` à reconstruire et republier, koton à monter de version). Si on annule, llm
est tué mais pas claude (orphelin jusqu'à sa fin).

**20/12/2026 : le copilote** (demande de l'utilisateur : porter dans Koton le copilote fait pour KotonStudio Windows,
C:\Projects\MusicTracker). `ui/copilot.h` (panneau de chat à droite, à la place du catalogue ; IA > Copilote, Ctrl+P ;
`ClaudeProc` posix_spawn + tubes non bloquants lus dans `onTick`) et `ui/copilot_tools.h` (une trentaine d'outils).
Protocole : `claude -p --input-format/--output-format stream-json`, `--tools ""`, `--mcp-config` avec un serveur de type
**`sdk`** (« koton ») : le CLI envoie `control_request` / `mcp_message` sur stdout, Koton répond `control_response` sur stdin,
après un `control_request` `initialize` avec `sdkMcpServers:["koton"]` (sinon les outils ne viennent pas). Une étape
d'annulation par message : `Doc::holdHistory` coupe les `checkpoint` pendant un outil. « Instruction IA... » : clic droit
piste / bloc / règle / Sections (`AiTarget`, `g_aiInstruction` dans arrange.h). **Changement** : le clic droit dans la
règle ouvre un menu (boucle + instruction IA) au lieu de basculer la boucle tout de suite.
Essayé : banc sans fenêtre sous WSL (les outils, annulation, enregistrer/relire) et une vraie session claude 2.1.334
(haiku : tempo/tonalité/accords, accord ciblé, MIDI joint) ; tools/pc/apps.sh koton (PC et ARCH=aarch64) compile.
**Pas essayé dans Korin** (paquet claude-code + connexion du compte) ni à l'écran (le panneau n'a pas été vu).
Publié le 20/12 : koton 1.0.16 PC (korin-package 679fd21) et 1.0.11 Pi (65d6038 ; Pi construit par tools/webkit/sysroot.sh puis build-koton.sh, aide copiée à la main dans l'arbre, pub.py --pi par le Python de Windows : sous WSL, getsize après os.replace sur /mnt/c échoue) ; les mots français du copilote seuls (arbre = les 41 lignes ajoutées) dans pc 2026.11.158 (4825fd1) et armpi 2026.11.65 (4bda55d), sur la .64 : **le correctif Wi-Fi du Pi annoncé pour la .65 viendra dans la .66**.

20/12 : « Claude Code : error_during_execution » dans le copilote (et « configuration error in ~/.claude.json: JSON parse
error » dans KorinStudio) venait d'un ~/.claude.json abîmé sous Korin (un bout de texte au milieu) : le supprimer a
suffi, la connexion (~/.claude/.credentials.json) est restée. Cause de l'abîme non trouvée (réécriture sans troncature,
ou deux claude en même temps ?). Le copilote montre depuis errors[], terminal_reason et la fin du stderr (koton 1.0.17
PC, korin-package d24dd53 ; 1.0.12 Pi, 136142a).
