---
type: workflow
title: Projet
ai: yes
---
Une app ou un grand morceau, du besoin à la livraison.

## Cadrage
- role: lead
- deliver: brief.md
- accept: user
Le but, ce qui est dedans et dehors, ce qui est déjà tranché, comment on saura que c'est réussi. Les questions à
l'utilisateur se posent ici, en une fois (team_escalate), chacune avec le choix recommandé.

## Analyse fonctionnelle
- role: functional-analyst
- deliver: functional.md
- accept: lead, tester
Cas d'usage, règles, cas limites, critères d'acceptation numérotés et vérifiables.

## Parcours
- role: ux-designer
- deliver: ux.md
- accept: functional-analyst

## Maquettes
- role: ui-designer
- deliver: mockups/
- accept: ux-designer, technical-analyst
Un fichier HTML autonome par écran (mockups/<ecran>.html), en thème clair et sombre.

## Analyse technique
- role: technical-analyst
- deliver: technical.md, plan.md
- accept: developer, lead
L'architecture, ce qu'on réutilise, les risques ; puis le plan. Crée les tâches avec task_add, dans l'ordre, avec leurs
dépendances.

## Réalisation
- role: developer
- accept: reviewer, tester
- each: task

## Recette
- role: tester
- deliver: test-report.md
- accept: functional-analyst
Chaque critère d'acceptation et sa preuve (commande, sortie, capture d'écran). Un défaut qui compte devient une tâche (task_add).

## Livraison
- role: writer
- deliver: release.md
- accept: user
L'aide et les notes de version dans le dépôt ; release.md : ce qui a été fait, comment l'essayer, ce qui reste, les décisions
à connaître.
