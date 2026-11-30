---
name: armpi-base-de-donnees
description: "App comme Access sur SQLite (Records proposé) + exposer formulaires/états sur webd avec la connexion Korin : études technique et design du 30/11, maquettes, rien de validé ni de commencé"
metadata:
  type: project
---

Le 30/11/2026, l'utilisateur a demandé une étude technique et une étude de design pour l'app de base de données
(comme Access, données en SQLite : tables, vues, requêtes, formulaires, états), avec une fonction de plus : **exposer
un formulaire ou un état sur webd** (`site/Forms/<nom>`, `site/Reports/<nom>`), seulement ceux cochés « Exposer »,
l'autorisation par la **connexion Korin**. C'est aussi le début des **exécutables de webd** (natif d'abord, C# et PHP
plus tard) ; le module de la base de données est le premier.

Faits le 30/11 (à valider par l'utilisateur, rien de commencé dans le code) :
- `docs/etude/BASE-DE-DONNEES.md` : SqlKit (C, pilote SQLite en module), **verrous de fichiers dans vfs en étape 0**
  (aujourd'hui `F_SETLK`/`flock` ne font rien dans libposix : SQLite n'est sûr que dans un process), journal DELETE
  pas WAL, fichier `.records.db` + tables `korin_*` (objets en JSON), tables STRICT, `src/lib/dbforms` (rendu UIKit et
  HTML), webd 1.1 (POST, sessions, `/_korin/login`), gestionnaires **FastCGI** sur socketpair connecté (variante Korin, natif ; PHP demandera un vrai socket d'écoute : listen/accept AF_UNIX absents) et
  **proxy** (.NET), travailleur à l'uid du publieur, nouvelle op **`AUTH_WEB`** d'authd (AUTH_VERIFY ouvre le coffre et
  compte les échecs par appelant), login refusé en http hors localhost. 12 questions.
- `docs/DESIGN-BASE-DE-DONNEES.md` + `docs/maquettes/base/maquettes.html` (13 écrans a–m, 22 états, Givre/Onyx Noir) :
  nom **Records** recommandé ; 11 questions.

**Why:** suite de la ligne « À venir » de BUREAUTIQUE.md (19/11) ; même démarche que Diagram et Folio (étude puis
maquettes validées avant le code).

**How to apply:** attendre les réponses (questions §13 technique, §12 design) avant d'écrire du code ; noter les
réponses dans les deux docs (§ « Réponses de l'utilisateur ») comme pour DESIGN-DIAGRAMMES.md. Voir [[armpi-idee-web]]
(webd), [[armpi-a-faire]] (plan bureautique), [[armpi-pas-de-securite-attaquant]].
