//
// reportview.cpp -- l'espace « Rapports » : lire toutes les pages du site, dire ce qui ne va pas et comment le corriger
//
#include "ui.h"
#include <algorithm>
#include <map>

long g_reportView;
int g_reportCat = -1;
static std::vector<Report> s_list;
static int s_cur = -1, s_sel = -1;
static bool s_show[3] = { true, true, true };
static Job s_job;
static Report s_new;
static Site s_site;
static Hots s_hots;
static Scroll s_scroll;
struct Row { int rule; std::vector<int> at; };				// une remarque et ses endroits
static std::vector<Row> s_rows;
static int s_open = -1;							// la remarque depliee (sa regle)
void report_dirty () { ui_view_dirty (g_reportView); }
std::vector<Report> &report_list () { return s_list; }
int report_current () { return s_cur; }
static Report *cur () { return s_cur >= 0 && s_cur < (int) s_list.size () ? &s_list[(size_t) s_cur] : 0; }
static bool local (const Report &r) { return begins (r.base, "http://localhost") || begins (r.base, "http://127.0.0.1"); }

static void rows ()
{
	s_rows.clear ();
	Report *r = cur ();
	if (!r) return;
	std::map<int, size_t> at;
	for (size_t i = 0; i < r->found.size (); i++)
	{
		const Finding &f = r->found[i];
		const Rule &u = RULES[f.rule];
		if (!s_show[u.level] || (g_reportCat >= 0 && u.cat != g_reportCat)) continue;
		if (!at.count (f.rule)) { at[f.rule] = s_rows.size (); s_rows.push_back ({ f.rule, {} }); }
		s_rows[at[f.rule]].at.push_back ((int) i);
	}
	std::stable_sort (s_rows.begin (), s_rows.end (), [] (const Row &a, const Row &b) { int x = RULES[a.rule].level, y = RULES[b.rule].level; return x != y ? x < y : a.at.size () > b.at.size (); });
}
void report_pick (int i)
{
	s_cur = i;
	if (Report *r = cur ()) if (r->found.empty () && !r->file.empty ()) { Str f = r->file; load_report (f, *r); r->file = f; }
	s_open = s_sel = -1;
	s_scroll.pos = 0;
	report_dirty ();
	pane_dirty ();
}
void report_open ()
{
	if (!g.site.open () || s_job.busy ()) return;
	Str was = cur () ? cur ()->file : Str ();
	s_list = old_reports (g.site.root);
	int k = s_list.empty () ? -1 : 0;
	for (size_t i = 0; i < s_list.size (); i++) if (s_list[i].file == was) k = (int) i;
	report_pick (k);
}
void report_closed () { s_job.stop = true; s_job.wait (); s_list.clear (); s_rows.clear (); s_cur = -1; s_new = Report (); g_reportCat = -1; }
void report_run (const Str &url)
{
	if (s_job.busy ()) return;
	if (g.space != SP_REPORT) go_space (SP_REPORT);
	s_new = Report ();
	if (url.empty ())
	{
		if (!save_all () || !srv_wait ()) return;
		s_site = g.site;
		Str base = fmt ("http://localhost:%d/", srv_port ());
		s_job.start ([base] { read_site (s_site, base, s_job, s_new); });
	}
	else s_job.start ([url] { read_web (url, s_job, s_new); });
	report_dirty ();
	redraw_all ();
}
void report_tick ()
{
	static int done = -1;
	if (s_job.busy ()) { srv_poll (); if (done != s_job.done) { done = s_job.done; report_dirty (); } return; }
	if (!s_job.ended ()) return;
	if (s_new.error && !s_new.pages) { tell ("Rapport", s_new.error == NE_HOST ? TR ("Cette adresse n'existe pas.") : s_new.error == NE_STOP ? TR ("Arrêté.") : TR ("Ce site ne répond pas.")); redraw_all (); return; }
	if (!save_report (g.site.root, s_new)) status (TR ("Le rapport n'a pas pu être enregistré."));
	s_list.insert (s_list.begin (), s_new);
	if (s_list.size () > 30) s_list.resize (30);
	g_reportCat = -1;
	report_pick (0);
	site_dirty ();
	redraw_all ();
}
static void go (const Finding &f)
{
	Report *r = cur ();
	if (!r) return;
	if (local (*r) || !has (f.page, "://")) { if (g.site.file (f.page)) open_file (f.page, std::max (0, f.line), f.col); else status (Str (TR ("Ce fichier n'existe plus :")) + " " + f.page); }
	else open_url (f.page);
}
void report_menu (int i, int x, int y)
{
	int r = popup (g_pane, x, y, { "Ouvrir", "Supprimer" });
	if (r == 0) report_pick (i);
	else if (r == 1 && i < (int) s_list.size ()) { drop_report (s_list[(size_t) i].file); s_list.erase (s_list.begin () + i); report_pick (s_list.empty () ? -1 : 0); }
}
void report_command (int id)
{
	Report *r = cur ();
	switch (id)
	{
	case M_REPORTWEB: { Str u = g_sync.set.url.empty () ? Str ("https://") : g_sync.set.url; if (ask ("Rapport d'un site en ligne", "Son adresse :", u) && trim (u).size () > 8) { u = trim (u); if (!has (u, "://")) u = "https://" + u; report_run (u); } break; }
	case M_RERR: s_show[0] = !s_show[0]; break;
	case M_RWARN: s_show[1] = !s_show[1]; break;
	case M_RNOTE: s_show[2] = !s_show[2]; break;
	case M_RGO: if (r && s_sel >= 0 && s_sel < (int) r->found.size ()) { Finding f = r->found[(size_t) s_sel]; go (f); } else status (TR ("Choisissez une remarque.")); break;
	case M_RCSV:
	{
		if (!r) break;
		static const char *const L[] = { "Erreur", "Avertissement", "Conseil" };
		Str o = csv_line ({ TR ("Gravité"), TR ("Catégorie"), TR ("Remarque"), TR ("Page"), TR ("Ligne"), TR ("Que faire") });
		for (const Finding &f : r->found) { const Rule &u = RULES[f.rule]; o += csv_line ({ TR (L[u.level]), TR (cat_name (u.cat)), fmt (TR (u.text), f.a.c_str (), f.b.c_str ()), f.page, f.line < 0 ? Str () : num (f.line + 1), TR (u.how) }); }
		char p[1024] = "";
		if (ui_file_save ((long) "HOME:/", (long) (g.name + "-report.csv").c_str (), (long) p, sizeof p) == 1) status (write_all (p, o) ? Str (TR ("Exporté :")) + " " + p : Str (TR ("Le fichier n'a pas pu être écrit.")));
		break;
	}
	}
	for (int i = 0; i < 3; i++) g_rib.set_on (M_RERR + i, s_show[i]);
	redraw_all ();
}
static Str general (const Rule &u)					// le texte de la regle, sans son exemple
{
	Str t = TR (u.text);
	return replaced (replaced (t, "<%s>", "<...>"), "%s", "...");
}
static void paint (long, long w, long h)
{
	s_hots.clear ();
	ui_fill (0, 0, w, h, jet (TJ_SURFACE));
	Report *r = cur ();
	const int W = (int) w;
	int y = 24 - s_scroll.pos;
	if (s_job.busy ())
	{
		text (TR ("Lecture du site..."), 28, 48, jet (TJ_TEXT1), 22, F_BOLD ());
		int tot = s_job.total, done = s_job.done, bw = std::min (W - 56, 420);
		ui_rbox (28, 68, bw, 8, 4, jet (TJ_SUNKEN), jet (TJ_SUNKEN));
		if (tot && done) ui_rbox (28, 68, std::max (8, bw * std::min (done, tot) / tot), 8, 4, jet (TJ_ACCENT), jet (TJ_ACCENT));
		text (s_job.what (), 28, 100, jet (TJ_TEXT2), 13, 0, W - 56);
		s_hots.button (28, 116, TR ("Arrêter"), [] { s_job.stop = true; });
		return;
	}
	if (!r)
	{
		text (TR ("Rapports"), 28, 48, jet (TJ_TEXT1), 22, F_BOLD ());
		int k = wrapped (TR ("WebStudio lit chaque page comme un visiteur : les liens cassés, le HTML mal fermé, ce qui gêne un lecteur d'écran, un moteur de recherche ou un téléphone. Chaque remarque dit pourquoi, comment corriger, et mène à la ligne."), 28, 62, std::min (W - 56, 640), jet (TJ_TEXT2), 13);
		s_hots.button (28, 78 + k, TR ("Nouveau rapport"), [] { report_run (); }, 1, "glyph-tb-report");
		return;
	}
	rows ();
	text (local (*r) ? g.name : r->base, 28, y + 22, jet (TJ_TEXT1), 22, F_BOLD (), W - 60);
	text (fmt (TR ("%s, %d pages, %d liens, %s, %d ms"), r->when.substr (0, 16).c_str (), r->pages, r->links, size_text (r->bytes).c_str (), r->ms) + (r->stopped ? Str ("  ") + TR ("(arrêté avant la fin)") : Str ()), 28, y + 44, jet (TJ_TEXT2), 13, 0, W - 60);
	y += 64;
	static const char *const N[] = { "erreurs", "avertissements", "conseils" };
	static const int C[] = { TJ_DANGER, TJ_WARNING, TJ_ACCENT };
	int x = 28;
	for (int i = 0; i < 3; i++)
	{
		Str n = num (r->count (i, g_reportCat)), l = TR (N[i]);
		int bw = text_w (n, 24, F_BOLD ()) + text_w (l, 13) + 44;
		bool hot = s_hots.hover (x, y, bw, 46);
		box (x, y, bw, 46, 8, hot ? jet (TJ_HOVER) : jet (TJ_RAISED), jet (TJ_LINE));
		ui_rbox (x + 10, y + 11, 4, 24, 2, jet (s_show[i] ? C[i] : TJ_LINE_STRONG), jet (s_show[i] ? C[i] : TJ_LINE_STRONG));
		int nw = text (n, x + 22, y + 32, jet (s_show[i] ? TJ_TEXT1 : TJ_TEXT3), 24, F_BOLD ());
		text (l, x + 30 + nw, y + 30, jet (s_show[i] ? TJ_TEXT2 : TJ_TEXT3), 13);
		s_hots.add (x, y, bw, 46, [i] { report_command (M_RERR + i); });
		x += bw + 10;
	}
	y += 66;
	if (s_rows.empty ()) { text (r->found.empty () ? TR ("Aucune remarque : tout va bien.") : TR ("Rien à montrer avec ces filtres."), 28, y + 20, jet (TJ_TEXT1), 14); y += 40; }
	for (const Row &q : s_rows)
	{
		const Rule &u = RULES[q.rule];
		bool open = s_open == q.rule;
		int k = q.rule;
		if (y > -40 && y < h)
		{
			if (s_hots.hover (16, y, W - 40, 34)) ui_rbox (16, y, W - 40, 34, 7, jet (TJ_HOVER), jet (TJ_HOVER));
			chevron (30, y + 17, open, jet (TJ_TEXT2));
			ui_vp_disc (50 * 16, (y + 17) * 16, 72, jet (C[u.level]));
			Str n = num ((long long) q.at.size ()), cat = TR (cat_name (u.cat));
			const Finding &one = r->found[(size_t) q.at[0]];
			text (q.at.size () == 1 ? fmt (TR (u.text), one.a.c_str (), one.b.c_str ()) : general (u), 66, y + 22, jet (TJ_TEXT1), 14, open ? F_BOLD () : 0, W - 280);
			text (n, W - 40 - text_w (n, 13, F_BOLD ()), y + 22, jet (TJ_TEXT1), 13, F_BOLD ());
			text (cat, W - 90 - text_w (cat, 12), y + 22, jet (TJ_TEXT3), 12);
			s_hots.add (16, y, W - 40, 34, [k] { s_open = s_open == k ? -1 : k; });
		}
		y += 34;
		if (!open) continue;
		y += 4;
		y += wrapped (TR (u.why), 66, y, W - 110, jet (TJ_TEXT2), 13) + 6;
		y += wrapped (TR (u.how), 66, y, W - 110, jet (TJ_TEXT1), 13) + 10;
		int shown = 0;
		for (int i : q.at)
		{
			if (++shown > 300) { text (fmt (TR ("... et %d autres"), (int) q.at.size () - 300), 66, y + 18, jet (TJ_TEXT3), 12); y += 26; break; }
			const Finding f = r->found[(size_t) i];
			if (y > -30 && y < h)
			{
				if (i == s_sel || s_hots.hover (60, y, W - 90, 26)) { unsigned c = i == s_sel ? ui_mix (jet (TJ_SURFACE), jet (TJ_ACCENT), 40) : jet (TJ_HOVER); ui_rbox (60, y, W - 90, 26, 6, c, c); }
				Str p = f.page + (f.line >= 0 ? ":" + num (f.line + 1) : Str ());
				int pw = text (p, 68, y + 18, accent (), 13, 0, (W - 120) / 2);
				text (fmt (TR (u.text), f.a.c_str (), f.b.c_str ()), 68 + pw + 16, y + 18, jet (TJ_TEXT2), 13, 0, W - 120 - pw);
				s_hots.add (60, y, W - 90, 26, [i, f] { s_sel = i; go (f); });
			}
			y += 26;
		}
		y += 12;
	}
	s_scroll.set (y + s_scroll.pos + 24, (int) h);
	s_scroll.paint (W - 13, 2, 12, (int) h - 4);
}
static long mouse (long v, long k, long x, long y, long i) { if (s_scroll.mouse (k, (int) x, (int) y, (int) (i >> 8) & 0xFF)) report_dirty (); else s_hots.mouse (v, k, x, y, i); return 0; }
static long wheel (long, long n) { s_scroll.pos -= (int) n * 60; s_scroll.clamp (); report_dirty (); return 0; }
void report_init () { g_reportView = ui_view (0, 0, 10, 10, 0); ui_view_on (g_reportView, (long) paint, (long) mouse, 0, (long) wheel); for (int i = 0; i < 3; i++) g_rib.set_on (M_RERR + i, true); }
