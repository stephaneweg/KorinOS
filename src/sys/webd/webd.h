/*
 * webd.h -- le serveur web de Korin (docs/WEB.md) : les structures partagées par les sources.
 *
 * Un seul programme : le service (les sites de /etc/web/sites.ini), l'instance privée de WebStudio (--dev), et
 * les commandes qui le pilotent (stop, reload, status, check, site, cert). C sur libposix, TLS par OpenSSL.
 */
#ifndef WEBD_H
#define WEBD_H

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <openssl/ssl.h>

#define WEBD_VERSION	"1.1.0"
#define WEBD_SERVER	"Korin-webd/" WEBD_VERSION
#ifndef CONF_DIR				/* (les essais sur l'hôte les changent : -DCONF_DIR=...) */
#define CONF_DIR	"/etc/web"
#endif
#define CONF_FILE	CONF_DIR "/sites.ini"
#define CERT_DIR	CONF_DIR "/certs"
#ifndef PID_FILE
#define PID_FILE	"/var/run/webd.pid"	/* (à l'uid 0 : dans /tmp, n'importe qui y mettait un pid que « webd stop »
					 * élevé tuait, S9) */
#endif
#ifndef LOG_FILE
#define LOG_FILE	"/var/log/webd.log"
#endif
#define LOG_MAX		(2 * 1024 * 1024)	/* au-delà : webd.log devient webd.log.old */

#define MAX_SITES	64
#define MAX_BINDS	16
#define MAX_INDEX	4
#define MAX_LISTEN	32
#define MAX_CONNS	128			/* connexions servies en même temps (un thread chacune) */
#define MAX_HANDLERS	8
#define MAX_WORKERS	8
#define LOGIN_FILE	CONF_DIR "/login.html"	/* le modèle de la page de connexion (sinon celle de webd) */
#define KORIN_PATH	"/_korin/"		/* login, logout, whoami : servis par webd sur tous les sites */

enum { SCHEME_HTTP, SCHEME_HTTPS };
enum { H_FASTCGI };

/* un gestionnaire (docs/WEB.md « Gestionnaires ») : « handler = /prefixe fastcgi /chemin/du/programme cle=valeur... » ;
 * un préfixe « *.ext » : les chemins qui finissent ainsi */
struct handler {
	char prefix[128];
	int ext;				/* « *.php » : un motif d'extension (prefix = « .php ») */
	int kind;
	char target[256];			/* le programme */
	char args[384];				/* la suite de la ligne (KORIN_HANDLER_ARGS) */
	char user[32];				/* user= : le compte du travailleur */
	int workers;				/* workers= (1 à MAX_WORKERS, 2 par défaut) */
	int timeout;				/* timeout= en secondes (60) */
	int pass_files;				/* pass_files= : les fichiers qui existent sous root servis tels quels (1) */
};

struct bind {
	int scheme;
	int port;
	char host[128];				/* en minuscules ; « * » : tout nom */
};

struct site {
	char name[64];
	char root[512];				/* sans « / » final */
	char index[MAX_INDEX][64];
	int nindex;
	struct bind binds[MAX_BINDS];
	int nbinds;
	int enabled;
	int listing;				/* liste d'un dossier sans page d'index */
	int dev;				/* instance de WebStudio : rechargement, pas de cache */
	struct handler handlers[MAX_HANDLERS];
	int nhandlers;
	long long max_body;			/* corps de requête accepté au plus (max_body = 8M par défaut ; 413 au-delà) */
};

/* un certificat chargé (SNI) : le nom d'hôte, son contexte */
struct cert {
	char host[128];
	SSL_CTX *ctx;
};

struct conf {
	struct site sites[MAX_SITES];
	int nsites;
	struct cert certs[MAX_BINDS * 4];
	int ncerts;
	int refs;				/* connexions qui s'en servent encore (+1 tant qu'elle est en service) */
};

struct listener {
	int port;
	int scheme;
	int fd;
	SSL_CTX *ctx;				/* https : le contexte par défaut (puis SNI) */
	struct conf *conf;
	pthread_t th;
	volatile int stop;
};

/* ---- conf.c ---- */
int conf_load (const char *file, struct conf *c, int quiet);
int conf_save (const char *file, const struct conf *c);
int bind_parse (const char *s, struct bind *b);
void bind_format (const struct bind *b, char *out, size_t n);
struct site *conf_find (struct conf *c, const char *name);
int handler_parse (const char *line, struct handler *h);
void handler_format (const struct handler *h, char *out, size_t n);

/* ---- une requête en cours (server.c ; lue par fcgic.c et auth.c) ---- */
struct conn;
struct req {
	struct conn *c;
	struct site *site;
	char method[16];
	char target[2048];		/* tel que reçu (chemin et chaîne de requête) */
	char path[2048];		/* décodé, sans la chaîne de requête */
	char query[2048];		/* après « ? » (non décodée) */
	char host[256];
	char range[128];
	char inm[256];			/* If-None-Match */
	char ims[64];			/* If-Modified-Since */
	char cookie[1024];
	char origin[256];
	char accept[256];
	char ctype[256];		/* Content-Type */
	char lang[64];			/* Accept-Language */
	char csrf_hdr[96];		/* X-Korin-CSRF */
	char *hbuf;			/* les en-têtes reçus (copie : nom\0valeur\0..., nh paires) */
	int nh;
	long long clen;
	int chunked;
	int expect100;
	char *body;			/* le corps lu (gestionnaires, /_korin) */
	size_t blen;
	int http10;
	int keep;
	int head;			/* HEAD : pas de corps */
	int status;
	long long sent;			/* octets du corps envoyés */
	const char *note;
	char addr[64];			/* l'adresse du client (« ? » : inconnue) */
	/* la session (auth.c) : user[0] == 0 sans session */
	char user[32];
	long uid;
	char groups[128];
	char csrf[65];
};

/* ---- server.c : écrire au client ---- */
int send_head (struct req *rq, int status, const char *ctype, long long clen, const char *extra);
int send_body (struct req *rq, const void *b, size_t n);
int send_error (struct req *rq, int status, const char *detail);
int send_raw (struct req *rq, const void *b, size_t n);
const char *req_header (struct req *rq, const char *name);
int conn_is_https (struct req *rq);
int conn_port (struct req *rq);

/* ---- fcgic.c : le côté webd de FastCGI (travailleurs) ---- */
int fcgi_serve (struct req *rq, const struct handler *h, const char *script, const char *path_info);
void fcgi_shutdown (void);

/* ---- auth.c : sessions, /_korin/login, logout, whoami, jeton CSRF ---- */
void session_lookup (struct req *rq);
int korin_serve (struct req *rq);		/* une adresse /_korin/... -> 0 servie */
int csrf_ok (struct req *rq);			/* une requête qui modifie : le jeton et l'origine -> 1 */
int login_redirect (struct req *rq);		/* un 401 « X-Korin-Login » : vers la page de connexion -> 1 si fait */
int is_browser (struct req *rq);
/* authd (authcall.c sur Korin ; un remplaçant pour les essais sur l'hôte) : -> 0, uid et groupes */
int web_auth (const char *name, const char *pw, const char *addr, long *uid, char *groups, size_t gn);
void random_hex (char *out, int bytes);

/* ---- server.c ---- */
extern volatile int g_quit;
extern volatile unsigned g_reload_gen;	/* --dev : chaque enregistrement de WebStudio l'augmente */
extern pthread_mutex_t g_reload_mu;
extern pthread_cond_t g_reload_cv;
extern int g_dev;
extern int g_dev_lan; /* --dev --lan : l'aperçu ouvert au réseau local */
void reload_pages (void);
int listeners_start (struct conf *c, struct listener *ls, int *nls, int dev_port_auto);
void listeners_stop (struct listener *ls, int nls);
void conf_unref (struct conf *c);
void conf_ref (struct conf *c);

/* ---- tls.c ---- */
int webtls_init (void);
int webtls_conf (struct conf *c, struct listener *ls, int nls);
void webtls_free (struct conf *c);
int cert_command (int argc, char **argv);

/* ---- util.c ---- */
const char *mime_type (const char *path);
void http_date (time_t t, char *out, size_t n);
int url_decode_path (const char *in, char *out, size_t n);
void html_escape (const char *in, char *out, size_t n);
void log_open (int to_stdout);
void log_request (const char *site, const char *method, const char *path, int status, long long bytes, long ms,
	const char *note);
void log_msg (const char *fmt, ...) __attribute__ ((format (printf, 1, 2)));
long now_ms (void);
int mkdirs (const char *path);
int file_exists (const char *path);

#endif
