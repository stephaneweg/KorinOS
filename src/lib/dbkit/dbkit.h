/*
 * dbkit.h -- DBKit, les bases de données de Korin (docs/etude/BASE-DE-DONNEES.md §2) : une API commune, à la
 * JDBC / ODBC (ouvrir, préparer, lier, parcourir des lignes typées, transactions, schéma), et un pilote par base.
 * Première version (01/12/2026) : le pilote SQLite seul, dans une bibliothèque statique (libdbkit.a) liée aux
 * programmes POSIX de Korin (libposix) ; SQLite y prend les verrous de fichiers de vfs (étape 0). Les programmes
 * n'incluent que ce fichier, jamais sqlite3.h : le jour où DBKit deviendra un kit partagé (.so et table .abi), ou
 * aura d'autres pilotes (SQL Server, MySQL, PostgreSQL), ils ne changeront pas.
 *
 * Texte en UTF-8, entiers sur 64 bits. Les codes rendus sont ceux de SQLite (DB_OK 0, DB_ROW 100, DB_DONE 101 ;
 * les autres sont des erreurs : db_error dit laquelle). Une connexion sert un thread à la fois.
 */
#ifndef KORIN_DBKIT_H
#define KORIN_DBKIT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct db_conn db_conn;
typedef struct db_stmt db_stmt;

/* codes rendus (ceux de SQLite) */
#define DB_OK		0
#define DB_ERROR	1
#define DB_BUSY		5	/* la base est tenue par un autre (après le délai d'attente) */
#define DB_NOMEM	7
#define DB_READONLY	8
#define DB_INTERRUPT	9
#define DB_IOERR	10
#define DB_CORRUPT	11
#define DB_CANTOPEN	14
#define DB_CONSTRAINT	19	/* contrainte (CHECK, clé, NOT NULL, UNIQUE) : db_error dit laquelle */
#define DB_MISUSE	21
#define DB_RANGE	25
#define DB_ROW		100	/* db_step : une ligne */
#define DB_DONE		101	/* db_step : fini */

/* genres des valeurs */
#define DB_NULL		0
#define DB_INTEGER	1
#define DB_FLOAT	2
#define DB_TEXT		3
#define DB_BLOB		4

/* db_open : drapeaux */
#define DB_OPEN_READONLY 1	/* lecture seule (sinon lecture et écriture) */
#define DB_OPEN_CREATE	2	/* créer le fichier s'il n'existe pas */

/* db_begin */
#define DB_DEFERRED	0	/* la base n'est prise qu'à la première lecture ou écriture */
#define DB_IMMEDIATE	1	/* prise en écriture tout de suite (les autres écrivains attendent) */

/* ---- connexion ---- */
/* ouvre la base du fichier path -> DB_OK, ou une erreur ; *out est posé dans les deux cas (db_error(*out) dit
 * pourquoi ; db_close le rend). Réglages faits à l'ouverture : clés étrangères appliquées, journal de retour (pas
 * de WAL sous Korin), attente de 5 s si un autre tient la base. */
int db_open (const char *path, int flags, db_conn **out);
int db_close (db_conn *c);				/* rend aussi ses instructions encore ouvertes */
const char *db_driver (db_conn *c);			/* « sqlite » */
const char *db_version (void);				/* « SQLite 3.50.4 » */
const char *db_error (db_conn *c);			/* message de la dernière erreur, en anglais (celui du pilote) */
int db_errcode (db_conn *c);				/* code étendu de la dernière erreur */
int db_busy_timeout (db_conn *c, int ms);		/* attente quand un autre tient la base (0 : aucune) */
void db_interrupt (db_conn *c);				/* arrête la requête en cours (depuis un autre thread) */

/* ---- exécuter ---- */
int db_exec (db_conn *c, const char *sql);		/* une ou plusieurs instructions, sans résultat */
int db_prepare (db_conn *c, const char *sql, db_stmt **out);	/* une instruction (la première de sql) */
int db_step (db_stmt *s);				/* DB_ROW, DB_DONE, ou une erreur */
int db_reset (db_stmt *s);				/* pour la rejouer (les liaisons restent) */
int db_clear (db_stmt *s);				/* liaisons remises à NULL */
int db_finalize (db_stmt *s);
int64_t db_changes (db_conn *c);			/* lignes touchées par la dernière écriture */
int64_t db_last_id (db_conn *c);			/* rowid de la dernière ligne ajoutée */
const char *db_sql (db_stmt *s);			/* le texte de l'instruction */

/* liaisons : rang à partir de 1 ; db_bind_index(":nom") -> son rang (0 : inconnu) */
int db_bind_null (db_stmt *s, int i);
int db_bind_int (db_stmt *s, int i, int64_t v);
int db_bind_real (db_stmt *s, int i, double v);
int db_bind_text (db_stmt *s, int i, const char *v, int len);	/* len < 0 : jusqu'au 0 ; copié */
int db_bind_blob (db_stmt *s, int i, const void *v, int len);	/* copié */
int db_bind_count (db_stmt *s);
int db_bind_index (db_stmt *s, const char *name);
const char *db_bind_name (db_stmt *s, int i);

/* colonnes de la ligne courante : rang à partir de 0 */
int db_cols (db_stmt *s);
const char *db_col_name (db_stmt *s, int i);
int db_col_type (db_stmt *s, int i);			/* DB_NULL ... DB_BLOB (la valeur de cette ligne) */
const char *db_col_decltype (db_stmt *s, int i);	/* type déclaré de la colonne (« INTEGER »), 0 : expression */
int64_t db_col_int (db_stmt *s, int i);
double db_col_real (db_stmt *s, int i);
const char *db_col_text (db_stmt *s, int i);		/* valable jusqu'au prochain db_step */
const void *db_col_blob (db_stmt *s, int i);
int db_col_bytes (db_stmt *s, int i);
/* d'où vient une colonne de résultat : sa table et sa colonne (0, 0 : une expression) ; pour savoir si une
 * feuille de données peut être modifiée */
int db_col_origin (db_stmt *s, int i, const char **table, const char **column);

/* ---- transactions ----
 * Une écriture que d'autres process peuvent faire en même temps s'ouvre par db_begin(c, DB_IMMEDIATE) : la base
 * est prise en écriture tout de suite, en attendant (db_busy_timeout) qu'elle se libère. Sans cela (une écriture
 * seule, ou BEGIN différé qui lit avant d'écrire), SQLite peut rendre DB_BUSY sans attendre quand attendre
 * bloquerait deux écrivains l'un par l'autre. */
int db_begin (db_conn *c, int mode);			/* DB_DEFERRED, DB_IMMEDIATE */
int db_commit (db_conn *c);
int db_rollback (db_conn *c);
int db_savepoint (db_conn *c, const char *name);
int db_release (db_conn *c, const char *name);
int db_rollback_to (db_conn *c, const char *name);
int db_in_transaction (db_conn *c);			/* 1 : une transaction est ouverte */

/* ---- schéma : des instructions prêtes, à parcourir par db_step, mêmes colonnes pour tous les pilotes ----
 * db_tables   : name, type (« table », « view »)               (sans les tables du pilote ni korin_*)
 * db_columns  : name, type, notnull, default, pk (rang dans la clé, 0 : hors clé)
 * db_indexes  : name, unique, columns (séparées par des virgules)
 * db_foreign_keys : column, ref_table, ref_column, on_update, on_delete
 * db_triggers : name, table */
int db_tables (db_conn *c, db_stmt **out);
int db_columns (db_conn *c, const char *table, db_stmt **out);
int db_indexes (db_conn *c, const char *table, db_stmt **out);
int db_foreign_keys (db_conn *c, const char *table, db_stmt **out);
int db_triggers (db_conn *c, db_stmt **out);

/* ---- divers ---- */
int db_backup (db_conn *src, const char *path);		/* copie à chaud de toute la base dans le fichier path */
/* nom ou texte entre guillemets, pour écrire du SQL : -> octets écrits (sans le 0), -1 : out trop petit */
int db_quote_ident (const char *name, char *out, size_t size);	/* "nom" */
int db_quote_text (const char *text, char *out, size_t size);	/* 'texte' */

#ifdef __cplusplus
}
#endif
#endif
