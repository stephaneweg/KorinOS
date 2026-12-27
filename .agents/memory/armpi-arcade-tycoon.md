# Arcade Tycoon (jeu de gestion, proposé le 27/12/2026)

- Demande : un tycoon de salle d'arcade « dans le même style » que Korinville (salle, snack, atelier, studio), avec les kits de `kits2.zip`.
- **Analyse et proposition d'abord** : `docs/etude/ARCADE-TYCOON.md`. Ne pas coder le jeu avant l'accord de l'utilisateur.
- L'utilisateur trouve le GDD (le sien) « un peu poussif dans les mécaniques » : la proposition allège les stocks, les prix et la fatigue.
- Maquette d'ambiance (moteur de Korinville) : `tools/arcadetycoon/mockup/`, code jetable aux chemins du bac à sable.
  `conv.py` convertit les `.gltf` de KayKit en `.glb` à palette 512 ; échelle : KayKit x 0,42 environ pour une case.
