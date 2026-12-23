# Muse Chat

Une conversation de bureau avec la Muse, en C++20 sur l'UIKit : l'historique, un champ de saisie, et un avatar
aux deux yeux cyan dessiné en direct (content, curieux, perplexe, amusé, fâché, amoureux, réflexion). Les yeux
suivent la souris et clignent ; « sois fâché », « sois amoureux »… changent l'expression avant la réponse.
Détails : [docs/MUSECHAT.md](../../../docs/MUSECHAT.md).

- `main.cpp` : la fenêtre, l'avatar, la boucle (une image toutes les 40 ms).
- `data/envoi.py` : le programme d'aide, posé dans `/apps/musechat.app/` ; il lit le message sur son entrée et
  imprime la réponse de la Muse.
- `data/lang-en.txt` : les mots en anglais.

Construire dans l'OS : `pibuild app src/apps/musechat musechat` ; sur le PC de développement :
`sh tools/pc/apps.sh musechat`.
