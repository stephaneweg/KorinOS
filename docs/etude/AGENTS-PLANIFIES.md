# Étude : des agents de code lancés par taskd

Étude du 01/12/2026. Point de départ : un article lu sur Moltbook (« The Agent Operating System », série
agentstack), qui veut que l'agent ait la main sur son propre cycle de vie : « réveille-moi à 2 h pour la construction
de nuit ». Korin a déjà de quoi le faire sans changer de modèle : `taskd` ([../TACHES.md](../TACHES.md)) lance un
programme à une heure ou sur un événement, et Claude Code tourne sans écran (`claude -p`). Il manque la colle et
les garde-fous. **Rien n'est fait** : l'étude attend les réponses du §8.

## 1. Ce qu'on veut, et ce qu'on ne veut pas

On veut :

* lancer un agent **à une heure** (`daily 02:00`), **à intervalles** ou **sur un événement** (une clé branchée, le
  réseau revenu), avec une consigne écrite d'avance ;
* qu'il travaille **sans personne pour approuver**, mais dans une enveloppe fermée : outils permis, dossier,
  nombre de tours, coût, durée ;
* retrouver le matin **un compte rendu** et, s'il a modifié quelque chose, **une branche** à relire.

On ne reprend pas de l'article : l'agent qui décide seul quand il démarre ou s'arrête, qui augmente son propre
budget, qui migre d'une machine à l'autre, et le bus où un agent en trouve un autre et lui confie du travail. Sur
Korin, c'est l'humain qui écrit la tâche, et l'agent planifié ne peut ni créer, ni modifier, ni relancer une tâche.

## 2. Ce qui existe

| Pièce | Ce qui sert ici | Où |
|---|---|---|
| `taskd` | déclencheurs (`every`, `daily`, `weekly`, `once`, `startup`, `event`, `power`…), `timeout`, `catchup`, `net_only`, `ac_only`, `notify`, sortie dans `HOME:/var/tasks/<id>.log`, une tâche qui tourne n'est pas relancée | [../TACHES.md](../TACHES.md), `src/svc/taskd` |
| Claude Code | `/bin/claude` (paquet `claude-code`, couche Linux, **PC**) ; sans écran : `claude -p`, `--output-format json` ou `stream-json`, `--allowedTools`, `--disallowedTools`, `--permission-mode`, `--max-turns`, `--mcp-config` | [../KORINSTUDIO.md](../KORINSTUDIO.md), [../MCP-KORIN.md](../MCP-KORIN.md) |
| korin-mcp | des outils en lecture seule et typés sur l'état du système (process, journal du noyau, volumes, paquets) : ce dont a besoin un agent de surveillance | [../MCP-KORIN.md](../MCP-KORIN.md) |
| claude-acp, mai-acp | agents Python en ACP (Pi et PC) ; pas de mode sans écran aujourd'hui (ACP demande un client) | [../CLAUDE-ACP.md](../CLAUDE-ACP.md), [../MAI-ACP.md](../MAI-ACP.md), `src/lib/acp` |
| git | branches, `git worktree`, `git diff --stat` pour le compte rendu | |

## 3. La proposition : `agentjob`, une commande lancée par une tâche

Une commande **`agentjob <fichier.job>`** (`src/bin/agentjob`, en C), lancée par une tâche ordinaire
(`kind = program`). taskd ne change presque pas (§5) ; l'applet gagnera plus tard un choix « Un agent » qui écrit les
deux fichiers.

```
# HOME:/etc/tasks/nuit.task
name    = Construction de nuit
kind    = program
run     = /bin/agentjob ~/etc/agents/nuit.job
when    = daily 02:00
timeout = 3600
ac_only = 1
net_only = 1
notify  = always
```

```
# HOME:/etc/agents/nuit.job
agent     = claude                    claude (Claude Code, PC) ; plus tard claude-acp, mai (§6)
dir       = ~/src/korin               le dossier de travail (un dépôt git pour edit et build)
prompt    = ~/etc/agents/nuit.md      la consigne : toujours un fichier de l'utilisateur
tools     = build                     read | edit | build (§4)
commands  = ./build.sh, ./build.sh test     build : les seules commandes permises
mcp       = korin                     korin-mcp en plus (lecture seule)
max_turns = 40
max_cost  = 2.00                      dollars ; arrêt au-delà
branch    = agents/nuit               edit et build : le travail va sur cette branche
report    = ~/rapports                le compte rendu daté
```

Ce que fait `agentjob` :

1. **Relit et vérifie** le `.job` : refus d'un `prompt` hors du dossier de l'utilisateur, d'un `dir` dans
   `/media/sd1` ou `/sys`, d'un `tools` inconnu. Refus aussi en uid 0 : pas d'agent dans les tâches du système (§8, Q5).
2. **Prépare le dossier** pour `edit` et `build` : un `git worktree` sur `branch` (créée depuis la branche courante
   si elle n'existe pas), pour ne jamais toucher à l'arbre de travail de l'utilisateur ni à ses fichiers non
   commités. Le worktree est effacé à la fin s'il n'a rien changé (règle du dépôt : worktrees au strict nécessaire).
3. **Lance l'agent** dans son propre groupe de process, avec l'enveloppe du §4 traduite en options :
   `claude -p "$(cat nuit.md)" --output-format stream-json --max-turns 40 --allowedTools … --disallowedTools …`.
4. **Surveille** le flux : le coût cumulé (`total_cost_usd` des messages de résultat) ; au-delà de `max_cost`, il
   arrête le groupe. Si la version installée a une option de budget, elle est passée en plus.
5. **Écrit le compte rendu** `~/rapports/nuit-2026-12-02.md` : la réponse finale de l'agent, la durée, les tours, le
   coût, le code de sortie, `git diff --stat` et `git log` de la branche, la liste des commandes lancées (tirée du
   flux). La sortie courte va aussi dans `HOME:/var/tasks/nuit.log`, et taskd notifie (`notify`).
6. **Ne pousse jamais** et ne fusionne jamais : la branche attend que l'utilisateur la relise.

## 4. L'enveloppe : trois profils d'outils, une liste fermée

Il n'y a personne pour répondre à une demande d'accord : tout ce qui n'est pas permis d'avance est refusé (en
`-p`, Claude Code refuse un outil qui demanderait un accord). Trois profils, du plus sûr au moins sûr :

| `tools` | Permis | Pour |
|---|---|---|
| `read` | Read, Grep, Glob, les outils de korin-mcp | surveiller, résumer le journal, relire du code, préparer une étude |
| `edit` | `read` + Edit, Write, dans le worktree | corriger, écrire de la documentation |
| `build` | `edit` + Bash limité aux lignes de `commands` (`Bash(./build.sh:*)`…) et à `git add`, `git commit` | construire, lancer les essais, corriger ce qui casse |

Toujours refusés : WebFetch, WebSearch (une page lue la nuit peut porter des instructions), `git push`, `sudo`,
`tasks` (un agent ne crée ni ne relance de tâche), toute écriture hors du worktree. Les consignes gérées de Claude Code
(`/etc/claude-code/CLAUDE.md`) s'appliquent comme d'habitude.

## 5. Ce qu'il faut changer dans taskd

* **Arrêter le groupe de process**, pas le seul process : aujourd'hui, une tâche trop longue arrête son process, pas
  ceux qu'il a lancés ([../TACHES.md](../TACHES.md), « Limites »). Or `/bin/claude` est un script bash qui lance la
  couche Linux, qui lance Claude Code : le `timeout` tuerait bash et laisserait l'agent tourner (et dépenser).
  taskd doit lancer chaque tâche dans un groupe à elle et faire `kill(-pgid)` (l'app Claude Code le fait déjà :
  [CLAUDECODE-UI.md](CLAUDECODE-UI.md)). C'est utile à toutes les tâches, pas seulement aux agents.
* **Ne jamais passer la valeur d'un événement à la commande.** Tout programme peut publier sur le bus : un
  déclencheur `event` peut faire partir l'agent plus tôt, il ne doit pas pouvoir changer ce qu'on lui demande. C'est
  déjà le cas (la commande est celle du fichier) ; `agentjob` ne lit aucune variable venue du bus et le reste.

## 6. Le Pi et les autres agents

Claude Code passe par la couche Linux x86-64 : **PC seulement**. Sur le Pi, `agentjob` lancerait claude-acp ou
mai-acp, qui parlent ACP et n'ont pas de mode sans écran. Deux voies : un petit client ACP en mode « lot » dans
`agentjob` (sur `libacp` : envoie la consigne, répond **non** à chaque demande d'accord hors de la liste,
enregistre le flux), ou une option `--batch` dans `oai_acp`. La première garde un seul endroit pour l'enveloppe ;
c'est celle que je propose, après le PC.

## 7. Étapes

| # | Quoi | Où | Vérification |
|---|---|---|---|
| 1 | taskd : groupe de process par tâche, `kill(-pgid)` au `timeout` | `src/svc/taskd/taskd.c` | une tâche `bash -c "sleep 1000 & sleep 1000"` avec `timeout = 5` : plus aucun `sleep` après |
| 2 | `agentjob` : lecture du `.job`, profil `read`, compte rendu | `src/bin/agentjob` | QEMU PC : une tâche `once` qui résume `/journal.txt` ; le rapport est là, aucun fichier changé |
| 3 | worktree, profils `edit` et `build`, `max_cost` | idem | un essai qui demande `git push` et un `curl` : refusés, notés au rapport |
| 4 | `tasks add-agent` et le choix « Un agent » dans l'applet | `src/bin/tasks`, `src/svc/taskd/applet` | |
| 5 | Pi : client ACP en lot | `src/bin/agentjob`, `src/lib/acp` | le Pi, une tâche `read` avec claude-acp |
| 6 | la doc : une section dans [../TACHES.md](../TACHES.md), une compétence `korin-sys-*` si besoin | | |

## 8. Questions

1. **Commande à part ou `kind = agent` dans taskd ?** Je propose la commande (`agentjob`) : taskd reste petit, le
   `.job` peut se lancer à la main pour l'essayer (`agentjob ~/etc/agents/nuit.job`).
2. **Quels agents d'abord ?** Claude Code sur le PC, puis claude-acp et MAI sur le Pi ?
3. **Permettre `edit` et `build` la nuit, ou seulement `read` au début ?** Je propose `read` d'abord, puis le reste
   une fois le worktree et le groupe de process vérifiés.
4. **Où vont les comptes rendus ?** `~/rapports/` (proposé), ou une notification qui ouvre le fichier ?
5. **Des agents dans les tâches du système (uid 0) ?** Je propose non, refusé par `agentjob`.
6. **Le coût** : un plafond par lancement (`max_cost`) suffit-il, ou faut-il aussi un plafond par jour pour toutes les
   tâches d'agent (un fichier d'état dans `HOME:/var/agents/`) ?
