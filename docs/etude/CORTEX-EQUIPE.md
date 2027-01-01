# Étude : Cortex, la mémoire et l'équipe

Étude du 01/01/2027. Idée de départ : [FounderOS](https://github.com/Bennettxai/FounderOS), une app de bureau où un
patron dirige son entreprise avec des agents. On en reprend **l'idée, pas le code**, en faisant évoluer **Cortex**
([SECOND-CERVEAU.md](SECOND-CERVEAU.md), [../DESIGN-CORTEX.md](../DESIGN-CORTEX.md)).

**(décidé)** : dit par l'utilisateur. **(proposé)** : de cette étude, à confirmer. **Rien n'est codé** : les
maquettes ([../maquettes/cortex/equipe.html](../maquettes/cortex/equipe.html), 7 écrans, 01/01/2027) attendent la
validation de l'utilisateur.

## 0. En une page

- **Deux usages (décidé)** : le **développement** et le **quotidien**. La gestion d'une petite activité (clients, devis,
  factures) est **laissée de côté (décidé)**.
- **Un seul mécanisme (proposé)** pour les deux : des **rôles**, des **tâches**, une file **« À valider »**. Ce qui
  change d'un usage à l'autre : les outils donnés aux agents et ce qu'ils ont le droit de faire.
- **Cortex orchestre, il ne remplace rien** : les courriers restent dans Mail, les rendez-vous dans Calendrier, les
  comptes dans Budget.
- **L'agent prépare, l'utilisateur envoie** : rien ne part vers l'extérieur (courrier, paiement, `git push`) sans
  un accord, montré en entier.
- **Un projet complet (décidé)** se confie à une équipe : analystes, designers, développeur, testeur… L'équipe
  travaille **en autonomie** : les agents se parlent et décident entre eux, et ne viennent vers l'utilisateur que quand
  c'est absolument nécessaire **(décidé, §4.1)**.
- **Ordre** : d'abord l'Accueil, les rôles et les tâches, essayés sur le développement, puis les projets
  complets ; ensuite le quotidien.

## 1. Ce qui existe

| Pièce | Ce qu'on en tire | Ce qui manque |
|---|---|---|
| Séances de Cortex (`cortex-agents`, `views/seance.rs`) | Claude Code, agents ACP (Vibe, claude-acp), agent compatible OpenAI ; plusieurs séances ouvertes, accords, reprise | une vue de toutes les séances ; un rôle ; une tâche |
| Mémoire de Cortex | briefing par projet, visibilité `ai:`, « À relire », git, compétences | des dossiers d'espace (§2) |
| `cortex mcp` | un serveur MCP stdio, `memory_*` | des outils pour les tâches |
| Calendrier | `calendar.ics` (iCalendar) dans `HOME:/.settings/calendar/`, relu quand un autre programme le change (PocketQI y écrit déjà) | des outils pour les agents |
| Mail | messages gardés dans `HOME:/mail/<compte>/` ; `mail --compose <brouillon>` ouvre un message prêt à relire | lire par un outil ; un brouillon ne se rouvre pas pour être modifié |
| Budget | `budget.json`, aussi lu par l'app Windows | des outils pour les agents |
| `taskd` et [AGENTS-PLANIFIES.md](AGENTS-PLANIFIES.md) | lancer un agent à une heure, dans une enveloppe fermée | `agentjob` n'est pas fait |
| « Classeur » de [IDEES-APPS.md](IDEES-APPS.md) | lire et dater factures et courriers | rien n'est fait |

## 2. Les données

Les rôles et les tâches sont des **fichiers Markdown** dans un dossier de mémoire, comme les notes : git, Obsidian et la
synchronisation entre Korin et Windows marchent sans rien de plus. L'index SQLite gagne deux tables, recalculables.

Un **espace** est un groupe de projets : `dev`, `home`. Il donne ses réglages par défaut (rôles proposés,
outils, règles d'accord, visibilité) et sert de filtre dans l'app.

```
spaces/<espace>.md            l'espace : ses projets, ses outils, ses règles
team/<role>.md                un rôle
workflows/<nom>.md            un déroulement : phases, rôles, livrables, validations (§4.1)
tasks/<annee>/<id>-<titre>.md une tâche
```

```markdown
---
type: role
title: Relecteur
space: dev
engine: vibe                # claude-code | vibe | claude-acp | openai
skills: [korin-lang-c, korin-posix]
tools: read                 # read | edit | build (les profils d'AGENTS-PLANIFIES.md)
ai: yes
---
Tu relis les changements d'une tâche. Tu ne modifies rien. Tu cherches d'abord les bogues…
```

```markdown
---
type: task
title: Export PDF dans Notes
space: dev
project: korin
role: developpeur
state: review               # todo | doing | waiting | review | done | dropped
due: 2027-01-15
sessions: [s-20270101-1]
branch: tasks/notes-pdf
---
Ce qui est demandé, puis ce qui a été fait.
```

Conséquences :

- **Les séances restent locales** à la machine : une tâche ouverte ailleurs montre son texte et son état, pas le fil.
- **L'état change souvent** : avec un commit et un push par changement, le dépôt se remplirait. Les commits des tâches
  sont groupés, et un état en conflit prend le plus récent ; seul un texte en conflit va dans « À relire ».
- **Une tâche n'est pas une connaissance** : elle sort du briefing et des recherches par défaut. Clore une tâche peut
  proposer une note (décision, piège), par « À relire » comme aujourd'hui.

## 3. Les écrans

L'app se divise en deux : **Travail** et **Mémoire**. Mémoire reste ce qu'elle est. On peut masquer Travail : Cortex
redevient alors l'app d'aujourd'hui.

| Écran | Ce qu'il montre |
|---|---|
| **Confier un travail** | la demande, les questions du Chef de projet en une fois, puis l'enveloppe (§4.1) |
| **Accueil** | ce qui attend l'utilisateur (accords, tâches à relire, notes à relire), ce qui tourne, le jour (rendez-vous, échéances), ce qui vient de finir ; filtre par espace |
| **Tâches** | liste ou colonnes par état ; une tâche : sa demande, ses séances, ses fichiers ou son diff, son résultat |
| **Projet** | les phases et leur état, les livrables, les tâches, ce qui bloque, la consommation (§4.1) |
| **Équipe** | les rôles par espace : moteur, modèle, consignes, compétences, droits, tâches en cours |

Le **Journal** (qui a fait quoi, consommation quand l'agent la donne) est un onglet de l'Accueil, pas un écran de plus.

## 4. Les deux usages

### 4.1 Développement : un projet complet, mené par une équipe **(décidé)**

L'utilisateur veut confier **un projet entier** à des agents : analystes fonctionnel et technique, designers,
développeurs, testeurs… Il en est le client et le directeur. Le déroulement **(proposé)** :

| Phase | Rôle | Livrable | Qui accepte |
|---|---|---|---|
| 1. Cadrage | Chef de projet, **avec l'utilisateur** | `brief.md` : but, limites, ce qui est déjà tranché, enveloppe (ci-dessous) | **l'utilisateur** |
| 2. Analyse fonctionnelle | Analyste fonctionnel | `functional.md` : cas d'usage, règles, critères d'acceptation numérotés | Chef de projet, Testeur (vérifiable ?) |
| 3. Parcours et maquettes | UX designer, puis UI designer | `ux.md` et `mockups/` (HTML, Givre et Onyx Noir) | Analyste fonctionnel, Analyste technique (faisable ?) |
| 4. Analyse technique | Analyste technique | `technical.md` : architecture, ce qu'on réutilise, risques ; `plan.md` : les tâches et leurs dépendances | Développeur, Chef de projet |
| 5. Réalisation | Développeur, une tâche à la fois | une branche par tâche, avec ses essais | Relecteur, puis Testeur |
| 6. Recette | Testeur | `test-report.md` : chaque critère d'acceptation, sa preuve (essai, capture), les défauts | Analyste fonctionnel |
| 7. Livraison | Documentaliste | aide, notes de version, paquet préparé, compte rendu | **l'utilisateur** essaie, fusionne, publie |

**Deux rendez-vous seulement (proposé) : le cadrage et la livraison.** Toutes les questions prévisibles sont posées en une
fois au cadrage. L'utilisateur peut ajouter un arrêt où il veut dans le déroulement (« montre-moi les maquettes »), entrer
à tout moment dans la conversation, mettre en pause ou revenir sur une décision.

**Comment les agents se parlent et décident (décidé : entre eux)**

- **Le fil du projet** : une conversation par projet, que l'utilisateur lit comme un chat. Les agents y écrivent par des
  outils de `cortex mcp` : `team_post` (informer), `team_ask` (question à un rôle), `team_decide` (trancher),
  `team_escalate` (appeler l'utilisateur), `team_read`.
- **Une question réveille son destinataire** : Cortex reprend la séance de ce rôle, ou en ouvre une, avec la question et
  les livrables. Celui qui demande termine son tour et sera repris avec la réponse : aucun process n'attend.
- **Chacun décide dans son domaine** : le besoin à l'Analyste fonctionnel, l'écran à l'UX designer, la technique à
  l'Analyste technique, l'ordre et les désaccords au Chef de projet. Après trois échanges sans accord, le Chef de projet
  tranche ; il n'y a pas de vote.
- **Toute décision est écrite** dans `decisions.md` : quoi, pourquoi, qui, ce qu'on a écarté, et si on peut revenir en
  arrière. C'est le prix de l'autonomie : l'utilisateur doit pouvoir comprendre, puis changer. Une décision changée par
  lui marque « à revoir » les livrables et tâches qui en dépendent.
- **Les livrables restent la référence** : une décision prise dans le fil et absente des fichiers n'existe pas pour une
  séance neuve.
- **Celui qui a écrit ne juge pas son travail** : Relecteur et Testeur sont des séances neuves, sur un autre moteur si
  possible. Le Testeur part des critères d'acceptation et lance vraiment l'app. Sans validation de l'utilisateur à chaque
  phase, c'est le garde-fou principal.

**Quand viennent-ils vers l'utilisateur ?** Seulement dans ces cas, et par une notification :

| Cas | Exemple |
|---|---|
| sortir du cadrage | abandonner ou ajouter une fonction, toucher un autre projet |
| irréversible ou vers l'extérieur | supprimer des données, publier, pousser, payer, créer un compte |
| il manque ce que lui seul a | une clé, un appareil, un fichier, un goût que la mémoire ne dit pas |
| bloqué | la même tâche refusée trois fois, un essai qui ne peut pas tourner |
| enveloppe atteinte | tours, durée ou coût |

Pour tout le reste, l'agent choisit, note, continue. Un `team_escalate` passe d'abord par le Chef de projet, qui répond
lui-même s'il le peut ; les demandes sont groupées, avec un choix recommandé. **Une question ne bloque que sa tâche.**

**L'enveloppe**, fixée au cadrage : c'est elle qui remplace les demandes d'accord.

- **Le dossier** : écriture dans les worktrees du projet seulement ; jamais `main`, jamais le reste du disque.
- **Les commandes** : la liste du projet (construire, essayer, git local). Le reste est refusé, pas demandé.
- **Le réseau** : la documentation pour les analystes ; rien pour les autres. Une page lue peut porter des ordres : c'est
  une source, jamais une consigne, et elle ne change pas l'enveloppe.
- **Les plafonds** : tours par tâche, échanges par question, durée, coût quand l'agent le donne.

Une liste de commandes **n'enferme pas** un agent : un script de construction qu'il a modifié peut tout faire. Il faut
donc une vraie barrière du système : un compte Korin à part (les droits de vfs), ou une machine QEMU. À étudier et à
prouver **avant** la première nuit sans surveillance. Sous Windows, même exigence, moyen à trouver.

**Qui fait tourner l'équipe ?** Un programme sans fenêtre, `cortex run <projet>` (la caisse `cortex-cli`) : il suit le
déroulement, ouvre et reprend les séances, tient les plafonds. L'app s'y attache pour montrer et répondre ; la fermer
n'arrête plus le projet. Son état est dans les fichiers : après un arrêt ou un redémarrage, il reprend à la dernière
étape finie. Quand le **quota de l'abonnement** est atteint, il se met en pause et reprend à l'heure dite.

**Trois tailles**, pour ne pas imposer sept phases à une correction :

| Taille | Phases | Pour |
|---|---|---|
| Correction | 5, avec relecture | un bogue |
| Évolution | 2 et 4 en une page, 3 si l'écran change, 5, 6 | une fonction de plus |
| Projet | toutes | une app neuve |

Le Chef de projet choisit la taille au cadrage ; l'utilisateur peut la changer.

Un **déroulement** est un fichier (`workflows/<nom>.md` : phases, rôles, livrables, validations), que l'utilisateur
modifie. Un rôle de plus (sécurité, traduction…) est un fichier de plus dans `team/`.

**L'écran Projet** : les phases en ligne avec leur état, le fil de l'équipe, les décisions (les plus lourdes d'abord), les
livrables, les tâches, ce qui bloque, la consommation.

**git** : un worktree et une branche par tâche. Les branches acceptées vont dans une branche du projet, où passe la
recette ; l'utilisateur la fusionne dans `main`. Cortex ne pousse jamais seul. Un worktree est effacé quand sa tâche est
close, jamais s'il y reste des changements.

**Limites à connaître**

- **Coût** : chaque rôle relit le projet. Sept phases consomment nettement plus qu'une seule bonne séance, et les
  échanges entre agents en ajoutent ; d'où les tailles, le briefing et les plafonds. À mesurer à l'étape 6.
- **Des rôles ne garantissent pas la qualité** : tous peuvent se tromper de la même façon. Ce qui protège, ce sont les
  essais réellement lancés, le journal des décisions et la livraison jugée par l'utilisateur.
- **Une erreur du cadrage coûte cher** : sans arrêt intermédiaire, elle se voit à la fin. Pour une app neuve, un arrêt
  aux maquettes reste conseillé ; il est proposé au cadrage, pas imposé.
- **Le parallèle rapporte peu au début** : deux développeurs sur les mêmes fichiers font des conflits. Une tâche à la
  fois par défaut, deux si le plan les dit indépendantes.
- **Essayer une app de Korin** demande QEMU (`tools/qemu_drive.py`) ou la machine elle-même (`korin-mcp` : `launch`,
  `screenshot`). Les images aident à juger un écran, pas à garantir une interface agréable : c'est à l'utilisateur.

### 4.2 Quotidien

Rôle de départ : Secrétaire.

- « Qu'est-ce que j'ai cette semaine ? » : rendez-vous, échéances, courriers sans réponse.
- Préparer une réponse : un brouillon s'ouvre dans Mail, l'utilisateur l'envoie.
- D'un courrier, proposer un rendez-vous ou une dépense ; rien n'est écrit sans accord.

## 5. Les outils des agents

Un serveur MCP stdio **`korin-office`** (proposé), à côté de `korin-mcp`, qui reste en lecture sur le système :

| Outil | Effet |
|---|---|
| `calendar_list`, `mail_search`, `mail_read`, `budget_month` | lecture |
| `mail_draft` | ouvre un brouillon dans Mail ; **aucun outil n'envoie** |
| `calendar_propose`, `budget_propose` | rend une proposition dans « À valider » ; l'écriture se fait après l'accord |

Cortex donne ce serveur aux seuls rôles des espaces concernés : un développeur ne lit pas le courrier.

Ces apps n'existent que sous Korin. **Sous Windows**, Cortex garderait Accueil, Équipe, Tâches et le développement ; les
outils du quotidien n'y seraient pas au début (`budget.json` pourrait s'y lire plus tard).

## 6. « À valider » et les règles d'accord

Une seule file, quatre origines : les appels de l'équipe (§4.1, rares), les accords des séances lancées à la main, les propositions de `korin-office`, les notes de « À relire ».
Un projet en autonomie ne
suit pas ce tableau mais son enveloppe.
Chaque entrée montre **le contenu exact** (texte du courrier, ligne de dépense, commande, diff), le rôle et la tâche.

| Action | Développement (séance à la main) | Quotidien |
|---|---|---|
| lire dans le projet ou l'espace | libre | libre |
| modifier | libre dans le worktree de la tâche, sinon accord | accord |
| lancer une commande | accord, ou liste permise par le rôle | refusé |
| envoyer, payer, pousser, supprimer | l'utilisateur le fait lui-même | l'utilisateur le fait lui-même |

## 7. Confidentialité et pièges

- **Ce qu'un agent lit part chez son fournisseur.** La visibilité `ai:` ne couvre que les notes. Il faut le même réglage
  par compte de courrier, calendrier et budget, **fermé par défaut**.
- **Un courrier est du texte hostile possible** : il peut contenir des ordres pour l'agent. Un rôle qui lit le courrier
  n'a ni commandes, ni web, ni envoi. C'est la raison du « refusé » du §6.
- **Claude Code a ses propres outils** (Bash, Read…) : l'enveloppe se fait par ses options (`--allowedTools`,
  `--disallowedTools`), et pour Vibe par son `config.toml`. À prouver pour chaque moteur **avant** de donner
  `korin-office` à un rôle ; un moteur qu'on ne sait pas limiter n'y a pas droit.
- **Mémoire et quotas** : un process par séance. Trois séances actives au plus par défaut, les autres attendent.
- **Une séance lancée à la main s'arrête avec l'app** ; un projet tourne par `cortex run` (§4.1). Les tâches à heure fixe
  restent à `taskd`.

## 8. Ce qu'on ne fait pas

Cloud d'ordinateurs, montage vidéo, analyse de réseaux sociaux, gestion d'activité (clients, devis, factures, comptabilité), comptes d'équipe, et un
moteur d'agent à nous **(décidé le 05/12 : Cortex orchestre ceux qui existent)**. Pas de version Pi au début : egui-korin
ne tourne que sur le PC.

## 9. Les étapes

| Étape | Contenu | Jugée sur |
|---|---|---|
| 0 | maquettes : Accueil, Projet, Tâches, Équipe, « À valider » ; Givre et Onyx Noir, Korin et Windows | validation de l'utilisateur |
| 1 | l'Accueil sur ce qui existe : séances, accords, « À relire » : **fait le 01/01/2027** (`views/work.rs`), essayé avec un faux agent sous Linux ; reste l'essai sous Korin et sous Windows | utile sans rôle ni tâche |
| 2 | rôles et espaces | une séance lancée par un rôle reçoit ses consignes et ses droits |
| 3 | tâches : fichiers, index, écran, outils `task_*` de `cortex mcp` | une semaine de développement suivie dedans |
| 4 | worktree par tâche, relecture du diff | deux tâches en parallèle sur un dépôt |
| 5 | l'enfermement : compte à part ou machine QEMU, prouvé par un agent qui essaie d'en sortir | rien d'écrit hors de l'enveloppe |
| 6 | `cortex run`, le fil (`team_*`), les décisions, les appels, les plafonds ; taille « évolution » | une évolution réelle menée sans intervention, sa consommation comparée à une séance seule |
| 7 | la taille « projet » : designers, recette avec captures | une petite app neuve, du cadrage au paquet |
| 8 | `korin-office` en lecture, l'espace Quotidien | la semaine résumée sans erreur |
| 9 | brouillons et propositions | rien d'écrit sans accord, essai avec un courrier piégé |
| 10 | tâches planifiées par `agentjob` | à décider après l'usage |

Chaque étape laisse une app utilisable. **On s'arrête après l'étape 3, puis après la 6, pour juger à l'usage.**

## 10. Questions à l'utilisateur

1. **Les rendez-vous** : autonomie entre le cadrage et la livraison (répondu). Un arrêt aux maquettes, proposé au cadrage
   pour une app neuve : d'accord ?
2. **Quels projets** : ceux de Korin d'abord (proposé), ou aussi des sites et apps Windows ? Le Testeur n'a pas les mêmes
   outils.
3. **Où travaillez-vous surtout**, Korin ou Windows ? Cela décide du cadre des maquettes, et de l'étape 8.
4. **Le nom** : garder Cortex (proposé) ?

## 11. Source

FounderOS : `README.md`, `SPEC.md`, `spec/modules/M05`, lus le 01/01/2027.
