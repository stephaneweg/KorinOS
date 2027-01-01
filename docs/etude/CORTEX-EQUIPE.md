# Étude : Cortex, la mémoire et l'équipe

Étude du 01/01/2027. Idée de départ : [FounderOS](https://github.com/Bennettxai/FounderOS), une app de bureau où un
patron dirige son entreprise avec des agents. On en reprend **l'idée, pas le code**, en faisant évoluer **Cortex**
([SECOND-CERVEAU.md](SECOND-CERVEAU.md), [../DESIGN-CORTEX.md](../DESIGN-CORTEX.md)).

**(décidé)** : dit par l'utilisateur. **(proposé)** : de cette étude, à confirmer. **Rien n'est fait** : l'étude attend
les réponses du §10, puis des maquettes, avant tout code.

## 0. En une page

- **Trois usages (décidé)** : le **développement**, une **petite activité** (SPRL ou micro-entreprise), le **quotidien**.
- **Un seul mécanisme (proposé)** pour les trois : des **rôles**, des **tâches**, une file **« À valider »**. Ce qui
  change d'un usage à l'autre : les outils donnés aux agents et ce qu'ils ont le droit de faire.
- **Cortex orchestre, il ne remplace rien** : les courriers restent dans Mail, les rendez-vous dans Calendrier, les
  comptes dans Budget, les clients et devis dans une base de Base. Pas de CRM ni de comptabilité dans Cortex.
- **L'agent prépare, l'utilisateur envoie** : rien ne part vers l'extérieur (courrier, devis, paiement, `git push`) sans
  un accord, montré en entier.
- **Ordre** : d'abord l'Accueil, les rôles et les tâches, essayés sur le développement, où tout existe déjà ; puis le
  quotidien en lecture ; puis l'activité.

## 1. Ce qui existe

| Pièce | Ce qu'on en tire | Ce qui manque |
|---|---|---|
| Séances de Cortex (`cortex-agents`, `views/seance.rs`) | Claude Code, agents ACP (Vibe, claude-acp), agent compatible OpenAI ; plusieurs séances ouvertes, accords, reprise | une vue de toutes les séances ; un rôle ; une tâche |
| Mémoire de Cortex | briefing par projet, visibilité `ai:`, « À relire », git, compétences | des dossiers d'espace (§2) |
| `cortex mcp` | un serveur MCP stdio, `memory_*` | des outils pour les tâches |
| Calendrier | `calendar.ics` (iCalendar) dans `HOME:/.settings/calendar/`, relu quand un autre programme le change (PocketQI y écrit déjà) | des outils pour les agents |
| Mail | messages gardés dans `HOME:/mail/<compte>/` ; `mail --compose <brouillon>` ouvre un message prêt à relire | lire par un outil ; un brouillon ne se rouvre pas pour être modifié |
| Budget | `budget.json`, aussi lu par l'app Windows | des outils pour les agents |
| Base | fichiers SQLite, formulaires, états en PDF, montants en centimes | un modèle « activité », des outils pour les agents |
| `taskd` et [AGENTS-PLANIFIES.md](AGENTS-PLANIFIES.md) | lancer un agent à une heure, dans une enveloppe fermée | `agentjob` n'est pas fait |
| « Classeur » de [IDEES-APPS.md](IDEES-APPS.md) | lire et dater factures et courriers | rien n'est fait |

## 2. Les données

Les rôles et les tâches sont des **fichiers Markdown** dans un dossier de mémoire, comme les notes : git, Obsidian et la
synchronisation entre Korin et Windows marchent sans rien de plus. L'index SQLite gagne deux tables, recalculables.

Un **espace** est un groupe de projets : `dev`, `activity`, `home`. Il donne ses réglages par défaut (rôles proposés,
outils, règles d'accord, visibilité) et sert de filtre dans l'app.

```
spaces/<espace>.md            l'espace : ses projets, ses outils, ses règles
team/<role>.md                un rôle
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
| **Accueil** | ce qui attend l'utilisateur (accords, tâches à relire, notes à relire), ce qui tourne, le jour (rendez-vous, échéances), ce qui vient de finir ; filtre par espace |
| **Tâches** | liste ou colonnes par état ; une tâche : sa demande, ses séances, ses fichiers ou son diff, son résultat |
| **Équipe** | les rôles par espace : moteur, modèle, consignes, compétences, droits, tâches en cours |

Le **Journal** (qui a fait quoi, consommation quand l'agent la donne) est un onglet de l'Accueil, pas un écran de plus.

## 4. Les trois usages

### 4.1 Développement

Rôles de départ : Développeur, Relecteur, Documentaliste. Une tâche peut avoir son **worktree git** et sa branche ; la
relecture montre le diff, puis l'utilisateur fusionne. Cortex ne pousse et ne fusionne jamais seul. Le worktree est
effacé quand la tâche est close et la branche fusionnée, jamais s'il y reste des changements.

### 4.2 Quotidien

Rôle de départ : Secrétaire.

- « Qu'est-ce que j'ai cette semaine ? » : rendez-vous, échéances, courriers sans réponse.
- Préparer une réponse : un brouillon s'ouvre dans Mail, l'utilisateur l'envoie.
- D'un courrier, proposer un rendez-vous ou une dépense ; rien n'est écrit sans accord.

### 4.3 Petite activité

Rôles de départ : Assistant commercial, Administratif.

Un modèle de base **Activité** (`activity.base.db`, ouvert par Base) : clients, contacts, affaires, devis, lignes,
factures reçues et émises, paiements, échéances. Cortex n'a pas sa propre copie. Les agents savent :

- retrouver un client, ses affaires et ses courriers ;
- préparer un devis (état de Base, en PDF) et une relance (brouillon de Mail) ;
- dire ce qui est impayé, ce qui arrive à échéance, ce qui manque au dossier du comptable.

**La facturation légale reste dehors au début (proposé).** Ce n'est pas qu'un PDF :

- **Belgique** : depuis le 1er janvier 2026, la facture entre entreprises assujetties à la TVA est électronique et
  structurée, en pratique par le réseau **Peppol** ; un PDF envoyé par courrier ne suffit plus. La numérotation est
  continue et la conservation de 10 ans.
- **France** : une micro-entreprise doit pouvoir **recevoir** des factures électroniques depuis le 1er septembre 2026, et
  en **émettre** au 1er septembre 2027.

L'envoi demande un prestataire raccordé. Cortex prépare donc les données ; un outil conforme, ou celui du comptable,
émet la facture. Plus tard, on pourra exporter un fichier UBL, puis appeler l'API d'un prestataire. Les règles
ci-dessus viennent surtout de sources secondaires (§11) et les exceptions (franchise de TVA en particulier) ne sont pas
vérifiées : **à valider avec un comptable** avant de s'y fier. Un agent ne calcule jamais un total de tête : c'est
SQLite qui calcule.

## 5. Les outils des agents

Un serveur MCP stdio **`korin-office`** (proposé), à côté de `korin-mcp`, qui reste en lecture sur le système :

| Outil | Effet |
|---|---|
| `calendar_list`, `mail_search`, `mail_read`, `budget_month`, `base_query` | lecture ; `base_query` : une seule instruction, base ouverte en lecture seule |
| `mail_draft` | ouvre un brouillon dans Mail ; **aucun outil n'envoie** |
| `calendar_propose`, `budget_propose`, `base_propose` | rend une proposition dans « À valider » ; l'écriture se fait après l'accord |

Cortex donne ce serveur aux seuls rôles des espaces concernés : un développeur ne lit pas le courrier.

Ces apps n'existent que sous Korin. **Sous Windows**, Cortex garderait Accueil, Équipe, Tâches et le développement ; les
outils du quotidien et de l'activité n'y seraient pas au début (`activity.base.db` et `budget.json` pourraient s'y lire
plus tard).

## 6. « À valider » et les règles d'accord

Une seule file, trois origines : les accords des séances, les propositions de `korin-office`, les notes de « À relire ».
Chaque entrée montre **le contenu exact** (texte du courrier, ligne de dépense, commande, diff), le rôle et la tâche.

| Action | Développement | Activité, quotidien |
|---|---|---|
| lire dans le projet ou l'espace | libre | libre |
| modifier | libre dans le worktree de la tâche, sinon accord | accord |
| lancer une commande | accord, ou liste permise par le rôle | refusé |
| envoyer, payer, pousser, supprimer | l'utilisateur le fait lui-même | l'utilisateur le fait lui-même |

## 7. Confidentialité et pièges

- **Ce qu'un agent lit part chez son fournisseur.** La visibilité `ai:` ne couvre que les notes. Il faut le même réglage
  par compte de courrier, calendrier et base, **fermé par défaut**. Les données de clients relèvent du RGPD.
- **Un courrier est du texte hostile possible** : il peut contenir des ordres pour l'agent. Un rôle qui lit le courrier
  n'a ni commandes, ni web, ni envoi. C'est la raison du « refusé » du §6.
- **Claude Code a ses propres outils** (Bash, Read…) : l'enveloppe se fait par ses options (`--allowedTools`,
  `--disallowedTools`), et pour Vibe par son `config.toml`. À prouver pour chaque moteur **avant** de donner
  `korin-office` à un rôle ; un moteur qu'on ne sait pas limiter n'y a pas droit.
- **Mémoire et quotas** : un process par séance. Trois séances actives au plus par défaut, les autres attendent.
- **Cortex fermé, tout s'arrête.** Le travail de nuit passe par `taskd` et `agentjob`, pas par un service de Cortex.

## 8. Ce qu'on ne fait pas

Cloud d'ordinateurs, montage vidéo, analyse de réseaux sociaux, CRM connectés, comptabilité, comptes d'équipe, et un
moteur d'agent à nous **(décidé le 05/12 : Cortex orchestre ceux qui existent)**. Pas de version Pi au début : egui-korin
ne tourne que sur le PC.

## 9. Les étapes

| Étape | Contenu | Jugée sur |
|---|---|---|
| 0 | maquettes : Accueil, Tâches, Équipe, « À valider » ; Givre et Onyx Noir, Korin et Windows | validation de l'utilisateur |
| 1 | l'Accueil sur ce qui existe : séances, accords, « À relire » | utile sans rôle ni tâche |
| 2 | rôles et espaces | une séance lancée par un rôle reçoit ses consignes et ses droits |
| 3 | tâches : fichiers, index, écran, outils `task_*` de `cortex mcp` | une semaine de développement suivie dedans |
| 4 | worktree par tâche, relecture du diff | deux tâches en parallèle sur un dépôt |
| 5 | `korin-office` en lecture, l'espace Quotidien | la semaine résumée sans erreur |
| 6 | brouillons et propositions | rien d'écrit sans accord, essai avec un courrier piégé |
| 7 | modèle Activité de Base, devis et relances | un dossier client complet, sur des données d'essai |
| 8 | tâches planifiées par `agentjob` ; enchaînement développeur, relecteur | à décider après l'usage |

Chaque étape laisse une app utilisable. **On s'arrête après l'étape 3 pour juger à l'usage.**

## 10. Questions à l'utilisateur

1. **L'activité est-elle en Belgique ou en France**, existe-t-elle déjà, et que vend-elle (heures, forfaits, produits) ?
   Cela décide du modèle Activité.
2. **Facturation dehors au début**, avec l'outil du comptable ou un prestataire : d'accord ?
3. **Les données de clients peuvent-elles partir chez Anthropic ou Mistral**, ou faut-il un modèle local pour cet espace ?
4. **Où travaillez-vous surtout** pour l'activité et le quotidien, Korin ou Windows ? Si c'est Windows, l'étape 5 change.
5. **Le nom** : garder Cortex (proposé) ?

## 11. Sources

FounderOS : `README.md`, `SPEC.md`, `spec/modules/M05`, lus le 01/01/2027. Facturation, d'après des résumés de
recherche, pages non lues en entier :
[calendrier français, service-public.gouv.fr](https://entreprendre.service-public.gouv.fr/actualites/A18953?lang=fr),
[obligation belge, news.belgium.be](https://news.belgium.be/fr/node/39724/pdf),
[exceptions belges, Wolters Kluwer](https://www.wolterskluwer.com/fr-be/expert-insights/exceptions-to-mandatory-e-invoicing),
[facturer en Belgique, Eurofiscalis](https://www.eurofiscalis.com/facturer-un-client-en-belgique/),
[conservation, Accountable](https://www.accountable.eu/fr-be/blog/conservation-des-factures).
