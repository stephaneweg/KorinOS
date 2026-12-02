# Étude technique : la base de données (comme Access) et les modules de webd

Étude du 30/11/2026, pour la ligne **Base de données** de [BUREAUTIQUE.md](../BUREAUTIQUE.md) (« À venir », demandée le
19/11) et pour la demande du 30/11 : **exposer un formulaire ou un état** sur le serveur web de Korin
([WEB.md](../WEB.md)), à `site/Forms/<nom>` et `site/Reports/<nom>`, seulement ceux qui sont cochés « Exposer »,
avec **l'authentification de Korin** pour savoir qui peut les voir. C'est aussi le moment de donner à webd ses
**exécutables** (natif d'abord, C# et PHP plus tard) : le module de la base de données est le premier.

L'étude de design, avec les écrans, est [../DESIGN-BASE-DE-DONNEES.md](../DESIGN-BASE-DE-DONNEES.md). Le nom de l'app
y est une question (§12) ; l'utilisateur l'a nommée **Base** (`base.app`, le 30/11). **Rien n'est
validé** : les deux études attendent les réponses de l'utilisateur.

## 1. Ce qu'il faut construire, en une image

```
                         ┌──────────────── fichier compta.base.db (SQLite) ────────────────┐
                         │ tables, vues, index, déclencheurs de l'utilisateur                 │
                         │ korin_objects : requêtes, formulaires, états, mises en page (JSON) │
                         │ korin_fields  : types riches (monétaire, liste de choix, format)   │
                         │ korin_web     : « Exposer », qui peut voir, lecture ou écriture    │
                         └───────────────┬─────────────────────────────────┬──────────────────┘
                                         │ DBKit (db_*)                   │ DBKit (db_*) 
          ┌──────────────────────────────┴───────┐        ┌────────────────┴───────────────────────┐
          │ base.app (C++, UIKit)             │        │ baseweb (C++, programme FastCGI)    │
          │ concepteurs, feuille de données      │        │ lancé par webd, avec l'uid du compte   │
          │ libdbforms : rendu UIKit, PDF, impr. │        │ libdbforms : rendu HTML, PDF           │
          └──────────────────────────────────────┘        └────────────────┬───────────────────────┘
                                                                           │ FastCGI (socketpair)
                                     ┌─────────────────────────────────────┴───────────────────────┐
              navigateur ── https ── │ webd : sites, TLS, sessions (connexion Korin par authd),    │
                                     │ gestionnaires par préfixe : fastcgi, proxy (Kestrel), php   │
                                     └─────────────────────────────────────────────────────────────┘
```

Six pièces, chacune réutilisable ailleurs :

1. **DBKit** : le kit des bases (SQLite d'abord), déjà au plan ([FEUILLE-DE-ROUTE.md](../FEUILLE-DE-ROUTE.md), 8 bis).
2. **Les verrous de fichiers** dans vfs : sans eux, l'app et le serveur abîment la base (§3). C'est le préalable.
3. **Le format** : un fichier SQLite ordinaire, plus quelques tables `korin_*` (§4).
4. **`src/lib/dbforms`** : modèle et moteur des requêtes, formulaires et états, avec deux rendus, UIKit et HTML (§5, §6).
5. **Les gestionnaires de webd** : POST, cookies, sessions, connexion par authd, et un contrat d'exécutables (§7, §8).
6. **`baseweb`** : le premier exécutable, qui sert `/Forms/…` et `/Reports/…` (§9).

## 2. DBKit

### 2.1 Ce qui est déjà décidé

FEUILLE-DE-ROUTE 8 bis (29/10, mis à jour le 19/11) : un kit à part, **en C**, API commune à la JDBC / ODBC (préparer,
lier, parcourir des lignes typées, transactions), **un pilote par base** chargé selon le fournisseur ; **SQLite seul
d'abord**, puis SQL Server (TDS), MySQL / MariaDB, PostgreSQL ; connexions **nommées** (applet de Réglages, identifiants
dans le coffre, [KEYVAULT.md](../KEYVAULT.md)) ou **directes** ; TLS par OpenSSL. Le nom (DBKit ou DBKit) reste à
confirmer (question 1 de §13).

### 2.2 SQLite dans le kit

* **La source** : `src/extra/sqlite-3.50.4`, déjà compilée pour Python (`tools/python/build.sh`). Le kit la prend telle
  quelle, avec les options de Python plus : `SQLITE_ENABLE_FTS5`, `SQLITE_ENABLE_MATH_FUNCTIONS`,
  `SQLITE_THREADSAFE=1` (le module web sert plusieurs requêtes), `SQLITE_DEFAULT_FOREIGN_KEYS=1` (les clés étrangères
  sont **coupées** par défaut dans SQLite ; on les veut toujours, comme Access), `SQLITE_DQS=0` (les guillemets doubles
  sont des noms, jamais des chaînes), `SQLITE_ENABLE_COLUMN_METADATA` (d'où vient une colonne de requête : pour savoir si
  une feuille de données peut être modifiée), `SQLITE_OMIT_LOAD_EXTENSION`. JSON est dans le cœur depuis 3.38.
* **Où** (changé le 01/12, étape 1) : **une bibliothèque statique, `libdbkit.a`**, liée aux programmes POSIX
  (libposix), et pas un kit partagé (`.so`) avec un module privé comme prévu en 8 bis. Raison : les kits sont sans
  libc ; un kit partagé demanderait à SQLite son propre système de fichiers (AppKit), des messages `V_LOCK` directs
  (qui passeraient à côté de la règle de POSIX à la fermeture, tenue par libposix), un tas à lui (AppKit n'a pas de
  `free`), des verrous sur futex et un chargeur, comme GlKit. Sur libposix, le système de fichiers d'Unix de SQLite
  marche tel quel avec les verrous de l'étape 0. Coût : environ 1,5 Mo par programme (Base, baseweb, sqlite3).
  **Réversible** : les programmes n'incluent que `dbkit.h` (`db_*`), jamais `sqlite3.h` (sauf l'interpréteur
  `sqlite3`) ; pas de table `.abi` tant qu'il n'y a pas de kit partagé (ce serait une promesse d'ABI).
* **Réglages de plus** (étape 1) : `SQLITE_OMIT_WAL` et `SQLITE_MAX_MMAP_SIZE=0` : WAL et les fichiers projetés
  sont absents de la bibliothèque, pas seulement évités par `db_open` (§3.3).
* **Python** garde sa copie statique pour l'instant ; quand le kit existera, son module `_sqlite3` pourra passer par
  lui (pas nécessaire).

### 2.3 L'API (première version)

En C, préfixe `db_`, dans `src/lib/dbkit/dbkit.h` (fait le 01/12 pour SQLite ; les connexions nommées, `db_connect` et `db_dialect` viendront avec les autres pilotes). Une table `.abi`, qu'on ne ferait qu'allonger, seulement le jour d'un kit partagé (§2.2) :

| Groupe | Fonctions |
|---|---|
| Connexion | `db_open(chemin, drapeaux)`, `db_open_named(nom)`, `db_connect(url, drapeaux)`, `db_close`, `db_driver(c)` (« sqlite »…), `db_error(c)` (message), `db_errcode(c)` |
| Exécuter | `db_exec(c, sql)`, `db_prepare(c, sql)` -> instruction, `db_bind_null/int/real/text/blob(st, rang, …)`, `db_bind_name(st, ":nom")`, `db_step(st)` (ligne, fin, erreur), `db_reset`, `db_finalize`, `db_changes(c)`, `db_last_id(c)` |
| Colonnes | `db_cols(st)`, `db_col_name`, `db_col_type` (null, entier, réel, texte, blob), `db_col_int/real/text/blob/bytes`, `db_col_origin(st, i, &table, &colonne)` (pour une feuille de données modifiable), `db_col_decltype` |
| Transactions | `db_begin(c, mode)` (différée, immédiate), `db_commit`, `db_rollback`, `db_savepoint(c, nom)`, `db_release` |
| Schéma | `db_tables(c)`, `db_columns(c, table)`, `db_indexes`, `db_foreign_keys`, `db_views`, `db_triggers` : des curseurs comme une requête, mêmes colonnes pour tous les pilotes (à la `INFORMATION_SCHEMA`) |
| Divers | `db_interrupt(c)` (arrêter une requête longue, bouton « Arrêter »), `db_busy_timeout(c, ms)`, `db_backup(src, dst)` (copie à chaud : « Enregistrer une copie… »), `db_quote_ident`, `db_quote_text` |

Le texte est en UTF-8, les entiers en 64 bits. Le C++ de l'app et du module l'enveloppe dans une petite classe RAII
(dans `src/lib/dbforms`), pas dans le kit.

### 2.4 Ce qui ne vient pas tout de suite

Les autres pilotes, les connexions nommées et leur applet, les **tables liées** (une table d'une autre base, comme
Access) : étape 7 de §12. L'API ne change pas pour eux ; seules les différences de SQL (guillemets, `LIMIT` /
`TOP`, types) passent par une petite table de dialecte que le kit donne (`db_dialect(c)`).

### 2.5 Fait (01/12/2026)

* `src/lib/dbkit/dbkit.h` (l'API `db_*` du §2.3, en C), `dbkit.c` (le pilote SQLite), `test/dbtest.c` ;
  `tools/dbkit/build.sh` (WSL, PC par défaut) : `build/pc/dbkit/lib/libdbkit.a` (aussi dans le sysroot de libposix :
  `-ldbkit`), `bin/sqlite3` (le `shell.c` de SQLite, sans readline ni `system`), `bin/dbtest`. Rien n'est publié.
* **Une correction de libposix** que l'essai a trouvée : la taille d'un fichier ouvert (`fstat`, `lseek` depuis la
  fin) était celle du descripteur d'AppKit, qui ne voit pas les écritures d'**un autre process** ; libposix ne
  demandait la vraie taille à vfs que si le même process avait deux descripteurs sur le fichier. Deux process qui
  écrivaient la même base y voyaient une base « abîmée » (`SQLITE_CORRUPT`). Désormais la plus grande des deux
  tailles est toujours prise (`file.c`, `stat.c`).
* **Une règle pour les écritures** : `db_begin(c, DB_IMMEDIATE)` (dbkit.h). Sans elle, SQLite peut rendre `DB_BUSY`
  sans attendre (pour ne pas bloquer deux écrivains l'un par l'autre). Et même avec elle, SQLite n'a pas de file
  d'attente équitable : sous forte charge, un écrivain peut dépasser son délai pendant que les autres reprennent la
  base ; l'app réessaie (l'essai l'a vu une fois sur 1 200 transactions, sous QEMU).
* **Vérifié sous QEMU PC** (NVMe d'essai, programmes lancés par init2) : `dbtest` 17/17 sur `/tmp` (en mémoire,
  4 process × 300 transactions et un lecteur) et sur le volume système (FAT32, 3 × 150) : `integrity_check` = ok,
  chaque ligne là une fois ; l'API (tables `STRICT`, clé étrangère et `CHECK` appliquées, noms de contrainte dans le
  message, origine des colonnes, transactions et points de reprise, schéma, copie à chaud, lecture seule, pas de
  WAL) ; `sqlite3 base "…; SELECT x*2, sqlite_version()"` rend `42|3.50.4`. posixtest `file io lock fork proc`
  après la correction de la taille : 129 réussis, 0 échec. **Pas essayé** : le Pi ; un vfs sans `V_LOCK` (l'essai
  a seulement montré qu'il voit une incohérence entre process : celle de la taille) ; 100 000 lignes.

## 3. Le préalable : les verrous de fichiers

### 3.1 Le problème

`fcntl(F_SETLK, F_SETLKW, F_GETLK)`, `flock` et `lockf` ne font rien dans libposix (`src/lib/posix/fd.c` : « no lock
manager: nothing ever conflicts ») ; [POSIX.md](../POSIX.md) le dit (« pas de verrous »), et `tools/python/build.sh`
note que SQLite n'est donc sûr que **dans un seul process**. Or ici, **deux process au moins** ouvrent la même base :
l'app sur le bureau et `baseweb` (plusieurs fois s'il y a plusieurs travailleurs), et un formulaire web **écrit**.
Sans verrous, deux écritures en même temps abîment le fichier, et un lecteur peut lire une page à moitié écrite.

### 3.2 Trois solutions

| | Comment | Pour | Contre |
|---|---|---|---|
| **(a) Les verrous POSIX dans vfs** | une table des verrous d'octets dans vfs (par fichier ouvert : volume + chemin canonique, par pid) ; nouvelle opération `V_LOCK` ; libposix branche `F_SETLK`, `F_SETLKW`, `F_GETLK` (et `flock` dessus) ; vfs lâche les verrous d'un process à la fermeture et à sa mort (`pids.c` sait déjà quand un process meurt) | SQLite tel quel (son VFS unix ne demande que ça) ; sert à **tous** les ports (git, Python, CPython `sqlite3`, Mesa, Dovecot un jour…) ; suit « POSIX par nécessité » : c'est un port qui le demande | à écrire dans vfs, Pi et PC ; `F_SETLKW` demande une attente dans vfs (réponse différée, comme authd) ; les sémantiques POSIX (fermer *n'importe quel* descripteur du fichier lâche tous les verrous du process) à reproduire, car SQLite les contourne en les connaissant |
| (b) Un service qui possède chaque base | `sqld` ouvre les fichiers publiés ; app et module lui parlent par IPC | pas de verrou à écrire | toute requête traverse l'IPC (lent pour une feuille de données de 100 000 lignes) ; DBKit devient client-serveur pour SQLite ; un process de plus |
| (c) webd seul ouvre une base publiée | l'app passe par HTTP quand la base est publiée | rien à écrire dans vfs | l'app dépend du serveur ; inutilisable hors ligne ou serveur arrêté |

**Recommandation : (a).** C'est l'étape 0 (§12). La place est dans la partie C de vfs (`vfs.c`, `pids.c`), avec la
liste des verrous par fichier ; une opération `V_LOCK` (type, début, longueur, attente) et `V_GETLK`. Le banc d'essai
est le programme de test de SQLite pour les verrous (`sqlite3` en ligne de commande dans deux terminaux, `BEGIN
EXCLUSIVE`), puis un test dans `posixtest` (deux process, conflit, attente, mort du détenteur).

### 3.3 Le journal de SQLite

**Journal de retour (`journal_mode=DELETE`), pas WAL**, tant que `mmap` d'un **fichier** en `MAP_SHARED` n'est pas
prouvé cohérent entre process (le fichier `-shm` de WAL est partagé ainsi ; libposix ne partage aujourd'hui que la
mémoire `memfd` / `shm_open`). WAL serait mieux (lecteurs qui n'attendent pas l'écrivain) : à reprendre si un jour
vfs sait partager les pages d'un fichier (piste notée, pas demandée). `db_open` le fixe et `busy_timeout` à 5 s.

Sur FAT32 et exFAT (le Pi, `/media/sd1`), le fichier n'a pas de propriétaire : la publication dit sous quel compte
le module tourne (§8.3).

### 3.4 Fait (01/12/2026)

* **vfs** : `src/svc/vfs/locks.c`, opération `V_LOCK` (59, `src/inc/fs.inc`) : verrous d'octets par process et par
  chemin résolu ; lecture partagée, écriture exclusive ; attente différée (`F_SETLKW`, 20 s puis le client redemande),
  `E_DEADLK` si l'attente bouclerait ; libérés à la mort du process (`SVC_OP_END`) et à la fermeture d'un descripteur
  du fichier ; tables fixes (128 fichiers, 1024 plages, 64 attentes : AppKit n'a pas de `free`).
* **libposix** (`fd.c`) : `fcntl (F_GETLK, F_SETLK, F_SETLKW)`, `flock` (tout le fichier, au nom du process),
  `lockf` ; `close` rend les verrous du process sur le fichier ; un vfs plus ancien (`E_INVAL`) : tout accordé comme
  avant. [POSIX.md](../POSIX.md), « Verrous de fichiers ».
* **Vérifié** : la logique de `locks.c` seule sur l'hôte (faux vfs, AddressSanitizer : conflits, découpe des plages,
  attente puis réveil, fermeture, mort, interblocage, délai) ; **Korin PC sous QEMU** (q35, NVMe d'essai) :
  `posixtest lock` 14/14 (deux process, `F_GETLK`, `flock`, `F_SETLKW` réveillé par un `close`, mort du détenteur),
  et sans régression `posixtest fork file io proc ipc misc thread` (171 réussis ; le seul échec, `getrlimit
  (RLIMIT_NOFILE)` attendu à 1024, est antérieur). **Pas essayé** : le Pi (vfs construit pour AArch64, libposix du Pi
  pas reconstruite : sa sortie va dans `prebuilt/`), deux `sqlite3` en même temps (il n'y a pas encore de `sqlite3`
  pour Korin : étape 1). Aucun paquet publié (vfs est dans l'initrd du paquet `pc`).

## 4. Le fichier

### 4.1 Un fichier SQLite ordinaire

Une base de l'app Base **est** un fichier SQLite : `sqlite3`, DB Browser, Python, n'importe quel outil l'ouvrent et voient
les tables et les vues de l'utilisateur. Ce que SQLite ne sait pas garder (requêtes avec leur mise en page,
formulaires, états, types riches, publication) va dans quelques tables à nous, préfixées **`korin_`** et cachées par
l'app (`sqlite_` est réservé par SQLite). Comme Access, qui garde ses objets dans `MSysObjects`. Une base ouverte par un
autre outil reste juste ; si cet outil efface une colonne, le formulaire qui s'en servait le dit à l'ouverture
(« le champ Remise n'existe plus »), il ne casse pas.

Extension proposée : **`.base.db`** (double extension, comme `.diagram.svg` : l'association de fichiers la
reconnaît, et l'extension réelle reste `.db`). « Ouvrir avec Base » marche sur tout `.db`, `.sqlite`, `.sqlite3` :
les tables `korin_` y sont créées au premier objet enregistré (question 3 de §13).

### 4.2 Les tables `korin_`

```sql
CREATE TABLE korin_meta    (key TEXT PRIMARY KEY, value TEXT) STRICT;             -- format = 1, app, créée le…
CREATE TABLE korin_objects (id INTEGER PRIMARY KEY, kind TEXT NOT NULL,           -- query, form, report, macro
                            name TEXT NOT NULL, def TEXT NOT NULL,                -- JSON (§4.4)
                            created TEXT, modified TEXT, UNIQUE (kind, name)) STRICT;
CREATE TABLE korin_fields  (tbl TEXT, col TEXT, kind TEXT, props TEXT,            -- types riches (§4.3), JSON
                            PRIMARY KEY (tbl, col)) STRICT;
CREATE TABLE korin_web     (object_id INTEGER PRIMARY KEY REFERENCES korin_objects ON DELETE CASCADE,
                            exposed INTEGER NOT NULL DEFAULT 0, audience TEXT NOT NULL DEFAULT 'users',
                            principals TEXT, mode TEXT NOT NULL DEFAULT 'read') STRICT;  -- §10
```

`def` est du **JSON**, parce que SQLite le lit lui-même (`json_extract` : « quels formulaires utilisent la table
Clients ? » est une requête), et parce que le module web le lit avec le même code. Les noms d'objets suivent les
règles d'Access (lettres, chiffres, espaces, accents) ; l'URL les encode (§9.1).

### 4.3 Les types du concepteur de table

L'app crée des tables **`STRICT`** (SQLite 3.37 et plus) : un texte dans une colonne entière est refusé, comme dans
Access. Une base venue d'ailleurs, sans `STRICT`, s'ouvre et se modifie quand même. Les types d'Access, traduits :

| Type montré | Colonne SQLite | Contrainte ajoutée | `korin_fields` |
|---|---|---|---|
| NuméroAuto | `INTEGER PRIMARY KEY` | (alias du rowid) | |
| Texte court | `TEXT` | `CHECK (length(c) <= n)` | taille |
| Texte long | `TEXT` | | texte riche ou non |
| Nombre entier | `INTEGER` | | format |
| Nombre décimal | `REAL` | | décimales, format |
| **Monétaire** | `INTEGER` (centimes, ou 10⁻ᵈ) | | devise, décimales : jamais de flottant pour l'argent |
| Date, Date et heure, Heure | `TEXT` ISO 8601 | `CHECK (c IS date(c))` (ou `datetime`, `time`) | format d'affichage |
| Oui/Non | `INTEGER` | `CHECK (c IN (0, 1))` | case, bascule, « Oui/Non » |
| Liste de choix | `INTEGER` ou `TEXT` + `REFERENCES t(clé)` | clé étrangère | colonne affichée, tri |
| Liste de valeurs | `TEXT` | `CHECK (c IN ('a', 'b'))` | |
| Lien hypertexte | `TEXT` | | ouvre Jet |
| Pièce jointe, Image | `BLOB` | | type MIME, nom du fichier |
| Calculé | colonne générée `AS (expr) STORED` | | |

Les règles de validation (« > 0 », « Est Pas Null ») deviennent des `CHECK` ; le texte du message de validation
d'Access va dans `korin_fields` (SQLite ne garde pas de message : l'app traduit l'erreur `CHECK constraint failed:
<nom>` par ce texte, d'où des contraintes **nommées** `CONSTRAINT ck_<colonne>`).

### 4.4 Modifier une table

`ALTER TABLE` de SQLite sait ajouter, renommer et supprimer une colonne, et renommer une table. Changer un **type**,
une contrainte, une clé étrangère, ou l'ordre des colonnes demande **la reconstruction en douze étapes** (doc de
SQLite, « Making Other Kinds Of Table Schema Changes ») : `foreign_keys=OFF`, transaction, `CREATE TABLE nouvelle`,
`INSERT … SELECT` (avec `CAST`), `DROP`, `RENAME`, recréer index, déclencheurs et vues, `foreign_key_check`, valider,
`foreign_keys=ON`. Le concepteur de table enregistre donc par un **plan de modification** (diff entre l'ancien et le
nouveau schéma) que `src/lib/dbforms` exécute et que l'app montre avant de l'appliquer quand des données seraient
perdues (« 3 valeurs de Prix ne sont pas des nombres : elles deviendront vides »). Les vues et les définitions de
`korin_objects` qui nomment une colonne renommée sont mises à jour en même temps (pour les vues, SQLite le fait depuis
3.26 avec `legacy_alter_table=OFF`).

### 4.5 Les relations, éditées avec la table (concepteur à la LightSwitch)

L'utilisateur a choisi le 30/11 le concepteur de **LightSwitch** : la table et ses relations au même endroit
(étude de design, écran c). Ce que cela demande au modèle :

* **Une relation est une clé étrangère** de l'enfant (`Client INTEGER REFERENCES Clients(N°) ON DELETE …`), plus
  ses **noms de lien** dans `korin_fields` : du côté enfant, le nom du champ (`Client`) ; du côté parent, le nom de la
  **collection** (`Commandes`), qui **n'est pas une colonne** et n'existe que dans les métadonnées (la ligne
  « Commandes (collection) » du concepteur, les sous-formulaires proposés, `Me.Commandes` du BASIC plus tard).
* **Créer une relation** depuis le parent ou l'enfant ajoute la colonne à l'enfant : `ALTER TABLE Commandes ADD
  COLUMN Client INTEGER REFERENCES Clients(N°)` marche sans reconstruire tant que la valeur par défaut est `NULL`. Une
  relation **obligatoire** (« doit avoir un client ») sur une table qui a déjà des lignes demande soit de remplir la
  colonne d'abord, soit la reconstruction avec `NOT NULL` : le concepteur propose de choisir le parent des lignes
  existantes, ou laisse la relation facultative.
* **Changer le comportement à la suppression** (refuser = `RESTRICT`, supprimer les enfants = `CASCADE`, laisser sans
  parent = `SET NULL`) d'une relation qui existe déjà, ou sa cardinalité, demande la **reconstruction** de la table
  enfant (§4.4) : SQLite ne sait pas modifier une clé étrangère. Le plan est montré avant.
* **Un à zéro ou un** (LightSwitch « One to Zero or One ») : la clé étrangère est aussi `UNIQUE`.
* **Les phrases** du dialogue (« Une commande doit avoir un client… ») sont produites depuis les noms singulier et
  pluriel de chaque table (`korin_fields`, propriétés de la table : « Nom d'un enregistrement » : commande, client),
  devinés au premier enregistrement (Commandes → commande) et modifiables.

## 5. Requêtes et vues

L'utilisateur demande les deux. Ce n'est pas la même chose :

* **Une vue** est un objet SQL (`CREATE VIEW`) : n'importe quel outil la voit, une autre vue ou une requête peut s'en
  servir. Pas de paramètres, pas d'ordre garanti, pas d'action.
* **Une requête** est un objet de Base (`korin_objects`, `kind = query`) : son SQL, **la mise en page du
  concepteur** (tables posées, jointures dessinées), ses **paramètres** (`:Date début`, demandés à l'exécution ou
  donnés par un formulaire), et son genre : sélection, **analyse croisée**, et requêtes **action** (mise à jour,
  ajout, suppression, création de table), comme Access.

Une requête de sélection sans paramètre peut **aussi** être enregistrée comme vue (case « Enregistrer aussi comme vue
SQL » : elle devient visible des autres outils). Une vue créée ailleurs s'ouvre dans le concepteur si elle se lit
(§5.2), sinon en SQL.

### 5.1 Du concepteur au SQL

Le concepteur (tables, jointures tirées à la souris, grille de critères à la QBE) produit un arbre (`struct Query` :
sources, jointures, champs, critères par ligne « Ou », tri, regroupement, totaux) qui s'écrit en SQL. Les critères
s'écrivent à la manière d'Access (`> 100`, `Entre 1 Et 10`, `Comme "Dup*"`, `Est Null`, `[Date début]`) et se
traduisent (`BETWEEN`, `LIKE 'Dup%'`, paramètre `:"Date début"`). Les mots sont **en français et en anglais** (`Et`
et `And`), selon la langue de l'interface.

* **Analyse croisée** : SQLite n'a pas de `PIVOT`. Deux passes : chercher les valeurs d'en-tête de colonne
  (`SELECT DISTINCT`), puis écrire une colonne par valeur (`sum(CASE WHEN … THEN … END)`). Le SQL produit est
  montré tel quel en mode SQL.
* **Paramètres** : liaisons nommées de DBKit ; leur type est déclaré dans la requête (dialogue « Paramètres », comme
  Access), pour que « 01/12/2026 » devienne `2026-12-01`.

### 5.2 Du SQL au concepteur

SQLite n'expose pas son arbre d'analyse. Il faut un **petit analyseur** pour le sous-ensemble que le concepteur sait
montrer (un `SELECT` avec jointures internes et externes gauches, `WHERE`, `GROUP BY`, `HAVING`, `ORDER BY`, sans
sous-requête dans `FROM`) ; au-delà, la requête reste **en mode SQL** (comme une requête « SQL direct » d'Access), le
bouton Création est grisé avec la raison. L'analyseur valide d'abord par `db_prepare` (SQLite dit si le SQL est
juste), puis lit les jetons. Effort réel : c'est la partie la plus délicate du concepteur (étape 3).

### 5.3 Les résultats

Une grille virtuelle (`ui_grid`, manque 1 du §10 de l'étude de design) qui lit par pages : `LIMIT 200 OFFSET` est
trop lent sur une grande table ; on parcourt par **clé** (`WHERE rowid > :dernier ORDER BY rowid LIMIT 200`) quand la
source est une table, et on garde l'instruction ouverte pour une requête. Le nombre total (`count(*)`) se calcule à
part, sans bloquer l'affichage. **Modifiable** si chaque colonne vient d'une seule table qui a une clé
(`db_col_origin`) : alors une cellule modifiée devient `UPDATE t SET c = ? WHERE clé = ?`.

## 6. Formulaires et états : `src/lib/dbforms`

### 6.1 Un moteur, deux rendus

Comme `src/lib/diagram` pour Diagram et Folio : une bibliothèque C++ compilée dans l'app **et** dans `baseweb`.
Elle contient le modèle (formulaire, état, contrôles, sections, propriétés), la lecture et l'écriture du JSON, le
calcul des expressions (§6.4), la **mise en page des états** (§6.3), et deux rendus :

* **UIKit** : un formulaire est une `ui_view` qui porte de vrais widgets (champs, listes déroulantes, cases) placés
  par le moteur ; un état est dessiné page par page dans une `ui_view` (aperçu) et vers PrinterKit (`pdfprint.h`) ou
  le PDF (`pdfwrite.h` de Letters, à déplacer dans une bibliothèque commune, comme l'étude de Diagram le demande déjà).
* **HTML** : le même modèle écrit du HTML et du CSS (§9.2). Pas de JavaScript obligatoire : un formulaire marche
  avec un navigateur sans script ; un petit script ajouté améliore (listes de choix qui cherchent, navigation sans
  recharger).

**Les formulaires n'ont pas de position libre** (décision du 01/12, question 14 du design) : un formulaire est un
**arbre de conteneurs**, à la LightSwitch, chaque feuille un contrôle lié à une donnée :

* **pile** (`stack`, le `StackPanel` de WPF) : ses enfants l'un sous l'autre (lignes) ou côte à côte (colonnes) ;
* **grille** (`grid`) : des cellules en lignes et colonnes, ou la grille d'enregistrements (`GridView` : un
  sous-formulaire en feuille de données) ;
* plus tard, si le besoin vient : onglets, groupe repliable.

Le moteur calcule la mise en page (étiquettes mesurées, largeur disponible, comme une boîte flexible). Sur le bureau,
les contrôles d'UIKit sont placés par ce calcul ; en HTML, l'arbre devient des `<div>` en `flex` et `grid` : le même
formulaire s'adapte seul à toute largeur (fenêtre étroite, téléphone), sans ancrages ni règle spéciale. Le JSON d'un
formulaire est donc l'arbre (`{"stack":"rows","items":[…]}`), pas des coordonnées.

**Les états**, eux, gardent une mise en page en **points** (1/72 de pouce, comme les twips d'Access) dans leurs bandes :
une page imprimée se dessine au millimètre. L'écran les montre à 96 ppp fois l'échelle d'UIKit, le PDF en points, le web
en `px` CSS.

### 6.2 Les formulaires

* **Source** : une table, une requête, ou du SQL ; filtre et tri ; « autoriser ajout, modification, suppression ».
* **Sections** : en-tête, détail, pied ; **affichages** : formulaire simple, formulaires continus, feuille de
  données, et **formulaire double** (feuille en haut, fiche en bas : le plus utile au quotidien).
* **Contrôles** : étiquette, zone de texte (liée, calculée, ou libre), zone de liste déroulante et liste (avec leur
  source : table, requête, valeurs ; colonne liée, colonnes montrées), case à cocher, groupe d'options, bouton
  (action, §6.5), **sous-formulaire** (lié par champs père / fils), image, onglets, trait, rectangle, saut de page.
* **Propriétés** : celles qui servent, pas les 300 d'Access : nom, source du contrôle, format, valeur par défaut,
  règle et message de validation, visible, activé, verrouillé, ordre de tabulation, style (police, taille, gras,
  couleur parmi les couleurs du document), info-bulle, ancrage. Couleurs : jetons d'UIKit par défaut (le formulaire suit
  le thème), couleurs du document en option, comme Diagram.
* **Enregistrement** : un enregistrement modifié s'écrit quand on le quitte (comme Access), dans une transaction ;
  une erreur de contrainte revient avec le message de validation du champ (§4.3). Le web écrit de la même façon.

### 6.3 Les états

Bandes d'Access : en-tête et pied d'**état**, de **page**, de **groupe** (jusqu'à 10 niveaux, chacun avec son tri,
son intervalle : par lettre, par mois…), **détail**. Propriétés de bande : peut grandir, peut rétrécir, garder
ensemble, saut de page avant / après, répéter l'en-tête de groupe. Contrôles : ceux des formulaires sans les saisies,
plus le **cumul** (sur le groupe, sur tout), le numéro de page (`Page 3 sur 12`), et le sous-état.

La mise en page est faite **en deux passes** (comme Access, qui fait deux passes quand on demande `[Pages]`) : la
première mesure (hauteurs des bandes qui grandissent, texte coupé par les polices DejaVu) et compte les pages, la
seconde dessine. Les cumuls se calculent pendant la première. Le texte se mesure avec les mêmes métriques (FreeType)
pour l'écran, le PDF et l'impression ; le HTML laisse le navigateur couper, mais garde les sauts de page en CSS
(`break-before`) et donne le PDF exact en téléchargement (§9.2).

### 6.4 Les expressions

Access écrit `=[Prix]*[Quantité]`, `=Somme([Montant])`, `=VraiFaux([Payé];"Oui";"Non")`, `=Format([Date];"mmmm
aaaa")`. Pour ne pas écrire un interpréteur de plus, une expression est **traduite en SQL** et **calculée par
SQLite** : `[Prix]` devient un paramètre lié, `VraiFaux` devient `iif` (SQLite 3.32+), `Format` devient une fonction
SQL que DBKit ajoute (`korin_format`, comme `NzF`, `JourSem`, `DateAjout`…), les agrégats d'un état deviennent les
cumuls du moteur. Avantage : le même calcul, au même résultat, sur le bureau, à l'impression et sur le web. Une
expression qui ne se traduit pas est signalée dans le concepteur (souligné rouge, message), pas au moment de
l'afficher.

### 6.5 Les actions (et le code)

Access a les **macros** (actions à la suite) et **VBA**. Première version : des **actions déclaratives** sur les
boutons et quelques événements (ouvrir un formulaire ou un état, avec un filtre ; aller à un enregistrement ; nouveau,
enregistrer, supprimer ; exécuter une requête action ; imprimer ; exporter ; fermer ; message) : un tableau dans le
JSON, joué par le moteur, et **le même sur le web** pour celles qui ont un sens (pas « imprimer »).

Du **code** derrière les formulaires viendrait ensuite. Korin a déjà une VM BASIC (`src/lib/basic`, QBasic et
QBStudio) : un **BASIC des formulaires**, cousin de VBA (`Me![Total] = …`, `DoCmd.OpenForm`), serait l'équivalent
naturel ; mais sur le web, le code tournerait dans `baseweb` côté serveur. Question 6 de §13 ; pas dans les
premières étapes.

## 7. webd : ce qui manque pour servir des formulaires

webd 1.0 ([WEB.md](../WEB.md)) sert des **fichiers** : `GET`, `HEAD`, `OPTIONS`, les autres méthodes rendent 405
(`src/sys/webd/server.c`), pas de corps de requête, pas de chaîne de requête utilisée, pas de cookies. Il faut :

| Manque | Ce qu'on ajoute |
|---|---|
| Corps des requêtes | `POST` (et `PUT`, `DELETE`, `PATCH` passés aux gestionnaires) ; `Content-Length` et `Transfer-Encoding: chunked` ; taille maximale par site (`max_body`, 8 Mo par défaut, 413 au-delà) ; `Expect: 100-continue` |
| Chaîne de requête | séparée du chemin, passée aux gestionnaires (`QUERY_STRING`) ; les fichiers statiques l'ignorent comme avant |
| Cookies, sessions | §8 (dans webd lui-même, pour tous les gestionnaires) |
| Gestionnaires | une table par site : préfixe de chemin -> gestionnaire (§7.1) |
| Réponses en flux | un gestionnaire envoie l'en-tête puis le corps par morceaux (`chunked` en HTTP/1.1) : un état de 300 pages ne tient pas en mémoire |
| Délais | délai par gestionnaire (60 s par défaut ; 504 au-delà), la connexion du navigateur fermée arrête la requête |

### 7.1 Les gestionnaires, déclarés par site

Dans `/etc/web/sites.ini`, une ligne par gestionnaire, **préfixe** puis **genre** puis **cible** :

```ini
[site compta]
root    = /home/anne/sites/compta
bind    = https://*:443
handler = /           fastcgi  /apps/base.app/web/baseweb  db=/home/anne/documents/compta.base.db  user=anne
handler = /api        proxy    http://127.0.0.1:5080             ; plus tard : une app ASP.NET Core (Kestrel)
handler = *.php       php      /devtools/php/bin/php-cgi         ; plus tard
```

* **Choix du gestionnaire** : le préfixe le plus long qui correspond ; un motif d'extension (`*.php`) passe avant un
  préfixe ; sinon, les fichiers du site comme aujourd'hui. Un gestionnaire sur `/` laisse quand même passer les
  fichiers qui existent sous `root` (une feuille de style, un logo), sauf `pass_files = 0`.
* **Plusieurs bases sur un site** : un préfixe par base (`handler = /compta fastcgi … db=…compta…`, `handler =
  /stock fastcgi … db=…stock…`) ; les adresses deviennent `site/compta/Forms/Clients`. Une seule base : préfixe `/`,
  et `site/Forms/Clients` comme demandé.
* **Les chemins** sont absolus : webd tourne en uid 0, pour qui `HOME:` est le dossier du compte de la session
  (`src/svc/vfs/homes.c`), pas celui de l'auteur de la base. L'app écrit donc `/home/<nom>/…`, jamais `HOME:`.

### 7.2 Trois genres d'exécutables, un contrat

L'utilisateur veut « les exécutables : C#, PHP plus tard, natif ». Le contrat proposé est **FastCGI** pour le natif et
PHP, et le **mandataire HTTP** pour .NET :

| Genre | Pour | Comment |
|---|---|---|
| **`fastcgi`** | **natif** (C, C++ : `baseweb`), et tout programme qui parle FastCGI | webd lance le programme et lui parle FastCGI sur un `socketpair` **déjà connecté**, en fd 0. C'est une **variante de Korin** : la norme veut en fd 0 (`FCGI_LISTENSOCK_FILENO`) un socket **qui écoute**, sur lequel l'application fait `accept`, et libposix n'a ni `listen` ni `accept` sur `AF_UNIX` (seulement `socketpair`, [POSIX.md](../POSIX.md)). Une connexion par travailleur : autant de requêtes en même temps que de travailleurs (1 à 4, réglable, relancés s'ils meurent), sauf si `src/lib/fcgi` apprend le multiplexage (`FCGI_MPXS_CONNS`) |
| **`php`** (plus tard) | PHP | `php-cgi` et ses réglages (`SCRIPT_FILENAME` d'après `root`). **Préalable** : `php-cgi` ne passe en FastCGI que si `getpeername(0)` échoue avec `ENOTCONN` (un socket qui écoute, `main/fastcgi.c`) ; sur notre `socketpair` connecté, il ferait du CGI simple. Il faudra l'un de : `listen` et `accept` sur un `AF_UNIX` sans nom dans libposix (webd passe alors un vrai socket d'écoute, la norme exacte), un port TCP local quand netd saura lier `127.0.0.1`, ou une petite retouche de `fastcgi.c` |
| **`proxy`** (plus tard) | .NET (ASP.NET Core, Kestrel), et tout serveur HTTP local | webd relaie la requête en HTTP/1.1 vers `127.0.0.1:port` et ajoute `X-Forwarded-For`, `X-Forwarded-Proto`, et l'utilisateur connecté (§8.2) ; ASP.NET Core le lit par `UseForwardedHeaders` et un petit gestionnaire d'authentification fourni avec le paquet .NET de Korin |

**Pourquoi FastCGI et pas un module `.so` chargé dans webd** (comme les volets de Réglages) :

* **Isolation** : un module qui plante tue webd, tous les sites avec ; un travailleur qui plante est relancé. Le
  projet ne se défend pas contre un attaquant, mais il veut résister aux bugs (décision du 29/10).
* **Les droits** : le travailleur tourne **avec l'uid du compte qui a publié** (§8.3), pas en uid 0 : les règles
  d'accès de vfs s'appliquent à ce qu'il lit et écrit. Un module dans webd aurait les droits de root.
* **Un seul contrat pour les trois langages** : FastCGI pour le natif et PHP (avec le préalable de PHP ci-dessus), et
  un programme C# peut le parler aussi s'il ne veut pas Kestrel. Le « natif » n'est pas un cas à part. Le jour où
  libposix saura `listen` / `accept` sur `AF_UNIX`, webd passera aux travailleurs un socket d'écoute et tout parlera
  la norme exacte ; `src/lib/fcgi` accepte les deux dès le départ (connecté ou en écoute, selon `getpeername(0)`).
* **Ce qu'il faut est là** : `socketpair (AF_UNIX, SOCK_STREAM)` et `posix_spawn` sont dans libposix et vérifiés
  (`posixtest`, ipc) ; pas besoin de socket `AF_UNIX` nommé (absent) ni de port TCP local (netd lie tout le réseau).
* Le coût : une copie des octets par socket, et un process par travailleur gardé en vie (pas un par requête, comme
  CGI). Mesurer (étape 5) ; on vise moins de 2 ms ajoutées par requête sur le PC, puis sur le Pi quand il viendra.

**Une bibliothèque pour écrire un exécutable natif** : `src/lib/fcgi` (C, quelques centaines de lignes : lire les
enregistrements, les paramètres, le corps, écrire la réponse en flux), livrée avec le GCC de l'OS pour que n'importe
quel programme C puisse devenir une page de site. `baseweb` en est le premier client.

### 7.3 Les paramètres passés

Les paramètres CGI habituels (`REQUEST_METHOD`, `SCRIPT_NAME` = le préfixe, `PATH_INFO` = la suite,
`QUERY_STRING`, `CONTENT_TYPE`, `CONTENT_LENGTH`, `HTTP_*`, `REMOTE_ADDR`, `SERVER_NAME`, `SERVER_PORT`, `HTTPS`),
plus ceux de Korin :

* `REMOTE_USER` : le nom du compte connecté (absent : visiteur anonyme) ;
* `KORIN_UID`, `KORIN_GROUPS` (« admin,compta ») ;
* `KORIN_CSRF` : le jeton anti-falsification de la session (§8.2) ;
* `KORIN_LOGIN_URL` (`/_korin/login`) et `KORIN_HANDLER_ARGS` (`db=… user=…`, le reste de la ligne `handler`).

## 8. La connexion : l'authentification de Korin dans webd

La connexion est faite **par webd**, pas par le module : PHP et C# en auront besoin aussi, et le mot de passe ne
doit passer que par un seul programme.

### 8.1 Le chemin

1. Une page protégée sans session : `baseweb` répond **401** avec un en-tête `X-Korin-Login: required` ; webd
   transforme la réponse en **redirection** vers `/_korin/login?next=/Forms/Clients` (pour un navigateur) ou garde le
   401 (pour un client `Accept: application/json`).
2. `/_korin/login` est servi par webd : une page de connexion simple, aux couleurs de Korin, dans la langue du
   navigateur (`Accept-Language`), sans script. Son modèle est un fichier (`/etc/web/login.html`) que l'utilisateur
   peut changer.
3. `POST /_korin/login` (nom, mot de passe, jeton anti-falsification de la page) : webd demande à **authd**.
4. Accepté : webd crée une **session** (256 bits tirés de `getrandom`), la garde **en mémoire** (nom, uid, groupes,
   heure de création, dernière activité, jeton CSRF), et pose le cookie `korin_session` (`HttpOnly`, `Secure` en
   https, `SameSite=Lax`, `Path=/`), puis redirige vers `next` (un chemin du même site seulement).
5. `/_korin/logout` (POST) efface la session ; `/_korin/whoami` rend le compte en JSON (pour les pages).

Sessions : 30 minutes sans activité, 12 heures au plus, perdues au redémarrage de webd (on se reconnecte ; pas de
fichier de sessions à protéger). Une session vaut pour **un site** (le cookie est posé sur son hôte) ; deux sites sur
le même hôte et des ports différents la partagent : c'est voulu.

### 8.2 Ce qu'il faut à authd

`AUTH_VERIFY` existe et vérifie un nom et un mot de passe pour l'uid 0 (l'écran de connexion, telnetd, ftpd), **mais**
il ouvre aussi le **coffre** du compte (`KV_UNLOCK`, `src/svc/authd/authd.c`) : une connexion web n'a pas à ouvrir le
coffre de l'utilisateur sur la machine. Et son compteur d'échecs est **par compte et par appelant** : tous les
navigateurs, vus par authd, sont un seul appelant (webd), et cinq essais faux d'un inconnu bloqueraient le compte pour
tout le web. Proposition : une opération **`AUTH_WEB`** (uid 0 seulement) :

* données : nom, 0, mot de passe, 0, adresse du client (texte) ;
* rend 0 et `a` = uid, `b` = 1 s'il peut s'élever, et les groupes du compte (lus dans `users.ini`) ;
* **n'ouvre pas** le coffre ;
* compteur d'échecs **par compte et par adresse du client** (l'adresse est dite par webd, qui la connaît) ;
* journalisé comme les autres (« connexion web, accordée, 192.168.1.20 »).

Les groupes servent à l'autorisation (§10) ; `users.ini` les a déjà (`groups = admin`).

### 8.3 Avec quel compte le travailleur tourne

La ligne `handler` dit `user=<nom>` : par défaut le compte qui a publié la base, ou **un autre compte du système**
choisi dans les options de partage (réponse du 30/11, question 10), par exemple un compte de service `web`. webd lance le travailleur puis le fait passer
à cet uid. Aujourd'hui **`SYS_SETUID` n'est permis qu'à authd et à login** (MULTI-UTILISATEUR §2) ; il faut l'ouvrir à
webd (comme init2 lance les services), ou que webd demande le lancement à authd. Proposition : un drapeau de
`posix_spawn` propre à Korin (`POSIX_SPAWN_KORIN_UID`), permis à un process en uid 0 seulement ; webd est en uid 0. Le
travailleur ne peut donc lire que ce que ce compte peut lire (règles de vfs, `access = enforce` depuis le 28/11).

**Ce compte doit pouvoir ouvrir la base**, en lecture **et** en écriture, et son **dossier** aussi : SQLite crée
son journal (`compta.base.db-journal`) à côté du fichier. Or les règles de vfs (`src/svc/vfs/access.c`, `access =
enforce` depuis le 28/11) ne donnent à un compte que son dossier personnel, `/home/public`, `/tmp`, les montages ; le
dossier d'un autre compte lui est fermé, et il n'existe pas de règle par chemin à accorder. Et l'on ne peut pas passer
le descripteur ouvert au travailleur (`SCM_RIGHTS` ne porte pas de fichier, [POSIX.md](../POSIX.md)). Donc :

* le compte du publieur, base dans son dossier : rien à faire ;
* un autre compte : la base doit être dans **`PUBLIC:/documents/base`** (`/home/public`, ouvert à tous les comptes),
  ou bien il faut **une règle d'accès accordée** : un fichier `/etc/access.ini` (nouveau, écrit en uid 0) que vfs lit,
  « ce fichier, ce compte, lecture et écriture » (fait le 02/12 : `grant = <compte> rw <base>`, le fichier seul et ses
  fichiers de travail de SQLite, pas le dossier ; écrit par `sudo access grant`, MULTI-UTILISATEUR.md §2.3). Le dialogue Publier vérifie l'accès (il essaie, au nom du compte
  choisi, d'ouvrir le dossier par authd), propose de déplacer la base dans `PUBLIC:/documents/base` ou d'accorder la
  règle ; choisir un autre compte que le sien demande l'**élévation** ;
* webd lui-même (uid 0) n'ouvre jamais la base : seul le travailleur le fait.

Un visiteur connecté sous un **autre** compte ne change pas l'uid du travailleur : c'est le publieur qui décide qui
voit quoi (§10), comme le propriétaire d'une base Access partagée.

### 8.4 http ou https

**La connexion marche aussi en http** (réponse de l'utilisateur du 30/11, question 8) : sur une liaison `http` qui
n'est pas `localhost`, la page de connexion s'affiche avec un avertissement (« Cette page n'est pas chiffrée : le mot
de passe passe en clair sur le réseau ») et le lien https du site s'il en a un. Le cookie de session n'a l'attribut
`Secure` qu'en https. Le visiteur **anonyme** (objet ouvert à tous) marche en http comme en https.

### 8.5 Contre les formulaires piégés

Toute requête qui modifie (`POST`, `PUT`, `DELETE`) d'une page servie avec session porte le jeton `KORIN_CSRF` (champ
caché que `baseweb` met dans chaque formulaire) ; webd vérifie le jeton **avant** de passer la requête au
gestionnaire (403 sinon), et vérifie aussi `Origin` quand il est présent. Les gestionnaires n'ont rien à faire de plus.

## 9. `baseweb` : le module de la base de données

### 9.1 Les adresses

| Adresse | Réponse |
|---|---|
| `/Forms/` et `/Reports/` | la liste des objets **exposés** que ce visiteur peut voir (§10) ; vide : 404 |
| `/Forms/<nom>` | le formulaire, au premier enregistrement ; `?id=42` un enregistrement, `?new` un nouveau, `?filter=…` un filtre d'Access (`[Ville]='Liège'`), `?page=3` en continu |
| `POST /Forms/<nom>` | enregistrer (ajout, modification), supprimer (`action=delete`) ; renvoie le formulaire, avec l'erreur de validation s'il y en a une |
| `/Forms/<nom>/lookup/<contrôle>?q=Dup` | les choix d'une liste déroulante (JSON), pour le script de recherche |
| `/Reports/<nom>` | l'état en HTML ; paramètres de la requête source dans la chaîne (`?Date+début=2026-01-01`), sinon un petit formulaire les demande |
| `/Reports/<nom>.pdf` | le même état en PDF, mis en page par le moteur (§6.3) |
| `/Reports/<nom>.csv` | ses lignes de détail (si permis : option de l'objet) |

`<nom>` est le nom de l'objet, encodé (`/Forms/Fiche%20client`). Les majuscules comptent comme dans Access (pas du
tout : `fiche client` trouve `Fiche client`). **Seuls les objets cochés « Exposer »** répondent ; les autres, et ceux
que le visiteur ne peut pas voir, rendent **404** (pas 403 : on ne dit pas qu'ils existent), sauf si le visiteur n'est
pas connecté et qu'une connexion suffirait (redirection vers la connexion, §8.1).

### 9.2 Le rendu web

* **HTML écrit par le serveur**, une feuille de style commune (`/_korin/base.css`, servie par le module) aux
  couleurs de Korin (Givre ou Onyx Noir selon `prefers-color-scheme`), un script facultatif (`base.js` : liste qui
  cherche, raccourcis, avertissement « modifications non enregistrées »).
* **Formulaire** : un `<form method="post">` par enregistrement, les contrôles à leurs positions (grille CSS d'après
  la mise en page en points), barre de navigation d'enregistrements (premier, précédent, n° / total, suivant,
  dernier, nouveau) ; sous-formulaires en tableau ; formulaires continus en tableau paginé.
* **État** : du HTML qui suit les bandes, `@media print` avec les sauts de page, et un bouton « PDF » vers
  `<nom>.pdf` pour la mise en page exacte.
* **Lecture seule** (`mode = read`) : mêmes formulaires, champs non modifiables, pas de boutons d'écriture ; le
  module refuse aussi les `POST` (on ne compte pas sur le HTML).

### 9.3 Concurrence et cache

Chaque travailleur ouvre la base une fois (une connexion DBKit par thread s'il en a plusieurs) et relit `korin_objects`
quand `PRAGMA data_version` change (l'app a modifié un formulaire). Les écritures web prennent une transaction
`IMMEDIATE` ; si l'app tient la base (concepteur de table en cours), le travailleur attend 5 s puis rend 503 « base
occupée, réessayez ». L'app, de son côté, recharge un formulaire ouvert quand `data_version` change (modifications
faites depuis le web).

## 10. Exposer, et qui peut voir

Dans l'app, chaque formulaire et chaque état a un panneau **« Publier sur le web »** (écran **j** de l'étude de
design) qui écrit `korin_web` :

| Réglage | Valeurs |
|---|---|
| **Exposer** | oui, non (non par défaut) |
| **Qui** (`audience`) | **tout visiteur** (`anonymous`, avertissement), **tout compte Korin** de cette machine (`accounts`), **des groupes**, **des comptes** (`principals` : liste) ; **demandé au moment de cocher « Exposer »**, avec par défaut **le compte actuel** seulement (`audience = 'users'`, `principals` = le publieur ; réponses du 30/11 et du 01/12) |
| **Mode** (formulaires) | lecture, ajout seulement (un formulaire de contact, d'inscription), modification, modification et suppression |
| Export | le PDF de l'état (oui par défaut), le CSV (non par défaut) |

Et une fois par base, **« Publier cette base… »** : choisir le site (ou en créer un), le préfixe, le compte du
travailleur (le sien) ; l'app écrit la ligne `handler` par `webd site handler add` **avec élévation** (`ui_elevate` :
`/etc/web` est au système), puis montre les adresses (« https://korin.local/Forms/Clients ») avec un bouton « Ouvrir
dans Jet ». Cocher ou décocher « Exposer » ensuite ne demande **rien** : c'est dans le fichier de la base.

Contrôles faits par `baseweb` à chaque requête : l'objet existe, est exposé, le visiteur est dans l'audience, le
mode permet la méthode. Les objets **sous** un formulaire exposé (sous-formulaire, liste de choix, requête source)
sont lus avec lui, sans être exposés eux-mêmes. Un bouton d'action qui ouvre un **autre** formulaire ne marche sur le
web que si celui-là est exposé aussi (le concepteur le signale).

## 11. Construire et livrer

* **DBKit** : `src/lib/dbkit` (C), bibliothèque statique `libdbkit.a` avec SQLite dedans (§2.2), `tools/dbkit/build.sh`
  (dans WSL ; PC d'abord) ; `dbkit.h` et `libdbkit.a` dans le sysroot de libposix, puis dans le GCC de l'OS.
* **`src/lib/dbforms`**, **`src/lib/fcgi`** : bibliothèques, compilées dans leurs clients.
* **Base** : `src/apps/base` (C++, UIKit), comme Letters et Sheet (`tools/office/build.sh`, `pibuild app`).
* **`baseweb`** : dans le même dossier (`src/apps/base/web`), installé dans `/apps/base.app/web/`, par le même
  paquet **base** (qui demande `webd` seulement pour publier : `needs` optionnel, la publication est grisée sans
  webd).
* **webd 1.1** : POST, sessions, `/_korin/*`, gestionnaires `fastcgi` ; paquet `webd` (version augmentée) ; volet de
  Réglages : une section **Gestionnaires** par site (liste, ajouter, retirer, état des travailleurs, journal).
* **authd** : `AUTH_WEB` ; paquet `pc` (et Pi). **vfs** et **libposix** : les verrous ; noyau du PC pour le drapeau de
  `posix_spawn`.
* Versions des paquets augmentées à chaque changement (`tools/pkg/versions.ini`, `mkrepo.py --bump`).

## 12. Étapes proposées

| Étape | Contenu | Effort |
|---|---|---|
| 0 | **Verrous** dans vfs et libposix (`V_LOCK`, `F_SETLK`, `F_SETLKW`, `F_GETLK`, `flock`), essais `posixtest` et deux `sqlite3` ; `pdfwrite.h` en bibliothèque commune. **Verrous faits le 01/12** (§3.4) ; reste l'essai à deux `sqlite3` (avec l'étape 1) et `pdfwrite.h` | M |
| 1 | **DBKit** avec le pilote SQLite ; `sqlite3` en ligne de commande dans `/devtools` (pour les essais et les utilisateurs) ; banc d'essai (schéma, types, 100 000 lignes, temps sur le PC). **Fait le 01/12** (§2.5), sauf le banc de 100 000 lignes et la place dans `/devtools` | M |
| 2 | **Base, les tables** : accueil, volet de navigation, concepteur de table (types, clés, index, validation, plan de modification), feuille de données (grille virtuelle modifiable, tri, filtre), relations, import et export CSV et XLSX. **Faite le 01/12** (`src/apps/base`, README) : avec les listes de choix, les index, le filtre et l'import XLSX ; la grille reste dans l'app, pas encore dans UIKit | L |
| 3 | **Requêtes et vues** : concepteur (tables, jointures tirées, grille), SQL, paramètres, totaux, analyse croisée, requêtes action, vues ; l'analyseur du SQL vers le concepteur. **Faite le 01/12** (`query.h`, `qdesigner.h`) : grille d'Access (tables, jointures tirées ou venues des clés étrangères, critères d'Access en français et en anglais, Ou, tri, totaux, expressions `Nom : [a]*2`), variante simple à la LightSwitch (une table, filtre, tri, paramètres ; « Passer à la grille »), SQL écrit à la main (paramètres `:nom` de SQLite, types des colonnes venus de leurs champs), paramètres `[Du]` demandés et vérifiés, mise à jour et suppression (le nombre de lignes annoncé d'abord), « Enregistrer comme vue » ; reste l'analyse croisée et l'analyseur du SQL vers la grille | L |
| 4 | **Formulaires** (`src/lib/dbforms`, rendu UIKit) : concepteur, propriétés, sous-formulaires, listes de choix, actions ; formulaire double ; assistant « Formulaire rapide ». **Première partie faite le 01/12** : `src/lib/dbforms/dbforms.h` (en-tête seul, sans UIKit ni DBKit : l'arbre, son JSON, la mise en page) ; dans l'app, le formulaire en service (`form.h` : widgets placés par la mise en page, navigation, enregistrement en quittant l'enregistrement dans une transaction, bandeau rouge du message du champ, Échap, listes déroulantes des liens et des listes de choix, sous-formulaires en grilles filtrées sur le parent, formulaire double, feuille de données) et le concepteur en arbre (`fdesigner.h` : données, arbre à pastilles, aperçu à l'échelle et « Téléphone », propriétés, boutons et leurs actions) ; « Formulaire rapide », modèles Fiche, Grille modifiable, Liste et détails. **Finie le 01/12** : contrôles calculés (§6.4 : l'expression d'Access traduite en SQL par `dbforms.h`, `[Champ]` en paramètre lié, fonctions françaises et anglaises, `Somme([Table].[Champ])` sur les lignes d'un sous-formulaire, `Format`, calcul refait pendant la saisie, erreur signalée en rouge dans le concepteur), formulaire sur une requête de sélection (en lecture, paramètres demandés à l'ouverture), ordre de tabulation (l'arbre, ou un rang), jusqu'à trois actions par bouton, le texte des liens dans les feuilles de données (menu des enregistrements liés) | L |
| 5 | **webd 1.1** : POST, chaîne de requête, réponses en flux, sessions, `/_korin/login` avec `AUTH_WEB`, CSRF, gestionnaire `fastcgi` (travailleurs, uid du publieur), `src/lib/fcgi`, volet Gestionnaires ; un exemple natif (`hello.fcgi`) ; mesure. **Faite le 01/12** (webd 1.1,
[WEB.md](../WEB.md) §2 bis, §2 ter, §6) : le corps et la chaîne de requête, les gestionnaires `fastcgi` (travailleurs
lancés par `fork`, `setuid` au compte `user=`, `execve` : le drapeau de `posix_spawn` proposé au §8.3 n'a pas servi,
`setuid` est permis à l'uid 0), sessions et `/_korin/login`, `AUTH_WEB` dans authd, jeton CSRF, `src/lib/fcgi` et
`hello.fcgi` (`/devtools/fcgi`, `/devtools/bin`), le groupe Gestionnaires du volet ; essayé sur l'hôte (38) et sous
QEMU PC (16) ; mesure : pas de différence visible avec un fichier (15 ms par requête avec `curl`, sous QEMU) | M |
| 6 | **`baseweb`** et la publication : rendu HTML des formulaires, `korin_web`, panneau Publier, `webd site handler`, listes `/Forms/` et `/Reports/` | M |
|   | **Faite le 02/12** (src/apps/base/README.md) : `web/baseweb.cpp` (FastCGI, compte du publieur), `web.h` (`korin_web`, `can_see`, `mode_allows`), le rendu web des états (HTML en pages, PDF, CSV : venu de l'étape 7) avec une mesure tirée de DejaVu (`ttfmetrics.h`), les dialogues Publier sur le web (objet) et Publier cette base (`webd site handler`, élevée) ; essayé sur l'hôte (45) et sous QEMU PC (12, la base modifiée relue dans le fichier). Le 02/12 ensuite : `/lookup` (JSON) et `base.js` (liste qui cherche, avertissement, raccourcis), feuille de données en pages et formulaire double, sous-formulaire modifiable sur le web, CSV sans formules ; l'app relit un formulaire ou une feuille quand le web a écrit (`data_version`, §9.3). Puis la règle `/etc/access.ini` (un autre compte que le publieur : `/sbin/access`, lue par vfs ; Publier cette base l'écrit, élevée ; essayé sous QEMU PC). Pas fait : `?filter=` (refusé : du SQL libre) | |
| 7 | **États** : concepteur à bandes, mise en page en deux passes, aperçu, impression, PDF ; le rendu web des états (HTML, PDF, CSV) | L |
|   | **Faite le 01/12** (avant l'étape 6, à la demande de l'utilisateur) : `src/lib/dbforms/dbreports.h` (modèle, JSON, mise en page en deux passes, sans UIKit ni DBKit), les agrégats par groupe (un crochet du traducteur), `reportrun.h`, l'aperçu, le PDF (l'écrivain de Letters, inclus par son chemin comme Diagram et Folio : `pdfwrite.h` n'est pas déplacé), l'impression, le concepteur à bandes, État rapide ; essayé sur l'hôte et sous QEMU PC (src/apps/base/README.md). **Le rendu web des états passe à l'étape 6** avec `baseweb` (les pages sont prêtes ; il lui faut une mesure des textes sans UIKit). Pas faits : intervalles de groupe, sous-états, images | |
| 8 | Après : gestionnaires `php` et `proxy` (.NET), tables liées et autres pilotes de DBKit (SQL Server, MySQL, PostgreSQL), le Pi et son mode poche, le BASIC des formulaires (décidé pour plus tard), WAL (si vfs partage les pages d'un fichier) | L |

S : moins d'un jour, M : quelques jours, L : une à deux semaines. Les étapes 5 et 6 peuvent passer avant 7 : un
formulaire exposé est utile avant les états.

## 13. Questions à l'utilisateur (technique)

L'étude de design a les questions d'interface ; celles-ci décident l'architecture.

1. **Le nom du kit** : **DBKit** (décidé le 29/10) ou DBKit ? *Recommandation : DBKit*, déjà dans la feuille de
   route et les notes.
2. **Les verrous** (§3) : (a) dans vfs, (b) un service qui possède les bases, (c) webd seul ? *Recommandation : (a)*,
   en étape 0, utile à tous les ports.
3. **Le fichier** (§4.1) : `.base.db`, ouvrable par tout outil SQLite, avec les tables `korin_` ? Et « Ouvrir avec
   Base » sur tout `.db` ajoute-t-il ses tables sans demander ? *Recommandation : oui, et il demande seulement au
   premier enregistrement d'un objet (« Base va ajouter 4 tables korin_ à ce fichier »).*
4. **Tables `STRICT`** pour les tables créées par Base (§4.3) ? *Recommandation : oui.*
5. **Les expressions calculées par SQLite** (§6.4), avec les noms de fonctions d'Access en français et en anglais ?
   *Recommandation : oui.*
6. **Du code derrière les formulaires** (§6.5) : des actions seulement, ou plus tard un BASIC des formulaires sur la VM
   de `src/lib/basic` ? *Recommandation : des actions d'abord ; le BASIC seulement si les actions ne suffisent pas.*
7. **Le contrat des exécutables** (§7.2) : un seul contrat FastCGI (natif d'abord, sur un `socketpair` connecté ; PHP
   ensuite, avec son préalable : un socket d'écoute), mandataire HTTP pour .NET, plutôt qu'un module `.so` dans webd ?
   *Recommandation : oui* (isolation, uid du publieur, un contrat pour tous) ; le préalable de PHP se règle quand PHP
   viendra.
8. **La connexion en http** (§8.4) : refusée hors `localhost` ? *Recommandation : oui* ; https auto-signé existe déjà
   dans webd.
9. **`AUTH_WEB`** dans authd (§8.2), qui n'ouvre pas le coffre et compte les échecs par adresse ? *Recommandation :
   oui.*
10. **Le compte du travailleur** (§8.3) : celui du publieur, par un drapeau de `posix_spawn` permis à l'uid 0 ?
    *Recommandation : oui.*
11. **Adresses** (§7.1, §9.1) : `site/Forms/<nom>` pour une base seule sur le site, `site/<préfixe>/Forms/<nom>` pour
    plusieurs ; objets non visibles en 404 ? *Recommandation : oui aux deux.*
12. **Import d'Access** (`.mdb`, `.accdb`) : utile (des bases à reprendre) ? Les tables et données peuvent se lire
    (mdbtools, LGPL), pas les formulaires ni les états. *Recommandation : seulement si l'utilisateur a des bases Access
    à reprendre ; pas dans les étapes.*

## 13 bis. Réponses de l'utilisateur (30/11)

1. **DBKit** (pas SqlKit), préfixe `db_` (une bibliothèque statique d'abord, `src/lib/dbkit` : §2.2).
2. **Les verrous dans vfs** (a), en étape 0.
3. **Oui** : Base demande au premier objet enregistré dans un `.db` venu d'ailleurs.
4. **Tables `STRICT` : oui** (confirmé le 01/12).
5. **Expressions calculées par SQLite : oui.**
6. **Le BASIC des formulaires plus tard** (actions d'abord).
7. **Le contrat des exécutables : oui** (FastCGI pour le natif puis PHP, mandataire pour .NET).
8. **Non : la connexion marche aussi en http**, avec un avertissement (§8.4 réécrit).
9. **`AUTH_WEB` : oui.**
10. **Le compte du travailleur** : celui du publieur, **ou un autre compte du système** choisi dans les options de
    partage ; ce compte doit pouvoir ouvrir la base et son dossier (§8.3 : `PUBLIC:/documents/base`, ou une règle
    d'accès accordée par `/etc/access.ini`, avec élévation).
11. **Adresses et 404 : oui.**
12. **Pas d'import d'Access.**

Et, pour l'app : nom **Base** (`base.app`, `documents/base`), **le PC d'abord** (le Pi plus tard), formulaires et
états **stockés dans le fichier** (`korin_objects`, §4.2), concepteur de table **à la LightSwitch** (§4.5).

## 14. Les risques

* **Les verrous** sont un changement de vfs, qui sert tout le système : à faire avec soin (attente sans bloquer vfs,
  verrous lâchés à la mort du process), et à essayer sur le Pi et le PC.
* **L'analyseur SQL vers concepteur** (§5.2) peut grossir : on borne ce qu'il lit, et le mode SQL reste toujours
  possible.
* **La mise en page des états** (§6.3) est un vrai moteur de mise en page ; on vise la fidélité entre l'aperçu, le PDF
  et l'impression, pas avec Access.
* **Les performances** : feuille de données de 100 000 lignes, état de 50 pages ; mesurer dès l'étape 1 sur le PC (le
  Pi viendra plus tard, décision du 30/11).
* **webd s'ouvre au code** : une erreur dans le contrôle des droits de `baseweb` publie une base. Les contrôles sont
  dans un seul endroit (une fonction `can_see(objet, visiteur, méthode)`), avec ses essais (tableau des cas : anonyme,
  compte, groupe, mode, objet non exposé, sous-formulaire).
* **PHP et FastCGI** : `php-cgi` veut un socket d'écoute en fd 0 (§7.2) ; sans `listen` / `accept` sur `AF_UNIX` dans
  libposix (ou un port local, ou une retouche de PHP), le gestionnaire `php` ne marchera pas tel quel.
* **`ino_t` sur 16 bits** (newlib) : SQLite range l'état des verrous d'un fichier par `st_dev` et `st_ino`, que
  libposix tire d'un hachage du chemin. Deux bases ouvertes dans un même process (ATTACH, ou Base qui en ouvre deux)
  se confondent une fois sur 65 536 et partagent ce suivi. À régler dans libposix (un `ino_t` sur 64 bits) ou dans
  SQLite (l'identifiant du fichier) avant d'ouvrir plusieurs bases à la fois.
* **Le mot de passe** passe par webd : jamais écrit au journal, effacé de la mémoire après `AUTH_WEB`.
