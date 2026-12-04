---
name: armpi-second-cerveau
description: "04/12 : second cerveau IA (Cerebro, Cortex ou Synapse ; Cortex en attendant), mémoire des agents + séances Claude Code/Vibe, app neuve en Rust, portable Korin + Windows ; étude docs/etude/SECOND-CERVEAU.md, questions §15, maquettes à faire"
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
- nom à choisir entre **Cerebro, Cortex, Synapse** (l'étude dit Cortex en attendant, recommandé) ;
- dossiers de mémoire : `HOME:/memory` par défaut, **paramétrable, un ou plusieurs** (dont `PUBLIC:/`) ;
- notes perso comprises, mais **seulement celles qu'il marque pour l'IA** (champ `ai:`, hérité de la catégorie) ;
- consolidation **à la demande**, par Claude ou l'agent à qui il la demande ;
- **ne pas toucher à claudecode.app** (pas de crate partagée) : Cortex a son propre code de conversation ;
- **portable : une version Windows au même design** (egui : egui-korin sous Korin, eframe sous Windows).

Proposé : `me/`, `domains/`, `projects/`, `personal/`, `inbox/` ; index SQLite FTS5 par compte et par machine ;
**briefing de démarrage** (`cortex brief`), commande `cortex`, serveur MCP stdio `cortex mcp`, compétence
`korin-memory` ; « À relire » (il ne savait pas : proposé tout à relire au début, puis « accepter sans relire » par
agent). Questions restantes au §15 de l'étude (nom, À relire, crochet, cadre Windows, synchronisation).

**Why:** les agents perdent du temps et des tokens à refaire le contexte ; `.agents/memory` en est le prototype, mais
son index n'est qu'une liste.
**How to apply:** attendre ses réponses au §15 et la validation des maquettes avant de coder. Correction faite en
discussion : korin-mcp est en **stdio**, pas en HTTP ; claude-acp n'a que le transport HTTP pour MCP.
