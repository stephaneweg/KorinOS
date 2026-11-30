---
name: armpi-base-de-donnees
description: "App Base (comme Access, SQLite, DBKit, concepteur à la LightSwitch) + exposer formulaires/états sur webd avec la connexion Korin : études et maquettes validées le 01/12, rien de codé"
metadata:
  type: project
---

Le 30/11/2026, l'utilisateur a demandé une étude technique et une étude de design pour l'app de base de données
(comme Access, données en SQLite : tables, vues, requêtes, formulaires, états), avec une fonction de plus : **exposer
un formulaire ou un état sur webd** (`site/Forms/<nom>`, `site/Reports/<nom>`), seulement ceux cochés « Exposer »,
l'autorisation par la **connexion Korin**. C'est aussi le début des **exécutables de webd** (natif d'abord, C# et PHP
plus tard) ; le module de la base de données est le premier.

Documents : `docs/etude/BASE-DE-DONNEES.md` (§13 bis : réponses), `docs/DESIGN-BASE-DE-DONNEES.md` (§12 bis : réponses
et questions 12 à 14), `docs/maquettes/base/maquettes.html` (13 écrans a–m, 26 états, Givre/Onyx Noir).

**Décisions de l'utilisateur (30/11)** : nom **Base** (`base.app`, `HOME:` / `PUBLIC:/documents/base` ; extension
`.base.db` retenue le 01/12) ; kit **DBKit** (préfixe `db_`) ; formulaires et états **dans le fichier
SQLite** (`korin_objects`, JSON) ; verrous de fichiers **dans vfs** en étape 0 ; tables STRICT ; expressions par
SQLite ; **BASIC des formulaires plus tard** ; FastCGI (natif, sur socketpair connecté ; PHP demandera un vrai socket
d'écoute) et proxy (.NET) ; **connexion aussi en http** (avertissement, cookie Secure seulement en https) ; `AUTH_WEB` ;
travailleur au compte du publieur **ou d'un autre compte** (base dans PUBLIC ou règle `/etc/access.ini`, élévation) ;
qui voit / mode **demandés au moment de cocher Exposer** ; **pas d'import Access** ; **PC d'abord**, Pi plus tard ;
Cardfile reste. Concepteur : **à la Visual Studio LightSwitch** (table et ses relations au même endroit, relation dite
en phrases), **maquettes validées le 01/12** ; schéma d'ensemble gardé en lecture seule ; requêtes : grille d'Access
**et** variante simple (filtre, tri, paramètres) ; **formulaires sans position libre** : piles et grilles (StackPanel,
GridView) ; les états gardent bandes et points (lecture de l'étude). Exposer : par défaut **le compte actuel** seul.

**Why:** ligne « À venir » de BUREAUTIQUE.md (19/11) ; même démarche que Diagram et Folio (étude puis maquettes
validées avant le code).

**How to apply:** études et maquettes validées (01/12) ; prochaine étape du plan : étape 0 (verrous de vfs) puis
DBKit, quand l'utilisateur lance le code. Réponses dans §12 bis (design) et §13 bis (technique). Voir [[armpi-idee-web]] (webd),
[[armpi-a-faire]] (plan bureautique), [[armpi-pas-de-securite-attaquant]].
