---
type: workflow
title: Évolution
ai: yes
---
Une fonction de plus dans un programme qui existe.

## Analyse
- role: functional-analyst
- deliver: functional.md
- accept: technical-analyst
Une page : le besoin, les règles, les critères d'acceptation numérotés. Si un écran change, décris-le ici.

## Plan
- role: technical-analyst
- deliver: plan.md
- accept: developer
Une page : l'approche, les fichiers touchés, les risques. Puis crée les tâches avec task_add.

## Réalisation
- role: developer
- accept: reviewer, tester
- each: task

## Recette
- role: tester
- deliver: test-report.md
- accept: functional-analyst
Chaque critère d'acceptation : ce qui a été lancé, ce qu'on a vu, bon ou non. Un défaut qui compte devient une tâche (task_add).
