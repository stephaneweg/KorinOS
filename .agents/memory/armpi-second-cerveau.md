---
name: armpi-second-cerveau
description: "04/12 : Mnemo (nom provisoire), mémoire personnelle des agents + séances Claude Code/Vibe dans une app neuve en Rust ; étude docs/etude/SECOND-CERVEAU.md, rien de validé, maquettes à faire"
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
- il y a des connaissances **transversales**, hors de tout projet ; la mémoire est **partagée entre agents**.

Proposé, pas encore tranché : dossier Markdown `HOME:/memory` (`me/`, `domains/`, `projects/`, `inbox/`), index
SQLite FTS5, **briefing de démarrage** (`mnemo brief`), commande `mnemo`, serveur MCP stdio `mnemo mcp`, compétence
`korin-memory`, « À relire » pour les notes des agents. Les 8 questions sont au §14 de l'étude, dont le nom.

**Why:** les agents perdent du temps et des tokens à refaire le contexte ; `.agents/memory` en est le prototype, mais
son index n'est qu'une liste.
**How to apply:** attendre ses réponses au §14 et la validation des maquettes avant de coder. Correction faite en
discussion : korin-mcp est en **stdio**, pas en HTTP ; claude-acp n'a que le transport HTTP pour MCP.
