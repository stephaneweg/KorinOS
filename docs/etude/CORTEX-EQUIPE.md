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
- **Un projet complet (décidé)** se confie à une équipe : analystes, designers, développeur, testeur… Chaque phase rend un
  livrable, validé avant la suivante (§4.1).
- **Ordre** : d'abord l'Accueil, les rôles et les tâches, essayés sur le développement, puis les projets
  complets ; ensuite le quotidien en lecture ; puis l'activité.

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
| **Accueil** | ce qui attend l'utilisateur (accords, tâches à relire, notes à relire), ce qui tourne, le jour (rendez-vous, échéances), ce qui vient de finir ; filtre par espace |
| **Tâches** | liste ou colonnes par état ; une tâche : sa demande, ses séances, ses fichiers ou son diff, son résultat |
| **Projet** | les phases et leur état, les livrables, les tâches, ce qui bloque, la consommation (§4.1) |
| **Équipe** | les rôles par espace : moteur, modèle, consignes, compétences, droits, tâches en cours |

Le **Journal** (qui a fait quoi, consommation quand l'agent la donne) est un onglet de l'Accueil, pas un écran de plus.

## 4. Les trois usages

### 4.1 Développement : un projet complet, mené par une équipe **(décidé)**

L'utilisateur veut confier **un projet entier** à des agents : analystes fonctionnel et technique, designers,
développeurs, testeurs… Il en est le client et le directeur. Le déroulement **(proposé)** :

| Phase | Rôle | Livrable | Qui valide |
|---|---|---|---|
| 1. Cadrage | Chef de projet | `brief.md` : but, limites, questions à l'utilisateur | **l'utilisateur** |
| 2. Analyse fonctionnelle | Analyste fonctionnel | `functional.md` : cas d'usage, règles, critères d'acceptation numérotés | **l'utilisateur** |
| 3. Parcours et maquettes | UX designer, puis UI designer | `ux.md` et `mockups/` (HTML, Givre et Onyx Noir) | **l'utilisateur** |
| 4. Analyse technique | Analyste technique | `technical.md` : architecture, ce qu'on réutilise, risques ; `plan.md` : les tâches et leurs dépendances | **l'utilisateur** |
| 5. Réalisation | Développeur, une tâche à la fois | une branche par tâche, avec ses essais | le Relecteur, puis le Testeur |
| 6. Recette | Testeur | `test-report.md` : chaque critère d'acceptation, sa preuve (essai, capture), les défauts | **l'utilisateur** |
| 7. Livraison | Documentaliste | aide, notes de version, paquet préparé | **l'utilisateur** publie |

C'est la méthode déjà suivie pour Cortex, Base et Folio : étude, maquettes validées, puis étapes.

**Comment l'équipe travaille ensemble**

- **Par les livrables, pas par des discussions entre agents.** Chaque rôle lit les fichiers validés des phases
  précédentes et écrit le sien, dans le dépôt du projet (`docs/project/<nom>/`). On peut le relire, le corriger à la
  main, et une séance neuve reprend sans l'historique des autres.
- **C'est Cortex qui fait avancer, par des règles fixes** : phase validée, tâches suivantes prêtes. Le Chef de projet
  propose (découpage, ordre, points bloquants), il ne lance personne.
- **Un refus revient à son auteur** avec la raison. Après trois allers-retours sur une tâche, elle s'arrête et attend
  l'utilisateur, pour ne pas tourner en rond à ses frais.
- **Un changement de besoin** repart du livrable concerné ; Cortex marque « à revoir » ce qui en dépend.
- **Une question d'un agent** met sa tâche en attente et va dans « À valider » ; les autres tâches continuent.
- **Celui qui a écrit ne juge pas son travail** : Relecteur et Testeur sont des séances neuves, sur un autre moteur si
  possible. Le Testeur part des critères d'acceptation, pas des explications du Développeur, et lance vraiment l'app.

**Trois tailles**, pour ne pas imposer sept phases à une correction :

| Taille | Phases | Pour |
|---|---|---|
| Correction | 5, avec relecture | un bogue |
| Évolution | 2 et 4 en une page, 3 si l'écran change, 5, 6 | une fonction de plus |
| Projet | toutes | une app neuve |

Un **déroulement** est un fichier (`workflows/<nom>.md` : phases, rôles, livrables, validations), que l'utilisateur
modifie. Un rôle de plus (sécurité, traduction…) est un fichier de plus dans `team/`.

**L'écran Projet** : les phases en ligne avec leur état, les livrables, les tâches, ce qui bloque, la consommation.

**git** : un worktree et une branche par tâche. Les branches acceptées vont dans une branche du projet, où passe la
recette ; l'utilisateur la fusionne dans `main`. Cortex ne pousse jamais seul. Un worktree est effacé quand sa tâche est
close, jamais s'il y reste des changements.

**Limites à connaître**

- **Coût** : chaque rôle relit le projet. Sept phases consomment nettement plus qu'une seule bonne séance ; d'où les
  tailles, le briefing, et un plafond de tours par tâche. À mesurer à l'étape 5.
- **Des rôles ne garantissent pas la qualité** : tous peuvent se tromper de la même façon. Ce qui protège, ce sont les
  validations de l'utilisateur et les essais réellement lancés.
- **Le parallèle rapporte peu au début** : deux développeurs sur les mêmes fichiers font des conflits. Une tâche à la
  fois par défaut, deux si le plan les dit indépendantes.
- **Essayer une app de Korin** demande QEMU (`tools/qemu_drive.py`) ou la machine elle-même (`korin-mcp` : `launch`,
  `screenshot`). Les images aident à juger un écran, pas à garantir une interface agréable : c'est à l'utilisateur.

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

Une seule file, quatre origines : les livrables de phase (§4.1), les accords des séances, les propositions de `korin-office`, les notes de « À relire ».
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
| 0 | maquettes : Accueil, Projet, Tâches, Équipe, « À valider » ; Givre et Onyx Noir, Korin et Windows | validation de l'utilisateur |
| 1 | l'Accueil sur ce qui existe : séances, accords, « À relire » | utile sans rôle ni tâche |
| 2 | rôles et espaces | une séance lancée par un rôle reçoit ses consignes et ses droits |
| 3 | tâches : fichiers, index, écran, outils `task_*` de `cortex mcp` | une semaine de développement suivie dedans |
| 4 | worktree par tâche, relecture du diff | deux tâches en parallèle sur un dépôt |
| 5 | déroulements : phases, livrables, validations, allers-retours ; les rôles du §4.1 | une « évolution » réelle menée de bout en bout, consommation comparée à une séance seule |
| 6 | la taille « projet » : designers, recette avec captures | une petite app neuve, du cadrage au paquet |
| 7 | `korin-office` en lecture, l'espace Quotidien | la semaine résumée sans erreur |
| 8 | brouillons et propositions | rien d'écrit sans accord, essai avec un courrier piégé |
| 9 | modèle Activité de Base, devis et relances | un dossier client complet, sur des données d'essai |
| 10 | tâches planifiées par `agentjob` | à décider après l'usage |

Chaque étape laisse une app utilisable. **On s'arrête après l'étape 3, puis après la 5, pour juger à l'usage.**

## 10. Questions à l'utilisateur

1. **L'activité est-elle en Belgique ou en France**, existe-t-elle déjà, et que vend-elle (heures, forfaits, produits) ?
   Cela décide du modèle Activité.
2. **Facturation dehors au début**, avec l'outil du comptable ou un prestataire : d'accord ?
3. **Les données de clients peuvent-elles partir chez Anthropic ou Mistral**, ou faut-il un modèle local pour cet espace ?
4. **Où travaillez-vous surtout** pour l'activité et le quotidien, Korin ou Windows ? Si c'est Windows, l'étape 7 change.
5. **Le nom** : garder Cortex (proposé) ?
6. **Les validations d'un projet** : à chaque phase (proposé), ou seulement après les maquettes et à la recette ?
7. **Quels projets** : ceux de Korin d'abord (proposé), ou aussi des sites et apps Windows pour des clients ? Le Testeur
   n'a pas les mêmes outils.

## 11. Sources

FounderOS : `README.md`, `SPEC.md`, `spec/modules/M05`, lus le 01/01/2027. Facturation, d'après des résumés de
recherche, pages non lues en entier :
[calendrier français, service-public.gouv.fr](https://entreprendre.service-public.gouv.fr/actualites/A18953?lang=fr),
[obligation belge, news.belgium.be](https://news.belgium.be/fr/node/39724/pdf),
[exceptions belges, Wolters Kluwer](https://www.wolterskluwer.com/fr-be/expert-insights/exceptions-to-mandatory-e-invoicing),
[facturer en Belgique, Eurofiscalis](https://www.eurofiscalis.com/facturer-un-client-en-belgique/),
[conservation, Accountable](https://www.accountable.eu/fr-be/blog/conservation-des-factures).
