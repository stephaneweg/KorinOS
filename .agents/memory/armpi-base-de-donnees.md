---
name: armpi-base-de-donnees
description: "App Base (comme Access, SQLite, DBKit) + exposer formulaires/états sur webd avec la connexion Korin : études et maquettes du 30/11, réponses notées, concepteur à la LightSwitch à valider, rien de codé"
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
`.base.db` proposée par l'étude, pas confirmée) ; kit **DBKit** (préfixe `db_`) ; formulaires et états **dans le fichier
SQLite** (`korin_objects`, JSON) ; verrous de fichiers **dans vfs** en étape 0 ; tables STRICT ; expressions par
SQLite ; **BASIC des formulaires plus tard** ; FastCGI (natif, sur socketpair connecté ; PHP demandera un vrai socket
d'écoute) et proxy (.NET) ; **connexion aussi en http** (avertissement, cookie Secure seulement en https) ; `AUTH_WEB` ;
travailleur au compte du publieur **ou d'un autre compte** (base dans PUBLIC ou règle `/etc/access.ini`, élévation) ;
qui voit / mode **demandés au moment de cocher Exposer** ; **pas d'import Access** ; **PC d'abord**, Pi plus tard ;
Cardfile reste. Concepteur : **à la Visual Studio LightSwitch** (table et ses relations au même endroit, relation dite
en phrases) ; écrans c–f refaits le 30/11, et questions ouvertes : garder le schéma d'ensemble (d), variante simple des
requêtes, formulaires en arbre (recommandé) ou à positions libres.

**Why:** ligne « À venir » de BUREAUTIQUE.md (19/11) ; même démarche que Diagram et Folio (étude puis maquettes
validées avant le code).

**How to apply:** attendre l'avis sur les maquettes LightSwitch et les questions 12 à 14 du design avant de coder ;
noter les réponses dans §12 bis / §13 bis. Lectures faites par l'étude (à corriger si l'utilisateur dit autre chose) :
le premier « D8 : oui » = D5 (copie automatique), « T5 » en double = T4 ok. Voir [[armpi-idee-web]] (webd),
[[armpi-a-faire]] (plan bureautique), [[armpi-pas-de-securite-attaquant]].
