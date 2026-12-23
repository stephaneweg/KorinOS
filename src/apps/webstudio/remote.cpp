//
// remote.cpp -- publier : les reglages du serveur, ce qui differe, envoyer, recuperer ; un site depuis un serveur
//
#include "ui.h"
#include "../../lib/keyvault/keyvault.h"
#include <algorithm>
#include <string.h>

long g_remoteView;
Sync g_sync;
Job g_remoteJob;
enum { OP_NONE, OP_TEST, OP_COMPARE, OP_APPLY, OP_LOOK, OP_PULL, OP_CLONE };
static int s_op;
static Hots s_hots;
static Scroll s_scroll;
static Str s_look, s_far, s_pullDir;
static Repo s_clone;
static Str s_cloneUrl;
static bool s_compared;
void remote_dirty () { ui_view_dirty (g_remoteView); }

static Str password (const Settings &s)
{
	char b[512];
	long n = kv_get (s.key ().c_str (), b, sizeof b);
	return n > 0 ? Str (b, (size_t) std::min (n, (long) sizeof b)) : Str ();
}
static bool keep_password (const Settings &s, const Str &p)
{
	if (p.empty ()) return true;
	if (kv_set (s.key ().c_str (), p.data (), (long) p.size ()) >= 0) return true;
	char b[200] = "";
	kv_error (b, sizeof b);
	tell ("Publication", Str (TR ("Le mot de passe n'a pas pu être gardé dans le coffre : il servira jusqu'à la fermeture de WebStudio.")) + (b[0] ? Str ("\n\n") + b : Str ()));
	return false;
}
void remote_open ()
{
	g_sync = Sync ();
	g_sync.root = g.site.root;
	s_compared = false;
	if (g_sync.set.load (g.site.root)) g_sync.set.r.pass = password (g_sync.set);
	if (g_sync.set.skip.empty ()) g_sync.set.skip = Settings::usual ();
}
void remote_closed () { g_remoteJob.stop = true; g_remoteJob.wait (); s_op = OP_NONE; g_sync = Sync (); }
static Str trouble (int e, int ne, const Str &detail)
{
	Str s;
	if (e == FE_NET) switch (ne)
	{
	case NE_HOST: s = TR ("Ce serveur n'existe pas : vérifiez son adresse."); break;
	case NE_CONNECT: s = TR ("Le serveur ne répond pas : vérifiez l'adresse, le port et la connexion à Internet."); break;
	case NE_TLS: s = TR ("La connexion chiffrée n'a pas pu s'établir."); break;
	case NE_CERT: s = TR ("Le certificat du serveur n'est pas reconnu."); break;
	case NE_TIME: s = TR ("Le serveur ne répond plus."); break;
	case NE_STOP: return TR ("Arrêté.");
	default: s = TR ("La connexion a été coupée.");
	}
	else if (e == FE_TLS_NONE) s = TR ("Ce serveur n'accepte pas de connexion chiffrée. Décochez « Connexion chiffrée » dans les réglages pour continuer en clair ; votre mot de passe circulera alors sans protection.");
	else if (e == FE_LOGIN) s = TR ("Le serveur refuse ce nom ou ce mot de passe.");
	else if (e == FE_DIR) s = TR ("Ce dossier n'existe pas sur le serveur.");
	else s = TR ("Le serveur a refusé.");
	return detail.empty () ? s : s + "\n\n" + detail;
}
static void run_op (int op)
{
	if (g_remoteJob.busy ()) { status (TR ("Une opération est déjà en cours avec le serveur.")); return; }
	if (g_sync.set.r.pass.empty ())
	{
		std::vector<Field> f (2);
		f[0].kind = 4; f[0].label = "Le mot de passe de ce serveur n'est pas dans le coffre.";
		f[1].kind = 1; f[1].label = "Mot de passe";
		if (!form (g_sync.set.r.host, f, "Continuer", 460)) return;
		g_sync.set.r.pass = f[1].value;
		keep_password (g_sync.set, f[1].value);
	}
	s_op = op;
	g_remoteJob.start ([op] {
		if (op == OP_TEST) g_sync.test (g_remoteJob);
		else if (op == OP_COMPARE) g_sync.compare (g_remoteJob);
		else if (op == OP_APPLY) g_sync.apply (g_remoteJob);
		else if (op == OP_LOOK) g_sync.look (g_remoteJob, s_look, s_far);
		else g_sync.pull (g_remoteJob);
	});
	remote_dirty ();
	ribbon_state ();
}
static bool settings_form (Settings &s, bool folder, Str &name)
{
	std::vector<Field> f;
	auto add = [&] (int kind, const char *l, const Str &v, const char *h = "") { Field x; x.kind = kind; x.label = l; x.value = v; x.hint = h; f.push_back (x); };
	add (0, "Serveur FTP", s.r.host.empty () ? Str () : s.r.host + (s.r.port == 21 ? Str () : ":" + num (s.r.port)), "ftp.exemple.fr");
	add (0, "Nom", s.r.user);
	add (1, "Mot de passe", s.r.pass);
	add (0, "Dossier du site", s.r.dir, "www, public_html ; vide : celui de l'arrivée");
	add (2, "Connexion chiffrée (TLS)", ""); f.back ().on = s.r.tls;
	add (0, "Adresse publique", s.url, "https://www.exemple.fr");
	if (folder) add (0, "Nom du site", name, "Le dossier qui sera créé dans Sites");
	else { Str k; for (const Str &p : s.skip) k += (k.empty () ? "" : ", ") + p; add (0, "Ne jamais envoyer", k); }
	for (;;)
	{
		if (!form (folder ? "Depuis un serveur FTP" : "Réglages de publication", f, folder ? "Récupérer" : "Enregistrer", 560)) return false;
		Str h = trim (f[0].value);
		for (const char *p : { "ftp://", "ftps://", "ftpes://" }) if (begins (lower (h), p)) h.erase (0, strlen (p));
		size_t sl = h.find ('/');
		Str dir = trim (f[3].value);
		if (sl != Str::npos) { if (dir.empty ()) dir = h.substr (sl + 1); h.erase (sl); }
		size_t at = h.rfind ('@');
		Str user = trim (f[1].value);
		if (at != Str::npos) { if (user.empty ()) user = h.substr (0, at); h.erase (0, at + 1); }
		int port = 21;
		size_t co = h.rfind (':');
		if (co != Str::npos) { port = atoi (h.c_str () + co + 1); h.erase (co); }
		if (h.empty () || user.empty () || port < 1 || port > 65535) { tell ("Publication", TR ("Il faut au moins l'adresse du serveur et le nom.")); continue; }
		if (h != s.r.host || port != s.r.port) s.r.pin.clear ();
		s.r.host = h; s.r.port = port; s.r.user = user; s.r.pass = f[2].value; s.r.dir = dir; s.r.tls = f[4].on;
		s.url = trim (f[5].value);
		if (!s.url.empty () && !has (s.url, "://")) s.url = "https://" + s.url;
		if (folder) name = trim (f[6].value);
		else { s.skip.clear (); for (const Str &p : split (f[6].value, ',')) if (!trim (p).empty ()) s.skip.push_back (trim (p)); }
		return true;
	}
}
void remote_dialog ()
{
	if (g_remoteJob.busy ()) { status (TR ("Une opération est déjà en cours avec le serveur.")); return; }
	Settings s = g_sync.set;
	Str none;
	if (!settings_form (s, false, none)) return;
	g_sync.set = s;
	if (!s.save (g.site.root)) { tell ("Publication", TR ("Les réglages n'ont pas pu être enregistrés dans le dossier du site.")); return; }
	keep_password (s, s.r.pass);
	g_sync.changes.clear ();
	s_compared = false;
	site_dirty ();
	remote_dirty ();
	run_op (OP_TEST);
}
void remote_test () { if (g_sync.set.set ()) run_op (OP_TEST); else remote_dialog (); }
void remote_compare (bool then)
{
	if (!g_sync.set.set ()) { remote_dialog (); return; }
	if (!save_all ()) return;
	if (then) open_page (DK_REMOTE, "Distant");
	run_op (OP_COMPARE);
}
static int planned () { int n = 0; for (const Change &c : g_sync.changes) n += c.act != DO_NOTHING; return n; }
static void apply ()
{
	if (g_remoteJob.busy () || !planned ()) return;
	int away = 0, over = 0, here = 0;
	for (const Change &c : g_sync.changes) { away += c.act == DO_DROP_FAR; here += c.act == DO_DROP_HERE; over += c.act == DO_SEND && (c.kind == CH_BOTH || c.kind == CH_FAR_CHANGED); }
	Str q;
	if (away) q += fmt (TR ("%d fichier(s) seront effacés du serveur."), away) + "\n";
	if (over) q += fmt (TR ("%d fichier(s) changés sur le serveur seront remplacés par ceux d'ici."), over) + "\n";
	if (here) q += fmt (TR ("%d fichier(s) seront effacés ici (une copie reste dans .webstudio/kept)."), here) + "\n";
	if (!q.empty () && !sure ("Publier", q)) return;
	run_op (OP_APPLY);
}
void remote_publish () { remote_compare (true); }

// ---- l'onglet « Distant » ---------------------------------------------------------------------------------------------------------------------------
static const char *kind_name (int k)
{
	static const char *const K[] = { "Nouveau ici", "Changé ici", "Effacé ici", "Nouveau sur le serveur", "Changé sur le serveur", "Effacé sur le serveur", "Changé des deux côtés" };
	return K[k];
}
static const char *act_name (int a)
{
	static const char *const A[] = { "Ne rien faire", "Envoyer", "Récupérer", "Effacer du serveur", "Effacer ici" };
	return A[a];
}
static std::vector<int> acts (const Change &c)
{
	switch (c.kind)
	{
	case CH_NEW: return { DO_SEND, DO_NOTHING };
	case CH_GONE: return { DO_DROP_FAR, DO_TAKE, DO_NOTHING };
	case CH_FAR_NEW: return { DO_TAKE, DO_DROP_FAR, DO_NOTHING };
	case CH_FAR_GONE: return { DO_SEND, DO_DROP_HERE, DO_NOTHING };
	}
	return { DO_SEND, DO_TAKE, DO_NOTHING };
}
static void act_menu (size_t i, int x, int y)
{
	if (i >= g_sync.changes.size () || g_remoteJob.busy ()) return;
	Change &c = g_sync.changes[i];
	std::vector<int> a = acts (c);
	Strs t;
	for (int k : a) t.push_back (act_name (k));
	bool both = c.farSize && c.size && is_text (c.rel);
	if (both) { t.push_back ("-"); t.push_back ("Voir les différences"); }
	int r = popup (g_remoteView, x, y, t);
	if (r >= 0 && r < (int) a.size ()) c.act = a[(size_t) r];
	else if (both && r == (int) a.size () + 1) { s_look = c.rel; run_op (OP_LOOK); }
}
enum { HEAD = 104, RH = 30 };
static void paint (long, long w, long h)
{
	s_hots.clear ();
	ui_fill (0, 0, w, h, jet (TJ_SURFACE));
	const Settings &s = g_sync.set;
	Hold hold (g_sync.lock ());						// (le fil d'un echange refait la liste)
	const std::vector<Change> &C = g_sync.changes;
	const bool busy = g_remoteJob.busy ();
	int n = planned (), y = HEAD - s_scroll.pos, W = (int) w;
	const int cAct = W - 190, cKind = W - 380, cSize = W - 470;
	s_scroll.set (busy && s_op == OP_COMPARE ? 0 : (int) C.size () * RH + 12, (int) h - HEAD);
	if (!busy || s_op == OP_APPLY || s_op == OP_LOOK) for (size_t i = 0; i < C.size (); i++, y += RH)
	{
		if (y + RH < HEAD || y > h) continue;
		const Change &c = C[i];
		if (s_hots.hover (0, y, W, RH)) ui_fill (0, y, W, RH, jet (TJ_HOVER));
		bool on = c.act != DO_NOTHING;
		if (on) { ui_rbox (20, y + 7, 16, 16, 4, jet (TJ_ACCENT), jet (TJ_ACCENT)); glyph ("glyph-tb-check", 21, y + 8, 14, 0xFFFFFF & ui_ink (jet (TJ_ACCENT))); }
		else box (20, y + 7, 16, 16, 4, jet (TJ_SURFACE), jet (TJ_LINE_STRONG));
		text (c.rel, 48, y + 20, jet (TJ_TEXT1), 13, 0, cSize - 60);
		Str z = size_text (c.kind == CH_GONE || c.kind == CH_FAR_NEW ? c.farSize : c.size);
		text (z, cSize + 70 - text_w (z, 12), y + 20, jet (TJ_TEXT2), 12);
		text (TR (kind_name (c.kind)), cKind, y + 20, c.kind == CH_BOTH ? tone (TJ_DANGER) : jet (TJ_TEXT2), 13, 0, 180);
		text (c.act < 0 ? TR ("Fait") : TR (act_name (c.act)), cAct, y + 20, c.act == DO_DROP_FAR || c.act == DO_DROP_HERE ? tone (TJ_DANGER) : on ? accent () : jet (TJ_TEXT3), 13, 0, 150);
		chevron (W - 26, y + 15, true, jet (TJ_TEXT2));
		s_hots.add (0, y, cAct - 10, RH, [i] { if (i < g_sync.changes.size () && !g_remoteJob.busy ()) { Change &c = g_sync.changes[i]; c.act = c.act == DO_NOTHING ? acts (c)[0] : DO_NOTHING; } }, [i, y] { act_menu (i, s_hots.mx, y + RH); });
		s_hots.add (cAct - 10, y, 190, RH, [i, y, cAct] { act_menu (i, cAct - 10, y + RH); });
	}
	ui_fill (0, 0, w, HEAD, jet (TJ_SURFACE));
	size_t rows = s_hots.v.size ();
	for (size_t i = 0; i < rows; i++) if (s_hots.v[i].y < HEAD) { int cut = HEAD - s_hots.v[i].y; s_hots.v[i].y += cut; s_hots.v[i].h -= cut; }
	Str t = s.set () ? s.r.host + (s.r.dir.empty () ? Str () : "/" + s.r.dir) : Str (TR ("Aucun serveur"));
	text (t, 20, 34, jet (TJ_TEXT1), 18, F_BOLD (), W - 40);
	Str sub = busy ? g_remoteJob.what () : !s_compared ? Str (TR ("Comparez pour voir ce qui diffère.")) : C.empty () ? Str (TR ("Tout est à jour des deux côtés.")) + "  (" + g_sync.when + ")" : fmt (TR ("%d différence(s), %d à traiter"), (int) C.size (), n) + "  (" + g_sync.when + ")";
	int bx = 20;
	if (busy)
	{
		bx += s_hots.button (bx, 46, TR ("Arrêter"), [] { g_remoteJob.stop = true; }) + 14;
		int tot = g_remoteJob.total, done = g_remoteJob.done;
		if (tot) { int bw = 180; ui_rbox (bx, 57, bw, 6, 3, jet (TJ_SUNKEN), jet (TJ_SUNKEN)); if (done) ui_rbox (bx, 57, std::max (6, bw * std::min (done, tot) / tot), 6, 3, jet (TJ_ACCENT), jet (TJ_ACCENT)); bx += bw + 14; }
	}
	else if (!s.set ()) s_hots.button (bx, 46, TR ("Réglages..."), [] { remote_dialog (); }, 1);
	else
	{
		int send = 0, take = 0;
		for (const Change &c : C) { send += c.act == DO_SEND || c.act == DO_DROP_FAR; take += c.act == DO_TAKE || c.act == DO_DROP_HERE; }
		if (n) bx += s_hots.button (bx, 46, take && !send ? fmt (TR ("Récupérer (%d)"), n) : take ? fmt (TR ("Échanger (%d)"), n) : fmt (TR ("Publier (%d)"), n), apply, 1, "glyph-tb-export") + 8;
		bx += s_hots.button (bx, 46, TR ("Comparer"), [] { remote_compare (true); }, n ? 0 : 1) + 8;
		bool far = false;
		for (const Change &c : C) far = far || (c.act == DO_NOTHING && (c.kind == CH_FAR_NEW || c.kind == CH_FAR_CHANGED));
		if (far) bx += s_hots.button (bx, 46, TR ("Prendre ce qui est neuf là-bas"), [] { for (Change &c : g_sync.changes) if (c.kind == CH_FAR_NEW || c.kind == CH_FAR_CHANGED) c.act = DO_TAKE; }) + 8;
		if (!s.url.empty ()) bx += s_hots.button (bx, 46, TR ("Ouvrir le site public"), [] { command (M_PUBLICSITE); }, 2) + 8;
	}
	text (sub, bx + 4, 65, jet (TJ_TEXT2), 13, 0, W - bx - 20);
	if (!C.empty () && !(busy && s_op == OP_COMPARE))
	{
		text (TR ("Fichier"), 48, 96, jet (TJ_TEXT3), 12);
		text (TR ("Taille"), cSize + 70 - text_w (TR ("Taille"), 12), 96, jet (TJ_TEXT3), 12);
		text (TR ("Ce qui a changé"), cKind, 96, jet (TJ_TEXT3), 12);
		text (TR ("Ce qui sera fait"), cAct, 96, jet (TJ_TEXT3), 12);
	}
	ui_fill (0, HEAD - 1, w, 1, jet (TJ_LINE));
	s_scroll.paint (W - 13, HEAD + 2, 12, (int) h - HEAD - 4);
}
static long mouse (long v, long k, long x, long y, long i) { if (s_scroll.mouse (k, (int) x, (int) y, (int) (i >> 8) & 0xFF)) remote_dirty (); else s_hots.mouse (v, k, x, y, i); return 0; }
static long wheel (long, long n) { s_scroll.pos -= (int) n * RH * 2; s_scroll.clamp (); remote_dirty (); return 0; }
void remote_init () { g_remoteView = ui_view (0, 0, 10, 10, 0); ui_view_on (g_remoteView, (long) paint, (long) mouse, 0, (long) wheel); }

// deux textes, ligne a ligne : ce qui est la-bas, ce qui est ici (plus longue suite commune, bornee)
static Str line_diff (const Str &a, const Str &b)
{
	Strs A = split (replaced (a, "\r", ""), '\n'), B = split (replaced (b, "\r", ""), '\n');
	size_t p = 0, q = 0;
	while (p < A.size () && p < B.size () && A[p] == B[p]) p++;
	while (q < A.size () - p && q < B.size () - p && A[A.size () - 1 - q] == B[B.size () - 1 - q]) q++;
	size_t n = A.size () - p - q, m = B.size () - p - q;
	Str o;
	for (size_t i = p > 3 ? p - 3 : 0; i < p; i++) o += " " + A[i] + "\n";
	if (n * m > 9000000) { for (size_t i = 0; i < n; i++) o += "-" + A[p + i] + "\n"; for (size_t i = 0; i < m; i++) o += "+" + B[p + i] + "\n"; return o; }
	std::vector<unsigned short> L ((n + 1) * (m + 1));
	auto at = [&] (size_t i, size_t j) -> unsigned short & { return L[i * (m + 1) + j]; };
	for (size_t i = n; i-- > 0; ) for (size_t j = m; j-- > 0; ) at (i, j) = A[p + i] == B[p + j] ? (unsigned short) (at (i + 1, j + 1) + 1) : std::max (at (i + 1, j), at (i, j + 1));
	for (size_t i = 0, j = 0; i < n || j < m; )
	{
		if (i < n && j < m && A[p + i] == B[p + j]) { o += " " + A[p + i] + "\n"; i++; j++; }
		else if (i < n && (j == m || at (i + 1, j) >= at (i, j + 1))) o += "-" + A[p + i++] + "\n";
		else o += "+" + B[p + j++] + "\n";
	}
	for (size_t i = A.size () - q; i < A.size () && i < A.size () - q + 3; i++) o += " " + A[i] + "\n";
	return o;
}
static void clone_done ()
{
	if (s_clone.why == GW_OK) { open_site (s_pullDir); return; }
	if (s_clone.why == GW_STOP) return;
	if (s_clone.why == GW_AUTH)
	{
		std::vector<Field> f (3);
		f[0].kind = 4; f[0].label = "Ce dépôt demande un nom et un mot de passe. Pour GitHub, le mot de passe est un jeton d'accès (Settings, Developer settings).";
		f[1].label = "Nom"; f[1].value = s_clone.user;
		f[2].label = "Mot de passe ou jeton"; f[2].kind = 1;
		if (!form ("Cloner un dépôt", f, "Continuer")) return;
		s_clone.user = f[1].value; s_clone.pass = f[2].value;
		s_op = OP_CLONE;
		g_remoteJob.start ([] { g_remoteJob.say (s_cloneUrl); s_clone.stop = &g_remoteJob.stop; s_clone.clone (s_cloneUrl, s_pullDir); });
		return;
	}
	tell ("Cloner un dépôt", Str (TR (s_clone.why == GW_NOTFOUND ? "Ce dépôt n'existe pas, ou il est privé." : s_clone.why == GW_NOGIT ? "git n'est pas installé : le paquet « git » est dans Logiciels." : s_clone.why == GW_NET ? "Le serveur ne répond pas." : "Le dépôt n'a pas pu être cloné.")) + (s_clone.detail.empty () ? "" : "\n\n" + s_clone.detail));
}
void remote_tick ()
{
	static Str was;
	static int done;
	if (g_remoteJob.busy ()) { Str w = g_remoteJob.what (); if (w != was || done != g_remoteJob.done) { was = w; done = g_remoteJob.done; remote_dirty (); static int k; if (!(++k & 3)) status (w); } return; }
	if (!g_remoteJob.ended ()) return;
	int op = s_op;
	s_op = OP_NONE;
	redraw_all ();
	if (op == OP_CLONE) { clone_done (); ribbon_state (); return; }
	Sync &S = g_sync;
	if (S.error == FE_NET && S.netError == NE_CERT && !S.print.empty ())
	{
		if (sure ("Certificat inconnu", fmt (TR ("Le serveur %s présente un certificat que Korin ne peut pas vérifier (%s).\n\nSon empreinte :\n%s\n\nContinuez si votre hébergeur vous l'a annoncé, ou si elle est celle que vous attendez. Elle sera retenue pour ce site."), S.set.r.host.c_str (), S.detail.c_str (), S.print.c_str ())))
		{
			S.set.r.pin = S.print;
			if (op != OP_PULL) S.set.save (g.site.root);
			run_op (op);
		}
		return;
	}
	if (S.error)
	{
		if (S.error == FE_LOGIN) S.set.r.pass.clear ();
		ribbon_state ();
		if (S.netError != NE_STOP) tell ("Publication", trouble (S.error, S.netError, S.detail));
		else status (TR ("Arrêté."));
	}
	else if (op == OP_TEST) tell ("WebStudio", TR ("La connexion fonctionne."));
	else if (op == OP_COMPARE) { s_compared = true; status (S.changes.empty () ? Str (TR ("Tout est à jour des deux côtés.")) : fmt (TR ("%d différence(s)"), (int) S.changes.size ())); }
	else if (op == OP_APPLY)
	{
		status (fmt (TR ("%d envoyé(s), %d récupéré(s), %d effacé(s)."), S.sent, S.taken, S.dropped));
		if (S.taken || S.dropped) { docs_look (); srv_reload (); }
	}
	else if (op == OP_LOOK) { Str here; read_all (g.site.path (s_look), here); open_diff (s_look + " : " + TR ("serveur et ici"), line_diff (s_far, here)); }
	else if (op == OP_PULL)
	{
		S.set.save (s_pullDir);
		Settings keep = S.set;
		open_site (s_pullDir);
		return;
	}
	if (op == OP_PULL && S.error) {}
	ribbon_state ();
}

// ---- un site qui est deja quelque part --------------------------------------------------------------------------------------------------------------------
void server_site_dialog ()
{
	if (g_remoteJob.busy ()) return;
	int r = (int) ui_message ((long) TR ("Depuis un serveur"), (long) TR ("Le site est-il dans un dépôt git (GitHub, GitLab...) ?\n\nOui : cloner le dépôt.\nNon : récupérer les fichiers par FTP."), UM_YESNOCANCEL);
	redraw_all ();
	if (r == 0) return;
	if (!close_site ()) return;
	if (r == 1)
	{
		Str u;
		if (!ask ("Cloner un dépôt", "Adresse du dépôt, ou « nom/dépôt » sur GitHub :", u) || trim (u).empty ()) return;
		s_cloneUrl = repo_url (trim (u));
		Str n = base_name (s_cloneUrl);
		if (ends (n, ".git")) n.resize (n.size () - 4);
		make_dirs (SITES_DIR);
		s_pullDir = join (SITES_DIR, free_name (SITES_DIR, n));
		s_clone = Repo ();
		s_op = OP_CLONE;
		g_remoteJob.start ([] { g_remoteJob.say (s_cloneUrl); s_clone.stop = &g_remoteJob.stop; s_clone.clone (s_cloneUrl, s_pullDir); });
		status (Str (TR ("Clonage :")) + " " + s_cloneUrl);
		return;
	}
	Settings s;
	s.r.port = 21;
	s.skip = Settings::usual ();
	Str name;
	if (!settings_form (s, true, name)) return;
	if (name.empty ()) { name = s.r.host; if (begins (name, "ftp.")) name.erase (0, 4); }
	s_pullDir = join (SITES_DIR, free_name (SITES_DIR, name));
	if (!make_dirs (s_pullDir)) { tell ("Depuis un serveur", TR ("Le dossier du site n'a pas pu être créé.")); return; }
	keep_password (s, s.r.pass);
	g_sync = Sync ();
	g_sync.root = s_pullDir;
	g_sync.set = s;
	run_op (OP_PULL);
}
