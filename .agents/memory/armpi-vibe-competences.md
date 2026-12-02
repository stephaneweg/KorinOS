---
name: armpi-vibe-competences
description: "Vibe connaît Korin (13/11/2026) — AGENTS.md + 6 compétences dans tools/vibe/home, paquets python/vibe publiés, ce que Vibe rate sur le Pi"
metadata:
  node_type: memory
  type: project
  originSessionId: bceb4a7a-460a-472e-b8c1-788ccf40c9c1
  modified: 2026-11-13T00:07:45.143Z
---

`tools/vibe/home/` : `AGENTS.md` ($VIBE_HOME = /sd0/.vibe, lu à chaque séance) et les compétences korin, korin-app,
korin-csharp, korin-freebasic, korin-graphics (le « mentor » du dessin et des jeux, demandé par l'utilisateur),
korin-diag. `tools/vibe/home.py <racine>` les pose (build.ps1 l'appelle ; la carte de l'utilisateur : `E:\`).
Publiés le 13/11 dans main (59fb4863) : python 1.0.0, vibe 1.0.0 (+ vibe-data-1/-2), armpi 2026.11.30 (arbre POSIX),
gcc 1.0.10 (premiers relais lib<kit>.a et en-têtes des kits : la 1.0.9 n'en avait pas), bash 1.0.2, git 2.51.1.
Publication partielle depuis les archives publiées (docs/PAQUETS.md), jamais depuis une carte d'essai entière.

**Why:** sur le Pi, Vibe (modèle plus petit) ne charge pas toujours les compétences de lui-même et devine l'API
(jeu d'astéroïdes vide : `ui_vp_line` en pixels au lieu de 1/16) ; l'utilisateur a dû le guider.
**How to apply:** corriger d'abord les compétences et AGENTS.md (directifs, pièges concrets) quand Vibe rate ;
conseiller `/korin-app` en début de séance et une nouvelle séance après une mise à jour des compétences. Pas encore
essayé sur le Pi : fin d'install de vibe par pkg, redémarrage sur 2026.11.30, reprise de séance de l'app corrigée.
Voir [[armpi-python-vibe]], [[armpi-paquets]].

**02/12/2026, prompt de Vibe allégé** (demande : « il n'a besoin que des infos nécessaires en plus du message ; le
reste il peut le lire dans les skills ») ; mesuré sur un banc (Vibe 3.1.2 sans mode code, faux serveur qui capture la
1re requête) : 52,4 Ko ≈ 14 500 tokens → 24,1 Ko ≈ 6 700. Ce qui change :
- agent-skills : descriptions des compétences coupées à leur tête (tools/agents/home.py, 120 car. au plus ; le dépôt
  garde les longues) ; tools/vibe/home/AGENTS.md réécrit (2 Ko, à jour : un seul arbre, pas « assembleur du Pi ») ;
  nouveau tools/vibe/home/base.md → /res/agents/vibe/base.md.
- vibe (korin.patch, `_korin_base_prompt`) : KORIN_VIBE_BASE_PROMPT (fichiers séparés par « : ») remplace le texte de
  base anglais du SDK (~10,5 Ko) ; le cœur Rust ajoute quand même « Autonomy » et « Available Skills » (pas dans
  base.md). system_prompt_id ne sert pas (4 variantes du SDK seulement) ; un profil d'agent le pourrait mais casse les
  modes. libacp pose KORIN_VIBE_BASE_PROMPT=/res/agents/vibe/base.md:/res/agents/vibe/AGENTS.md (si base.md existe),
  VIBE_DISABLED_TOOLS=["cron","unified_harness_scratchpad"] (les variables VIBE_* marchent, listes concaténées au
  config.toml), ne copie plus AGENTS.md dans le compte et renomme une fois l'ancienne copie en AGENTS.md.old.
  build-pc.sh retire les compétences intégrées import, worktree, create-plugin (disabled_skills/disabled_plugins
  ne touchent pas le plugin intégré « vibe »).
- descriptions des SKILL.md de Koton, Forge, TerraCube, Arabesque raccourcies (publiées avec la prochaine version
  de chaque app).
- **Publié le 02/12** (« publie ») depuis le cloud : agent-skills 1.0.1, vibe-data-2 1.0.2 (_runtime.py et son .pyc
  checked-hash refait par un Python 3.14 de uv, 3 compétences retirées par --drop), vibe 1.0.12 (vibe.app et bin/agent avec
  la libacp nouvelle ; --force comme en novembre) ; arbre = les archives publiées extraites + les changements.
  À vérifier sur le ZBook : nouvelle séance de Vibe, ~/.local/vibe/AGENTS.md.old présent, réponses de gpt-oss.
