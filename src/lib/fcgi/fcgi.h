/*
 * fcgi.h -- écrire une page de site en C : un exécutable FastCGI pour webd (docs/WEB.md, « Gestionnaires » ; étude
 * docs/etude/BASE-DE-DONNEES.md §7.2). webd lance le programme (un « travailleur », gardé en vie) et lui parle
 * FastCGI sur fd 0 : un socketpair déjà connecté (la variante de Korin), ou un socket qui écoute (la norme : un
 * accept par connexion). La bibliothèque sait les deux.
 *
 *   #include <fcgi.h>
 *   int main (void)
 *   {
 *           fcgi_req *r;
 *           while (fcgi_accept (&r) == 0) {
 *                   fcgi_header (r, "Content-Type", "text/html; charset=utf-8");
 *                   fcgi_printf (r, "<p>Bonjour %s</p>", fcgi_param (r, "REMOTE_USER") ?: "visiteur");
 *                   fcgi_finish (r);
 *           }
 *           return 0;
 *   }
 *
 * La réponse est en flux : l'en-tête part au premier octet du corps (fcgi_write, fcgi_printf), le corps par morceaux.
 * Status : fcgi_status (r, 404). Un visiteur à connecter : fcgi_login (r) (401 et « X-Korin-Login: required » : webd
 * redirige le navigateur vers /_korin/login). Les paramètres : ceux de CGI (REQUEST_METHOD, PATH_INFO, QUERY_STRING,
 * CONTENT_TYPE, HTTP_*...) et ceux de Korin (REMOTE_USER, KORIN_UID, KORIN_GROUPS, KORIN_CSRF, KORIN_LOGIN_URL,
 * KORIN_HANDLER_ARGS). Un formulaire qui modifie porte le champ caché « korin_csrf » (fcgi_csrf_field) : webd le
 * vérifie avant de passer la requête.
 *
 * Une requête à la fois par travailleur (pas de multiplexage) ; webd en lance plusieurs (workers=).
 */
#ifndef FCGI_H
#define FCGI_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct fcgi_req fcgi_req;

/* la requête suivante -> 0, *r posé ; -1 : webd a fermé (le programme se termine) */
int fcgi_accept (fcgi_req **r);
/* un paramètre (NULL : absent) */
const char *fcgi_param (fcgi_req *r, const char *name);
/* le n-ième paramètre : son nom et sa valeur -> 1, 0 : fini */
int fcgi_param_at (fcgi_req *r, int n, const char **name, const char **value);
/* le corps de la requête (POST...) : tout, en mémoire (webd l'a lu en entier, max_body du site) ; *len sa taille */
const char *fcgi_body (fcgi_req *r, size_t *len);

/* la réponse : statut et en-têtes avant le premier octet du corps */
void fcgi_status (fcgi_req *r, int status);
void fcgi_header (fcgi_req *r, const char *name, const char *value);
int fcgi_write (fcgi_req *r, const void *b, size_t n);
int fcgi_puts (fcgi_req *r, const char *s);
int fcgi_printf (fcgi_req *r, const char *fmt, ...) __attribute__ ((format (printf, 2, 3)));
/* un texte écrit en HTML (< > & " ' remplacés) */
int fcgi_html (fcgi_req *r, const char *s);
/* le visiteur doit se connecter : 401 et X-Korin-Login (webd redirige vers la page de connexion) */
void fcgi_login (fcgi_req *r);
/* <input type="hidden" name="korin_csrf" value="..."> (rien sans session) */
int fcgi_csrf_field (fcgi_req *r);
/* un message au journal de webd (FCGI_STDERR) */
void fcgi_log (fcgi_req *r, const char *fmt, ...) __attribute__ ((format (printf, 2, 3)));
/* la réponse est finie (sans corps : l'en-tête seul) ; fcgi_accept le fait aussi pour la précédente */
int fcgi_finish (fcgi_req *r);

/* une valeur de « a=1&b=deux » (QUERY_STRING, un corps application/x-www-form-urlencoded) : décodée dans out ->
 * sa longueur, -1 : absente */
int fcgi_form_value (const char *query, const char *name, char *out, size_t n);
/* un champ de la chaîne de requête, ou du corps urlencodé (POST) */
int fcgi_query (fcgi_req *r, const char *name, char *out, size_t n);
int fcgi_form (fcgi_req *r, const char *name, char *out, size_t n);

#ifdef __cplusplus
}
#endif
#endif
