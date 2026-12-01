/*
 * hello.c -- l'exemple d'un exécutable natif pour webd (src/lib/fcgi, docs/WEB.md « Gestionnaires ») :
 *
 *   [site essai]
 *   handler = /hello  fastcgi  /devtools/bin/hello.fcgi  workers=2
 *
 *   /hello            les paramètres reçus, un formulaire (POST, avec le jeton korin_csrf)
 *   /hello/moi        une page protégée : sans session, webd mène à la page de connexion
 *   /hello/flux?n=N   N lignes envoyées une à une (une réponse en flux, sans Content-Length)
 *   /hello/vide       un 204 ; /hello/mesure : une réponse courte (mesure du temps ajouté par FastCGI)
 *   /hello/lent?s=N   répond au bout de N secondes (le délai timeout= du gestionnaire : 504)
 */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "fcgi.h"

static void page_top (fcgi_req *r, const char *title)
{
	fcgi_printf (r, "<!doctype html><html lang=\"fr\"><meta charset=\"utf-8\"><title>%s</title>"
		"<body style=\"font-family:sans-serif;margin:2em;max-width:50em\"><h1>", title);
	fcgi_html (r, title);
	fcgi_puts (r, "</h1>");
}

int main (void)
{
	fcgi_req *r;
	long served = 0;
	while (fcgi_accept (&r) == 0) {
		served++;
		const char *pi = fcgi_param (r, "PATH_INFO");
		const char *method = fcgi_param (r, "REQUEST_METHOD");
		const char *user = fcgi_param (r, "REMOTE_USER");
		if (!pi)
			pi = "";
		if (!strcmp (pi, "/mesure")) {
			fcgi_header (r, "Content-Type", "text/plain");
			fcgi_puts (r, "ok\n");
			continue;
		}
		if (!strcmp (pi, "/lent")) {		/* (le délai du gestionnaire : timeout=) */
			char s[16];
			sleep ((unsigned) (fcgi_query (r, "s", s, sizeof s) > 0 ? atoi (s) : 5));
			fcgi_puts (r, "enfin\n");
			continue;
		}
		if (!strcmp (pi, "/vide")) {
			fcgi_status (r, 204);
			continue;
		}
		if (!strcmp (pi, "/moi")) {
			if (!user || !*user) {
				fcgi_login (r);
				fcgi_puts (r, "Connexion demandée.\n");
				continue;
			}
			page_top (r, "Page protégée");
			fcgi_puts (r, "<p>Vous êtes <b>");
			fcgi_html (r, user);
			fcgi_printf (r, "</b> (uid %s, groupes %s).</p>", fcgi_param (r, "KORIN_UID") ?: "?",
				fcgi_param (r, "KORIN_GROUPS") ?: "");
			fcgi_puts (r, "<form method=\"post\" action=\"/_korin/logout\">");
			fcgi_csrf_field (r);
			fcgi_puts (r, "<button>Se déconnecter</button></form></body></html>\n");
			continue;
		}
		if (!strcmp (pi, "/flux")) {
			char nb[16];
			int n = fcgi_query (r, "n", nb, sizeof nb) > 0 ? atoi (nb) : 1000;
			fcgi_header (r, "Content-Type", "text/plain; charset=utf-8");
			for (int i = 1; i <= n; i++)
				fcgi_printf (r, "ligne %d sur %d\n", i, n);
			continue;
		}
		page_top (r, "Bonjour de hello.fcgi");
		fcgi_printf (r, "<p>Requête %ld de ce travailleur. ", served);
		if (user && *user) {
			fcgi_puts (r, "Connecté : <b>");
			fcgi_html (r, user);
			fcgi_puts (r, "</b>.");
		} else
			fcgi_puts (r, "Visiteur anonyme (<a href=\"/_korin/login?next=/hello/moi\">se connecter</a>).");
		fcgi_puts (r, "</p>");
		if (method && !strcmp (method, "POST")) {
			char nom[200];
			if (fcgi_form (r, "nom", nom, sizeof nom) >= 0) {
				fcgi_puts (r, "<p>Formulaire reçu : nom = « ");
				fcgi_html (r, nom);
				fcgi_puts (r, " ».</p>");
			}
		}
		fcgi_puts (r, "<form method=\"post\">");
		fcgi_csrf_field (r);
		fcgi_puts (r, "<input name=\"nom\" placeholder=\"Votre nom\"> <button>Envoyer</button></form>"
			"<h2>Paramètres</h2><table cellpadding=\"3\">");
		const char *k, *v;
		for (int i = 0; fcgi_param_at (r, i, &k, &v); i++) {
			fcgi_puts (r, "<tr><td><code>");
			fcgi_html (r, k);
			fcgi_puts (r, "</code></td><td>");
			fcgi_html (r, strcmp (k, "KORIN_CSRF") ? v : "(caché)");
			fcgi_puts (r, "</td></tr>");
		}
		size_t bl;
		fcgi_body (r, &bl);
		fcgi_printf (r, "</table><p>Corps : %zu octets.</p></body></html>\n", bl);
	}
	return 0;
}
