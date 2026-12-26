# Jamendo

La musique libre de [Jamendo](https://www.jamendo.com) : des centaines de milliers de titres sous licence Creative
Commons, à écouter gratuitement, et souvent à télécharger.

## La clé d'accès

Jamendo demande une clé à chaque application : un **client_id**. Korin a le sien, déjà dans l'app : rien à faire.

Son nombre de requêtes est limité et partagé par tous ceux qui s'en servent. Si Jamendo ne répond plus, vous pouvez
prendre le vôtre, gratuit :

1. Sur [devportal.jamendo.com](https://devportal.jamendo.com), créez un compte de développeur, puis une application.
2. Copiez son **Client ID** (pas le Client Secret, qui ne sert pas ici).
3. Dans Jamendo : **Fichier > Clé d'accès Jamendo…**, collez-le, **OK**. Il est gardé dans votre coffre à secrets.
   Le champ vidé : de retour à celui de Korin.

## Écouter

- À gauche : **Populaires cette semaine**, **Nouveautés**, et une **radio par genre** (Rock, Jazz, Électronique…) :
  les titres du genre s'enchaînent, la suite arrive quand la liste se termine.
- En haut : la **recherche** (titres, artistes, albums), puis **Entrée**.
- **Double-clic** ou **Entrée** sur un titre : il joue (le premier instant, il arrive).

En bas, la barre de lecture : précédent, lecture ou pause, suivant, la position (un clic dessus y va), le temps.

| Touche | Effet |
|---|---|
| Espace | lecture ou pause |
| Ctrl+→, Ctrl+← | titre suivant, précédent |
| Ctrl+F | la recherche |
| Ctrl+S | télécharger le titre |
| Ctrl+W | fermer |

## Télécharger

**Fichier > Télécharger le titre** (Ctrl+S) garde le titre en cours dans `HOME:/music/Jamendo` (« Artiste -
Titre.mp3 »), où le Media Player le trouve. Seulement si sa licence le permet : Jamendo le dit pour chaque titre.
Respectez la licence Creative Commons de l'artiste (souvent : le citer, pas d'usage commercial).

## La carte

Fermer la fenêtre pendant la lecture la réduit en **carte** en bas à droite de l'écran, au-dessus des autres
fenêtres : la musique continue. Son bouton agrandir, ou un double-clic sur elle, rend la fenêtre comme elle était ; fermer la carte arrête la
musique.
