//
// source.cpp -- le code source : git, dans l'onglet « Code source »
//
#include "ui.h"
#include <algorithm>
#include <set>

long g_sourceView;
Repo g_repo;
static Repo s_next;							// lu dans un fil
static Job s_read, s_job;
static bool s_again, s_history, s_on;
static std::vector<Commit> s_log;
static std::set<Str> s_off;						// les fichiers decoches
static Str s_sel;
static Hots s_hots;
static Scroll s_scroll;
static long s_message;
static std::function<bool ()> s_what;
static std::function<void ()> s_then;
static bool s_ok;
static int s_w;
void source_dirty () { ui_view_dirty (g_sourceView); }

void source_read ()
{
	if (!g.site.open ()) return;
	if (s_read.busy ()) { s_again = true; return; }
	s_next = Repo ();
	s_next.root = g.site.root; s_next.user = g_repo.user; s_next.pass = g_repo.pass;
	s_read.start ([] { s_next.read (); });
}
Str branch_text ()
{
	if (!g_repo.repo) return "";
	Str s = g_repo.branch;
	if (!g_repo.changes.empty ()) s += fmt (", %s", fmt (TR ("%d changement(s)"), (int) g_repo.changes.size ()).c_str ());
	if (g_repo.ahead) s += fmt ("  \xE2\x86\x91%d", g_repo.ahead);
	if (g_repo.behind) s += fmt ("  \xE2\x86\x93%d", g_repo.behind);
	return s;
}
static void work (const Str &say, std::function<bool ()> f, std::function<void ()> then)
{
	if (s_job.busy ()) { status (TR ("git travaille encore.")); return; }
	s_read.wait ();
	s_what = f; s_then = then;
	s_job.start ([] { g_repo.stop = &s_job.stop; s_ok = s_what (); g_repo.stop = 0; });
	s_job.say (say);
	status (say);
	source_dirty ();
}
static void trouble ()
{
	Repo &r = g_repo;
	if (r.why == GW_STOP) { status (TR ("Arrêté.")); return; }
	if (r.why == GW_AUTH)
	{
		std::vector<Field> f (3);
		f[0].kind = 4; f[0].label = "Ce dépôt demande un nom et un mot de passe. Pour GitHub, le mot de passe est un jeton d'accès (Settings, Developer settings).";
		f[1].label = "Nom"; f[1].value = r.user;
		f[2].label = "Mot de passe ou jeton"; f[2].kind = 1;
		if (!form ("Code source", f, "Continuer")) return;
		r.user = f[1].value; r.pass = f[2].value;
		work (TR ("Nouvel essai..."), std::function<bool ()> (s_what), std::function<void ()> (s_then));
		return;
	}
	const char *t = r.why == GW_NOGIT ? "git n'est pas installé : le paquet « git » est dans Logiciels." : r.why == GW_NOTFOUND ? "Ce dépôt n'existe pas, ou il est privé." : r.why == GW_NET ? "Le serveur ne répond pas." :
		r.why == GW_CONFLICT ? "Les mêmes lignes ont changé ici et sur le serveur : rien n'a été fusionné. Réglez cela dans un terminal (git pull)." :
		r.why == GW_REFUSED ? "Le serveur a des commits que vous n'avez pas : tirez d'abord." : "git n'a pas pu le faire.";
	tell ("Code source", Str (TR (t)) + (r.detail.empty () ? "" : "\n\n" + r.detail));
}
static void files_moved () { docs_look (); srv_reload (); }
static void commit ()
{
	Str m = trim ((const char *) ui_w_get_text (s_message));
	Strs f;
	for (const Diff &d : g_repo.changes) if (!s_off.count (d.rel)) { f.push_back (d.rel); if (!d.from.empty ()) f.push_back (d.from); }
	if (g_repo.changes.empty ()) { status (TR ("Rien n'a changé depuis le dernier commit.")); return; }
	if (f.empty ()) { status (TR ("Cochez au moins un fichier.")); return; }
	if (m.empty ()) { status (TR ("Écrivez d'abord ce que ce commit change.")); ui_w_focus (s_message); return; }
	if (!save_all ()) return;
	work (TR ("Commit..."), [f, m] { return g_repo.commit (f, m); }, [] { ui_w_set_text (s_message, (long) ""); s_off.clear (); status (TR ("Le commit est fait.")); });
}
static bool ready ()							// un depot : sinon le proposer
{
	if (!g_repo.git) { g_repo.why = GW_NOGIT; g_repo.detail.clear (); trouble (); return false; }
	if (g_repo.repo) return true;
	if (sure ("Code source", TR ("Ce site n'a pas de dépôt git. En créer un ?\n\nIl garde l'histoire de chaque fichier, et permet de l'envoyer sur GitHub ou un autre serveur.")))
		work (TR ("Création du dépôt..."), [] { return g_repo.create (); }, [] { status (TR ("Le dépôt est créé.")); open_page (DK_SOURCE, "Code source"); });
	return false;
}
static bool has_server ()
{
	if (!g_repo.url.empty ()) return true;
	Str u;
	if (!ask ("Code source", "Adresse du dépôt sur le serveur, ou « nom/dépôt » sur GitHub :", u) || trim (u).empty ()) return false;
	g_repo.root = g.site.root;
	if (!g_repo.connect (repo_url (trim (u)))) { trouble (); return false; }
	g_repo.url = repo_url (trim (u));
	return true;
}
static void show (const Diff &d) { Str o; if (d.binary) { status (TR ("Un fichier binaire : pas de différences à montrer.")); return; } if (g_repo.diff (d, o)) open_diff (base_name (d.rel) + " : " + TR ("changements"), o); }
static void revert (const Diff &d)
{
	if (!sure ("Annuler les changements", fmt (TR (d.what == 'A' ? "« %s » est nouveau : l'annuler le supprime." : "Rendre à « %s » son texte du dernier commit ? Vos changements seront perdus."), d.rel.c_str ()))) return;
	if (d.what == 'A') { ::remove (g.site.path (d.rel).c_str ()); files_moved (); return; }
	for (auto &x : g.docs) if (x->rel == d.rel) x->code.saved ();
	if (!g_repo.undo (d)) trouble ();
	files_moved ();
}
void source_command (int id)
{
	if (s_job.busy ()) { status (TR ("git travaille encore.")); return; }
	if (id == M_SOURCEREAD) { source_read (); return; }
	if (!ready ()) return;
	switch (id)
	{
	case M_SOURCE: s_history = false; s_scroll.pos = 0; open_page (DK_SOURCE, "Code source"); break;
	case M_HISTORY: s_log.clear (); g_repo.log (s_log); s_history = true; s_scroll.pos = 0; open_page (DK_SOURCE, "Code source"); break;
	case M_COMMIT: s_history = false; { bool there = g.doc () && g.doc ()->kind == DK_SOURCE; open_page (DK_SOURCE, "Code source"); if (there) commit (); else ui_w_focus (s_message); } break;
	case M_REVERT:
	{
		Str rel = s_sel;
		if (Doc *d = g.code ()) rel = d->rel;
		for (const Diff &d : std::vector<Diff> (g_repo.changes)) if (d.rel == rel) { revert (d); return; }
		status (TR ("Choisissez un fichier changé dans « Code source »."));
		break;
	}
	case M_BRANCH:
	{
		Strs t;
		for (const Str &b : g_repo.branches) t.push_back (b == g_repo.branch ? "!" + b : b);
		t.push_back ("-"); t.push_back ("Nouvelle branche...");
		int r = popup (0, std::min (120, (int) ui.w / 4), (int) g_rib.height (), t);
		if (r == (int) t.size () - 1) { later ([] { source_command (M_NEWBRANCH); }); break; }
		if (r < 0 || r >= (int) g_repo.branches.size () || !save_all ()) break;
		Str b = g_repo.branches[(size_t) r];
		work (b, [b] { return g_repo.switch_to (b, false); }, [b] { files_moved (); status (Str (TR ("Branche :")) + " " + b); });
		break;
	}
	case M_NEWBRANCH:
	{
		Str b;
		if (!ask ("Nouvelle branche", "Son nom :", b) || trim (b).empty ()) break;
		b = trim (b);
		work (b, [b] { return g_repo.switch_to (b, true); }, [b] { status (Str (TR ("Branche :")) + " " + b); });
		break;
	}
	case M_PUSH: if (has_server ()) work (TR ("Envoi des commits..."), [] { return g_repo.push (); }, [] { status (TR ("Les commits sont sur le serveur.")); }); break;
	case M_PULL: if (save_all () && has_server ()) work (TR ("Réception des commits..."), [] { return g_repo.pull (); }, [] { files_moved (); status (TR ("À jour avec le serveur.")); }); break;
	}
}
void source_tick ()
{
	if (s_job.ended ())
	{
		auto then = s_then;
		if (s_ok) { if (then) then (); } else trouble ();
		if (!s_job.busy ()) source_read ();
		redraw_all ();
	}
	if (s_job.busy ()) return;
	if (s_read.ended ())
	{
		if (s_next.root == g.site.root) { bool had = g_repo.repo; g_repo = s_next; if (had != g_repo.repo) layout_all (); pane_dirty (); source_dirty (); site_dirty (); ribbon_state (); }
		if (s_again) { s_again = false; source_read (); }
	}
}
void source_closed () { s_job.stop = true; s_job.wait (); s_read.wait (); g_repo = Repo (); s_off.clear (); s_log.clear (); s_sel.clear (); }

enum { RH = 30 };
static int top () { return s_history || !g_repo.repo ? 56 : 104; }
static void paint (long, long w, long h)
{
	s_hots.clear ();
	ui_fill (0, 0, w, h, jet (TJ_SURFACE));
	const Repo &r = g_repo;
	int T = top (), y = T - s_scroll.pos, W = (int) w;
	if (s_history)
	{
		s_scroll.set ((int) s_log.size () * 46 + 12, (int) h - T);
		for (const Commit &c : s_log)
		{
			if (y + 46 >= T && y <= h)
			{
				ui_vp_disc (28 * 16, (y + 23) * 16, 72, jet (TJ_ACCENT));
				ui_fill (27, y, 2, 46, ui_mix (jet (TJ_SURFACE), jet (TJ_ACCENT), 100));
				text (c.text, 48, y + 20, jet (TJ_TEXT1), 13, 0, W - 70);
				text (c.id + "   " + c.who + "   " + c.when, 48, y + 37, jet (TJ_TEXT3), 12, 0, W - 70);
			}
			y += 46;
		}
	}
	else
	{
		s_scroll.set ((int) r.changes.size () * RH + 12, (int) h - T);
		for (const Diff &d : r.changes)
		{
			if (y + RH < T || y > h) { y += RH; continue; }
			bool on = !s_off.count (d.rel), hot = s_hots.hover (0, y, W, RH), sel = d.rel == s_sel;
			if (hot || sel) ui_fill (0, y, W, RH, sel ? ui_mix (jet (TJ_SURFACE), jet (TJ_ACCENT), 36) : jet (TJ_HOVER));
			if (on) { ui_rbox (20, y + 7, 16, 16, 4, jet (TJ_ACCENT), jet (TJ_ACCENT)); glyph ("glyph-tb-check", 21, y + 8, 14, 0xFFFFFF & ui_ink (jet (TJ_ACCENT))); }
			else box (20, y + 7, 16, 16, 4, jet (TJ_SURFACE), jet (TJ_LINE_STRONG));
			text (Str (1, d.what), 50, y + 20, tone (d.what == 'A' ? TJ_SUCCESS : d.what == 'D' || d.what == 'U' ? TJ_DANGER : TJ_WARNING), 13, F_BOLD ());
			int tw = text (d.rel, 74, y + 20, jet (TJ_TEXT1), 13, 0, W - 260);
			if (!d.from.empty ()) text ("(" + d.from + ")", 74 + tw + 10, y + 20, jet (TJ_TEXT3), 12, 0, std::max (10, W - 280 - tw));
			if (!d.binary) { Str m = "\xE2\x88\x92" + num (d.minus), p = "+" + num (d.plus); int mw = text_w (m, 12); text (m, W - 24 - mw, y + 20, tone (TJ_DANGER), 12); text (p, W - 34 - mw - text_w (p, 12), y + 20, tone (TJ_SUCCESS), 12); }
			Diff k = d;
			s_hots.add (44, y, W - 44, RH, [k] { s_sel = k.rel; show (k); }, [k] {
				s_sel = k.rel;
				int q = popup (g_sourceView, s_hots.mx, s_hots.my, { "Voir les différences", k.what == 'D' ? "!Ouvrir" : "Ouvrir", "-", "Annuler les changements..." });
				if (q == 0) show (k); else if (q == 1 && k.what != 'D') open_file (k.rel); else if (q == 3) revert (k);
			}, TR ("Voir les différences"));
			s_hots.add (0, y, 44, RH, [k] { if (!s_off.erase (k.rel)) s_off.insert (k.rel); });
			y += RH;
		}
	}
	ui_fill (0, 0, w, T, jet (TJ_SURFACE));
	for (Hot &z : s_hots.v) if (z.y < T) { int cut = T - z.y; z.y += cut; z.h -= cut; }
	Str t = !r.git ? Str (TR ("git n'est pas installé")) : !r.repo ? Str (TR ("Pas de dépôt")) : r.branch;
	int tw = text (t, 20, 36, jet (TJ_TEXT1), 18, F_BOLD (), W / 2), bx = W - 20;
	Str sub = s_job.busy () ? s_job.what () : s_history ? Str (TR ("Les derniers commits")) : r.changes.empty () ? Str (TR ("Rien n'a changé depuis le dernier commit.")) : fmt (TR ("%d changement(s)"), (int) r.changes.size ());
	if (!s_job.busy () && (r.ahead || r.behind)) sub += "   " + fmt (TR ("%d à pousser, %d à tirer"), r.ahead, r.behind);
	auto right = [&] (const char *l, std::function<void ()> f, int kind, const char *gl) { int bw = text_w (TR (l), 13) + 24 + (gl ? 22 : 0); bx -= bw; s_hots.button (bx, 16, TR (l), f, kind, gl); bx -= 8; };
	if (r.repo)
	{
		if (s_job.busy ()) right ("Arrêter", [] { s_job.stop = true; }, 0, 0);
		else { right ("Pousser", [] { source_command (M_PUSH); }, r.ahead ? 1 : 0, "glyph-tb-export"); right ("Tirer", [] { source_command (M_PULL); }, 0, "glyph-tb-import"); right (s_history ? "Changements" : "Historique", [] { source_command (s_history ? M_SOURCE : M_HISTORY); }, 0, 0); }
	}
	else if (r.git) right ("Créer un dépôt", [] { source_command (M_SOURCE); }, 1, 0);
	text (sub, 20 + tw + 16, 36, jet (TJ_TEXT2), 13, 0, std::max (10, bx - tw - 50));
	if (T > 60) { Str c = TR ("Valider"); s_hots.button (W - 20 - text_w (c, 13) - 24, 58, c, commit, r.ahead ? 0 : 1, 0, s_job.busy () || r.changes.empty ()); }
	ui_fill (0, T - 1, w, 1, jet (TJ_LINE));
	s_scroll.paint (W - 13, T + 2, 12, (int) h - T - 4);
}
static long mouse (long v, long k, long x, long y, long i) { if (s_scroll.mouse (k, (int) x, (int) y, (int) (i >> 8) & 0xFF)) source_dirty (); else s_hots.mouse (v, k, x, y, i); return 0; }
static long wheel (long, long n) { s_scroll.pos -= (int) n * RH * 2; s_scroll.clamp (); source_dirty (); return 0; }
void source_init ()
{
	g_sourceView = ui_view (0, 0, 10, 10, 0);
	ui_view_on (g_sourceView, (long) paint, (long) mouse, 0, (long) wheel);
	s_message = ui_textbox (0, 0, 10, 30, 0);
	ui_textbox_hint (s_message, (long) TR ("Ce que ce commit change"));
	ui_w_set_parent (s_message, g_sourceView);
}
void source_place (int x, int y, int w, int h)
{
	s_w = w;
	view_place (g_sourceView, x, y, w, h);
	put_on (s_message, g_sourceView, 20, 57, std::max (60, w - 40 - text_w (TR ("Valider"), 13) - 34), 30);
}
void source_show (bool on) { s_on = on; ui_w_show (g_sourceView, on); ui_w_show (s_message, on && !s_history && g_repo.repo); }
bool source_event (long w, long code) { if (w != s_message) return false; if (code == UN_ACTIVATE) later (commit); return true; }
