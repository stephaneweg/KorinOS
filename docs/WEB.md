# Le serveur web de Korin : webd

Le serveur web « maison » du plan du PC ([etude/PC-PILOTES.md](etude/PC-PILOTES.md), « Ordre du plan », décision du
14/11 : pas Apache, un serveur écrit pour Korin). Un seul programme, `/sys/webd` (C sur libposix, TLS par
OpenSSL), sources dans `src/sys/webd`, et son volet de Réglages, `/sys/applets/webd.so`, installés ensemble par le
paquet **webd**. WebStudio s'en servira ([DESIGN-WEBSTUDIO.md](DESIGN-WEBSTUDIO.md), §5.4).

Première version (14/11/2026) : fichiers statiques. **Version 1.1 (01/12/2026)** : les programmes des sites
(gestionnaires FastCGI, §2 bis), la connexion de Korin (sessions, `/_korin/login`, jeton CSRF, §2 ter) : ce qu'il
faut au module web de la base de données ([etude/BASE-DE-DONNEES.md](etude/BASE-DE-DONNEES.md) §7 et §8). PHP et
.NET viendront par d'autres genres de gestionnaires (§7).

## 1. Ce qu'il sert

* **HTTP/1.1** : `GET`, `HEAD`, `OPTIONS` pour les fichiers (les autres : 405) ; `POST`, `PUT`, `DELETE`, `PATCH`…
  passés aux gestionnaires ; la connexion est gardée (1 000 requêtes, 15 s d'attente) ; un thread par connexion,
  128 au plus.
* **Requêtes** (1.1) : la chaîne de requête séparée du chemin (les fichiers l'ignorent) ; le corps lu en entier,
  `Content-Length` ou `Transfer-Encoding: chunked`, `max_body` du site au plus (8 Mo par défaut, 413 au-delà),
  `Expect: 100-continue` ; le corps d'une requête sur un fichier est jeté.
* **Hôtes virtuels** : chaque site a ses liaisons (schéma, nom d'hôte, port) ; une requête va au site dont l'hôte
  correspond à `Host`, sinon au site lié à `*` sur ce port, sinon au premier site du port.
* **Fichiers** : type MIME par l'extension, `ETag` et `Last-Modified` (304), plages d'octets (206 : vidéos), page
  d'index (`index.html`, `index.htm` par défaut), redirection 301 d'un dossier sans `/`, liste d'un dossier sans index
  si `listing = 1`, `404.html` du site pour les pages absentes.
* **Refusés** (404) : `..`, `\`, `:`, et les fichiers cachés (`/.git/…`, `/.webstudio/…`), sauf `/.well-known/`
  (Let's Encrypt).
* **HTTPS** : TLS 1.2 et 1.3, un certificat par nom d'hôte choisi par **SNI** ; un hôte sans certificat en reçoit un
  **auto-signé** au démarrage (dit dans le journal). Un port sert http ou https, pas les deux.
* **Journal** : `/var/log/webd.log` (date, site, méthode, chemin, code, octets, durée) ; au-delà de 2 Mo il
  devient `webd.log.old`.

## 2. La configuration : `/etc/web/sites.ini`

```ini
[site atelier-photo]
root    = HOME:/sites/atelier-photo
bind    = http://*:80
bind    = https://photo.exemple.be:443
index   = index.html index.htm
listing = 0
enabled = 1
```

Une liaison : `http://` ou `https://`, un nom d'hôte ou `*` (tout nom), le port (80 et 443 par défaut). Le fichier est
réécrit par `webd site …` et par Réglages (les commentaires ne sont pas gardés, sauf l'en-tête). Les certificats sont
dans `/etc/web/certs` : `<hôte>.crt` (le certificat, puis sa chaîne) et `<hôte>.key` ; `*` : `default.crt`.

## 2 bis. Les gestionnaires (1.1)

Un **gestionnaire** passe les requêtes d'un préfixe de chemin (ou d'une extension) à un **programme** que webd lance
et garde en vie : FastCGI, le contrat des exécutables (étude BASE-DE-DONNEES §7.2).

```ini
[site compta]
root     = /home/anne/sites/compta
bind     = https://*:443
max_body = 16M
handler  = /hello  fastcgi  /devtools/bin/hello.fcgi  user=anne  workers=2  timeout=60
handler  = *.fcgi  fastcgi  /home/anne/bin/pages.fcgi
```

* **Choix** : un motif d'extension (`*.ext`) d'abord, puis le plus long préfixe qui correspond à des segments entiers
  (`/api` prend `/api` et `/api/x`, pas `/apiary`) ; sinon les fichiers du site. Avec `pass_files = 1` (le défaut),
  un **fichier ordinaire** qui existe sous `root` reste servi tel quel en `GET` ou `HEAD` (une feuille de style sous
  `/hello/`) ; un dossier ne compte pas : un gestionnaire sur `/` reçoit `/`.
* **Les travailleurs** : `workers=` (1 à 8, 2 par défaut) process par gestionnaire, lancés à la première requête et
  gardés ; une requête à la fois chacun ; une requête de plus attend qu'un se libère (503 au bout du délai). webd les
  lance par `fork`, le bout d'un `socketpair` déjà connecté en fd 0 (la variante de Korin : la norme veut un socket
  qui écoute, que libposix n'a pas en `AF_UNIX` ; `src/lib/fcgi` sait les deux), `setuid` au compte `user=` (sans
  lui : le premier compte d'uid 1000 ou plus, jamais `system` sans le dire), `execve`. Un travailleur qui meurt est
  relancé à la requête suivante (502 pour celle qu'il servait) ; un qui dépasse `timeout=` (60 s) est tué (504). Au
  rechargement et à l'arrêt du service, ils s'arrêtent (ceux qui servent, à la fin de leur requête).
* **Les paramètres** : ceux de CGI (`REQUEST_METHOD`, `REQUEST_URI`, `SCRIPT_NAME` = le préfixe, `PATH_INFO` = la
  suite, `QUERY_STRING`, `CONTENT_TYPE`, `CONTENT_LENGTH`, `HTTP_*`, `REMOTE_ADDR`, `SERVER_NAME`, `SERVER_PORT`,
  `HTTPS`, `DOCUMENT_ROOT`, `SCRIPT_FILENAME`), et ceux de Korin : `REMOTE_USER`, `KORIN_UID`, `KORIN_GROUPS`,
  `KORIN_CSRF` (avec une session), `KORIN_LOGIN_URL`, `KORIN_SITE`, `KORIN_HANDLER_ARGS` (la suite de la ligne :
  `db=… user=…`, aussi dans l'environnement du programme).
* **La réponse** est relayée en flux : l'en-tête CGI du programme (`Status:`, `Location:` -> 302, ses en-têtes), puis
  le corps par morceaux (`chunked` en HTTP/1.1, sauf si le programme donne `Content-Length`) : un état de 300 pages
  ne tient pas en mémoire. Ce que le programme écrit sur `FCGI_STDERR` va au journal.
* **Écrire un programme** : `src/lib/fcgi` (C), dans Korin sous `/devtools/fcgi` ([README](../src/lib/fcgi/README.md)) :
  `gcc -I/devtools/fcgi page.c /devtools/fcgi/libfcgi.a -o page.fcgi` ; l'exemple `hello.fcgi`.

## 2 ter. La connexion de Korin (1.1)

webd fait la connexion pour tous les gestionnaires (étude BASE-DE-DONNEES §8) :

* **`/_korin/login`** (sur tous les sites) : la page de connexion, aux couleurs de Korin, en français ou en anglais
  (`Accept-Language`), sans script ; son modèle peut être remplacé par `/etc/web/login.html` (les champs `{{title}}`,
  `{{site}}`, `{{warning}}`, `{{token}}`, `{{next}}`, `{{l_user}}`, `{{l_pass}}`, `{{l_go}}`, `{{error}}`, `{{lang}}`).
  Le formulaire porte un jeton propre à la page (cookie `korin_login`, champ caché) : une connexion ne peut pas être
  forcée depuis un autre site. Le mot de passe va à **authd** (`AUTH_WEB`) : le coffre du compte n'est pas ouvert, un
  compte sans mot de passe et `system` sont refusés, les échecs sont comptés par compte et par adresse du client.
  Accepté : une **session** (256 bits tirés au hasard, en mémoire, 30 minutes sans activité, 12 heures au plus,
  perdues au redémarrage de webd), le cookie `korin_session` (`HttpOnly`, `SameSite=Lax`, `Secure` en https), puis 303
  vers `next` (un chemin du site seulement : `//autre.site` donne `/`).
* **En http** ailleurs que sur `localhost` ou `127.*`, la page avertit que le mot de passe passe en clair, avec le
  lien https du site s'il en a un (réponse de l'utilisateur du 30/11 : la connexion marche aussi en http).
* **Une page protégée** : le programme répond 401 avec `X-Korin-Login: required` (`fcgi_login`) ; webd redirige le
  navigateur (303) vers `/_korin/login?next=…`, et garde le 401 pour un client qui demande du JSON.
* **`POST /_korin/logout`** efface la session ; **`GET /_korin/whoami`** rend le compte en JSON
  (`{"user":null}` sans session).
* **Contre les formulaires piégés** : une requête qui modifie (tout sauf `GET`, `HEAD`, `OPTIONS`) d'une session
  porte son jeton (champ `korin_csrf` d'un formulaire urlencodé ou multipart, ou en-tête `X-Korin-CSRF`), vérifié par
  webd avant le gestionnaire, et son `Origin`, s'il est là, doit être l'hôte du site ; sinon 403. Les programmes n'ont
  qu'à mettre le champ (`fcgi_csrf_field`).

## 3. Les commandes

| Commande | Effet |
|---|---|
| `webd` | le service : les sites de la configuration ; sans site, il attend un `webd reload` |
| `webd stop`, `webd reload`, `webd status` | arrêter, relire la configuration (SIGHUP), état et sites |
| `webd check` | lit la configuration, dit ce qui manque (dossier, liaison, certificat) |
| `webd site list` | les sites |
| `webd site add NOM DOSSIER [LIAISON…]` | un site (sans liaison : `http://*:80`) |
| `webd site remove NOM`, `enable NOM`, `disable NOM`, `listing NOM 0\|1` | |
| `webd site bind NOM add\|remove LIAISON` | |
| `webd site handler NOM add PREFIXE fastcgi PROGRAMME [cle=valeur…]` | un gestionnaire (le même préfixe : remplacé) ; Base l'écrit en publiant une base (élevée) |
| `webd site handler NOM remove PREFIXE` | |
| `webd cert list` | les certificats, leur émetteur, leur fin |
| `webd cert self HÔTE [JOURS]` | un auto-signé (P-256, 825 jours) |
| `webd cert csr HÔTE` | une demande `HÔTE.csr` et sa clé en attente `HÔTE.pending.key` |
| `webd cert import HÔTE FICHIER` | le certificat reçu (et sa chaîne) pour la clé en attente ; puis `webd reload` |
| `webd cert remove HÔTE` | |
| `webd --dev DOSSIER [--port N]` | l'instance de WebStudio (§5) |

Une commande qui change la configuration fait relire le service en marche. Le numéro du service est dans
`/tmp/webd.pid`. Les commandes se tapent `webd …` (`/bin/webd`) : le même programme est aussi dans `/sys/webd`
pour init2, mais un programme de `/sys` lancé par bash passe par init2 et n'écrit qu'au journal (comme `intelgpu`).

**Démarrer avec Korin** : la ligne `/sys/webd` dans `/etc/services.txt` (init2), que la case de Réglages
écrit ou retire. Le paquet ne l'ajoute pas : le serveur ne se lance que si l'utilisateur le demande.

## 4. Le volet de Réglages, et les applets installées

Le volet **Serveur web** n'est pas dans Réglages : c'est un module que le paquet webd pose dans
`/sys/applets/webd.so`. Réglages cherche les modules de ce dossier au démarrage et les ajoute à sa liste, après
ses volets, par ordre de nom ; sans le paquet, pas de volet (décision de l'utilisateur du 14/11 : les applets se
découvrent, comme dans Onyx, et s'affichent dans Réglages, pas dans une fenêtre à part).

* **Le contrat** (`src/apps/control/control.h`, « les applets installées ») : le module exporte en C
  `korin_applet_abi` (= `APPLET_ABI`, 1) et `korin_applet` (un `Applet` : nom, libellé, titre, icône, `open`, `apply`,
  `needs`). Il se sert du cadre de Réglages (`ap`, `ui`, `TR`, `spawn`…) et des relais d'UIKit de l'hôte.
* **Comment** : Réglages est relié en hôte de dlopen (`-rdynamic`, [POSIX.md](POSIX.md), « dlopen ») ; le module est
  `g++ -fPIC -shared -nostdlib++`, sans exceptions ni RTTI, sans libc ni libstdc++ à lui (il prend celles de
  l'hôte). Un module d'une autre ABI est laissé (message sur la sortie d'erreur de Réglages).
* **Différence avec Onyx** : là, chaque volet était un programme à part qui dessinait dans une surface partagée.
  Elegant ne compose pas la surface d'un autre programme dans une fenêtre ; le module chargé par Réglages donne le même
  résultat pour l'utilisateur, avec les widgets d'UIKit.
* Le volet : état du service (Démarrer, Arrêter), « Démarrer avec Korin », les sites (Ajouter, Activer ou
  désactiver, Retirer, Ouvrir dans Jet), les liaisons du site choisi (Ajouter, Retirer), son certificat (Auto-signé,
  Demande (CSR), Importer). Il lit et écrit `sites.ini` par le même `conf.c` que webd et passe par `webd cert` pour
  les certificats (OpenSSL reste dans webd).

## 5. L'instance de WebStudio : `webd --dev`

`webd --dev DOSSIER [--port N]` : un site sur le dossier, le premier port libre à partir de N (8080), liste des
dossiers, `Cache-Control: no-store`.

* **Sortie** : `# listen <port>` d'abord, puis une ligne par requête, séparée par des tabulations : heure, méthode,
  chemin, code, octets, ms, remarque (`fichier absent`, `rechargement`).
* **Rechargement** : chaque page HTML reçoit, avant `</body>`, un script qui écoute `/__webstudio/reload` (événements
  serveur) ; une ligne `reload` sur l'entrée de webd (ou SIGUSR1) recharge les pages ouvertes. `quit`, ou l'entrée
  fermée (WebStudio parti), arrête l'instance.
* **Limite de Korin** : netd ne lie que des ports, pas des adresses ; l'instance « 127.0.0.1 » écoute aussi le réseau
  tant que netd ne sait pas lier une adresse ([POSIX.md](POSIX.md), « Réseau »).

## 6. Vérifié

* **Sous Linux** (14/11, la même source compilée par le GCC de l'hôte, `curl`, AddressSanitizer) : index et script de
  rechargement, 206, 301, 304, 404 (absent, fichier caché, `..` encodé), 405, connexion gardée, événements de
  rechargement ; hôtes virtuels, HTTPS auto-signé et par SNI, demande de certificat signée par une autorité d'essai
  puis importée (chaîne vérifiée par `curl --cacert`), site désactivé, 50 requêtes en parallèle ; aucune erreur
  d'AddressSanitizer.
* **Korin PC sous QEMU** (14/11, q35, NVMe d'essai, usb-net, telnet ; copie de `build/pc/sysroot`) : webd lancé par
  init2 depuis `services.txt`, auto-signé créé au démarrage ; depuis l'hôte (ports redirigés) : http 200, https 200,
  plage 206, 404 ; dans le shell : `status`, `check`, `cert list`, `cert self`, `cert csr` (clé en attente),
  `site add` relu par le service, `stop`, `--dev` ; Réglages découvre le volet (capture : Serveur web en bas de la
  liste, état du service, sites, liaisons, certificat), qui suit l'arrêt du service et un site ajouté dans le
  Terminal. **Pas essayé** : les clics du volet (dialogues Ajouter, Importer…), le ZBook, le Pi.
* **1.1, sous Linux** (01/12 : webd et `hello.fcgi` compilés par le GCC de l'hôte, AddressSanitizer, authd
  remplacé ; 38 requêtes `curl`) : fichier avec `?`, 405, préfixe sur un segment, `pass_files`, paramètres et
  `QUERY_STRING`, 5 000 lignes en flux (`chunked`), POST urlencodé et découpé, 413 (`max_body`), 30 000 octets avec
  `Expect`, 204, HEAD, 504 puis la requête suivante, deux requêtes sur une connexion, redirection vers la page de
  connexion (et 401 en JSON), jeton de page faux, mauvais mot de passe, `next` hors du site, session, page protégée,
  `whoami`, POST sans jeton (403), avec jeton (champ, en-tête, multipart), `Origin` d'un autre site (403),
  `REMOTE_USER` et `KORIN_HANDLER_ARGS`, logout, travailleurs tués puis relancés ; aucune erreur d'AddressSanitizer.
* **1.1, Korin PC sous QEMU** (01/12, image d'essai, usb-net, port 8080 redirigé, `curl` depuis l'hôte ; un mot de
  passe d'essai pour `user`) : avant tout, un essai de `fork` + `setuid (1000)` + `execve` d'un process en uid 0 qui a
  des threads (le socket garde son fd 0) ; puis webd lancé par init2, `hello.fcgi` lancé sous le compte `user`,
  paramètres, 3 000 lignes en flux, POST, 504 et le travailleur relancé, redirection, connexion refusée puis accordée
  par **authd** (`AUTH_WEB`, journal « connexion web »), page protégée (uid 1000, groupes admin), POST sans jeton
  (403) et avec, `KORIN_UID`, logout : 16 sur 16. Mesure (100 requêtes chacune, `curl` lancé à chaque fois, sous
  QEMU) : fichier 15,1 ms, FastCGI 14,6 ms par requête : le coût de FastCGI ne se voit pas à côté de celui de `curl`
  et du réseau de QEMU. Le volet de Réglages (capture sous QEMU) montre les gestionnaires du site ; `webd site add` garde
  les lignes `handler` et `max_body` (essai sur l'hôte). **Pas essayé** : les clics du groupe Gestionnaires (Ajouter,
  Retirer), https avec session (`Secure`), le modèle `/etc/web/login.html`, le Pi.
* **Publié** le 14/11 : paquets PC `webd` 1.0.0 et `pc` 2026.11.2 (seul Réglages y change : il est relié en hôte de
  dlopen et pèse 1,2 Mo au lieu de 263 Ko, la libc qu'il exporte aux volets).

## 7. Plus tard

* **Gestionnaires** PHP (`php` : `php-cgi` veut un socket qui écoute, étude BASE-DE-DONNEES §7.2) et .NET (`proxy` :
  ASP.NET Core, Kestrel derrière webd). Le genre `fastcgi` est fait (1.1, §2 bis) ; son premier exécutable réel est
  `baseweb`, le module web de Base (`/apps/base.app/web/baseweb`, src/apps/base/README.md).
* Le délai d'un gestionnaire quand le navigateur ferme la connexion (aujourd'hui : la requête va à son terme) ; le
  multiplexage FastCGI ; des sessions qui survivent au redémarrage (non : décision de l'étude, §8.1).
* **Let's Encrypt** (reporté par l'utilisateur le 14/11) (ACME, RFC 8555) : défi HTTP-01 servi par webd (`/.well-known/acme-challenge/`), renouvellement à
  30 jours de la fin, essais sur *staging* ; DNS-01 plus tard ([etude/PC-PILOTES.md](etude/PC-PILOTES.md)).
  Essais avec Pebble (le serveur ACME de test) en local, puis *staging* ; chez l'utilisateur : un domaine vers son IP
  publique et le port 80 de la box redirigé vers le PC.
* Redirection http → https par liaison ; compression ; HTTP/2.
* Le Pi : la même source ; la construction AArch64 (`tools/office/build.sh`) et Réglages en hôte de dlopen restent à
  faire et à essayer.
