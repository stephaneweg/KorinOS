# fcgi

Écrire une page de site en C : un exécutable FastCGI que webd lance et garde en vie (docs/WEB.md, « Gestionnaires » ;
étude docs/etude/BASE-DE-DONNEES.md §7.2). `baseweb` (le module web de Base, étape 6) en sera le premier client.

| Fichier | Contenu |
|---|---|
| `fcgi.h` | l'API : `fcgi_accept`, `fcgi_param`, `fcgi_body`, `fcgi_status`, `fcgi_header`, `fcgi_write` / `fcgi_printf` / `fcgi_html`, `fcgi_login`, `fcgi_csrf_field`, `fcgi_form`, `fcgi_query`, `fcgi_finish` |
| `fcgi.c` | le protocole côté programme : fd 0 connecté (le socketpair de webd, la variante de Korin) ou qui écoute (la norme : `accept`), une requête à la fois, `FCGI_KEEP_CONN`, réponse en flux, `GET_VALUES` |
| `hello.c` | l'exemple `hello.fcgi` : les paramètres, un formulaire avec le jeton, une page protégée, une réponse en flux |

Construits par `tools/pc/apps.sh webd` : dans Korin, `/devtools/fcgi` (`fcgi.h`, `libfcgi.a`, `hello.c`) et
`/devtools/bin/hello.fcgi` (un programme se lance d'un dossier d'exécutables de `/etc/exec.txt`, ou après `chmod +x`) ; pour les apps construites sur le PC, `build/pc/gcc/include/fcgi.h` et `build/pc/gcc/lib/libfcgi.a`.

```sh
gcc -I/devtools/fcgi page.c /devtools/fcgi/libfcgi.a -o page.fcgi
```

```ini
[site essai]
root    = /home/site
bind    = http://*:8080
handler = /page  fastcgi  /home/site-bin/page.fcgi  user=user  workers=2
```
