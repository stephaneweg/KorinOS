//
// main.cpp -- Folio, the notebook of Korin OS's office suite (the class of OneNote): notebooks, groups of sections,
// sections, pages and subpages; a page is a free surface of note containers (page.h) written as you type
// (store.h). The window is the one validated on 29/11/2026 (docs/DESIGN-CARNET.md, layout B): a light ribbon (tabs,
// then the tools of the tab), the notebooks' pane (256 px), the pages of the section (320 px), the page, a status bar.
//
//     folio [notebook.folio]
//
// Build: sh tools/office/build.sh folio (PC), or under Korin OS: pibuild app /src/apps/folio folio.
//
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "secure.h"
#include "sheetobj.h"
#include "diagobj.h"
#include "export.h"
#include "templates.h"

using namespace fo;
using namespace wr;

static const char *APP = "folio";

// ---- the window's parts --------------------------------------------------------------------------------------------
enum { RIB1 = 40, NAV1_W = 256, NAV2_W = 320, STATUS_H = 24, SECHEAD_H = 52, CAP_W = 112 };
static int RIB2 = 44;
static long g_bSide, g_search, g_tabs, g_saved;
static long g_tools[3];				// the tools of each tab (Accueil, Insertion, Affichage)
static long g_nav1, g_nav1Head, g_nav1Foot;
static long g_secHead, g_pageAdd, g_nav2;
static long g_status;
static bool g_navShown = true;
static bool g_pocketOnce;			// (the drawer closed the first time the pocket layout is taken)
static int g_tab;

// Accueil's tools
static long b_undo, b_redo, b_paste, b_cut, b_copy, g_style, b_bold, b_italic, b_under, b_strike, g_color, g_hilite, b_clearf,
            b_bullets, b_numbers, b_outdent, b_indent, b_todo, b_important, b_question, g_tagMenu, b_secure, b_tagsum;
// Insertion's
static long b_newPage, b_subPage, b_tpl, b_textTable, b_diagram, b_date, b_time, b_dateTime, b_link, b_image, b_file, b_table;
// Affichage's
static long b_navToggle;

// ---- the notebooks open --------------------------------------------------------------------------------------------
static std::vector<Notebook *> g_nbs;
static int g_nb = -1, g_sec = -1, g_pg = -1;	// the section and page shown (indices)
static std::vector<std::string> g_closedNb;	// (folded notebooks, by path)

// The rows of the notebooks' pane.
enum { NR_NOTEBOOK, NR_GROUP, NR_SECTION, NR_TRASH };
// What the page view shows: the page, one of its versions, a page (or a section) of the recycle bin.
enum { VM_PAGE, VM_VERSION, VM_TRASH };
static int g_mode = VM_PAGE;
static bool g_trashShown;			// the pages' list shows the recycle bin of the notebook g_nb
static std::vector<TrashEntry> g_trash;
static int g_trashSel = -1;
static long long g_versionAt;			// the version shown (seconds)
static std::string g_bannerBuf;
struct NavRow { int kind, nb, sec; std::string group; };
static std::vector<NavRow> g_rows;

// The search's results (shown in place of the pages' list), and its words.
struct Hit { int nb, sec; std::string pid, title, snippet; };
static std::vector<Hit> g_hits;
static bool g_searching;
static std::string g_query;

static unsigned g_savedAt;			// (seconds of the last write, for the status bar)
static unsigned g_lastChanges = ~0u;

// ---- helpers ------------------------------------------------------------------------------------------------------
static Notebook *cur_nb () { return g_nb >= 0 && g_nb < (int) g_nbs.size () ? g_nbs[(size_t) g_nb] : 0; }
static Section *cur_sec () { Notebook *nb = cur_nb (); return nb && g_sec >= 0 && g_sec < (int) nb->secs.size () ? &nb->secs[(size_t) g_sec] : 0; }
static unsigned sec_color (unsigned c) { return doc_color (c); }
static unsigned accent_ink () { return s_jet[TJ_ACCENT_INK / 4] & 0xFFFFFF; }
static std::string fmt (const char *f, const char *a) { char t[512]; snprintf (t, sizeof t, f, a); return t; }

// The docs of the page as they are (the box edited: its document back in the box for the time of fn).
template <class F> static void with_docs (F fn)
{
	Box *a = g_act;
	if (a) std::swap (g_doc, a->doc);
	fn ();
	if (a) std::swap (g_doc, a->doc);
	s_layDoc = 0;
}
static std::string page_title_text ()
{
	std::string t;
	if (!g_page) return t;
	with_docs ([&] { t = doc_plain (g_page->boxes[0]->doc); });
	size_t nl = t.find ('\n');
	if (nl != std::string::npos) t.resize (nl);
	return t;
}

// ---- writing ------------------------------------------------------------------------------------------------------
static void status_dirty () { if (g_status) ui_view_dirty (g_status); }
static void show_saved ()
{
	const char *t = g_page && g_page->dirty ? TR ("Modifié") : TR ("Enregistré");
	ui_w_set_text (g_saved, (long) t);
	status_dirty ();
}
static void sync_title ()
{
	Section *s = cur_sec ();
	if (!g_page || !s || g_pg < 0 || g_pg >= (int) s->pages.size ()) return;
	std::string t = page_title_text ();
	PageRef &r = s->pages[(size_t) g_pg];
	if (t == r.title) return;
	r.title = t;
	section_save (*cur_nb (), *s);
	if (!g_searching) ui_list_set (g_nav2, g_pg, (long) (t.empty () ? TR ("Sans titre") : t.c_str ()));
	ui_view_dirty (g_secHead);
}
static void save_page ()
{
	if (!g_page || !g_page->dirty || g_page->readOnly) return;
	Section *vs = cur_sec ();
	if (!g_versionTaken && vs) { version_take (*cur_nb (), *vs, g_page->id); g_versionTaken = true; }	// (its state before this visit)
	bool ok = false;
	with_docs ([&] { ok = page_save (*g_page); });
	if (ok)
	{
		g_savedAt = (unsigned) time (0);
		Section *s = cur_sec ();
		if (s && g_pg >= 0 && g_pg < (int) s->pages.size ()) s->pages[(size_t) g_pg].mtime = (long long) g_savedAt;
	}
	sync_title ();
	show_saved ();
}
static void on_page_change () { show_saved (); }
// Letters' hook: the selection or the text of the box edited changed.
static void refresh_tools ();
static void on_edit ()
{
	if (g_doc.changes != g_lastChanges)
	{
		g_lastChanges = g_doc.changes;
		if (g_act) { page_touch (); if (g_act->title) sync_title (); }
	}
	refresh_tools ();
}

// ---- the notebooks' pane -----------------------------------------------------------------------------------------
static bool nb_folded (const Notebook *nb) { for (const std::string &p : g_closedNb) if (p == nb->path) return true; return false; }
static bool group_folded (const Notebook *nb, const std::string &g) { for (const std::string &x : nb->closedGroups) if (x == g) return true; return false; }

static void nav1_fill ()
{
	g_rows.clear ();
	ui_list_clear (g_nav1);
	int selRow = -1;
	for (size_t n = 0; n < g_nbs.size (); n++)
	{
		Notebook *nb = g_nbs[n];
		g_rows.push_back ({ NR_NOTEBOOK, (int) n, -1, "" });
		ui_list_add (g_nav1, (long) nb->name.c_str (), (long) g_rows.size () - 1);
		if (nb_folded (nb)) continue;
		std::string group;
		for (size_t s = 0; s < nb->secs.size (); s++)
		{
			const Section &sec = nb->secs[s];
			if (sec.group != group)
			{
				group = sec.group;
				if (!group.empty ()) { g_rows.push_back ({ NR_GROUP, (int) n, (int) s, group }); ui_list_add (g_nav1, (long) group.c_str (), (long) g_rows.size () - 1); }
			}
			if (!group.empty () && group_folded (nb, group)) continue;
			g_rows.push_back ({ NR_SECTION, (int) n, (int) s, sec.group });
			ui_list_add (g_nav1, (long) sec.name.c_str (), (long) g_rows.size () - 1);
			if ((int) n == g_nb && (int) s == g_sec && !g_trashShown) selRow = (int) g_rows.size () - 1;
		}
		g_rows.push_back ({ NR_TRASH, (int) n, -1, "" });			// (the notebook's recycle bin, last)
		ui_list_add (g_nav1, (long) TR ("Corbeille"), (long) g_rows.size () - 1);
		if ((int) n == g_nb && g_trashShown) selRow = (int) g_rows.size () - 1;
	}
	ui_w_set_value (g_nav1, selRow);
	ui_w_draw (g_nav1);
}

static long nav1_cell (long, long row, long, long x0, long y0, long w0, long h0, long sel)
{
	if (row < 0 || row >= (long) g_rows.size ()) return 0;
	const NavRow &r = g_rows[(size_t) row];
	int x = (int) x0, y = (int) y0, w = (int) w0, h = (int) h0, base = y + h / 2 + 5;
	unsigned ink = sel ? accent_ink () : jet (J_TEXTE1);
	Notebook *nb = g_nbs[(size_t) r.nb];
	if (r.kind == NR_TRASH)						// (a bin: its body, its lid)
	{
		unsigned c = sel ? ink : jet (J_TEXTE3);
		ui_fill (x + 27, y + h / 2 - 5, 9, 10, c); ui_fill (x + 28, y + h / 2 - 4, 7, 8, sel ? jet (J_ACCENT) : jet (J_CREUX));
		ui_fill (x + 25, y + h / 2 - 7, 13, 1, c); ui_fill (x + 29, y + h / 2 - 9, 5, 2, c);
		ui_text_fit ((long) TR ("Corbeille"), x + 44, base, sel ? ink : jet (J_TEXTE2), 14, (long) ui.font, w - 52);
		return 1;
	}
	if (r.kind == NR_NOTEBOOK)
	{
		ui_text ((long) (nb_folded (nb) ? "\xE2\x96\xB8" : "\xE2\x96\xBE"), x + 6, base, sel ? ink : jet (J_TEXTE3), 13, (long) ui.font, 0);
		unsigned c = sec_color (nb->color);
		ui_rbox (x + 22, y + h / 2 - 8, 14, 16, 3, c, c);
		ui_fill (x + 25, y + h / 2 - 8, 1, 16, jet (J_CREUX));
		ui_text_fit ((long) nb->name.c_str (), x + 44, base, ink, 14, (long) ui.font_b, w - 52);
		return 1;
	}
	int ind = r.group.empty () ? 0 : 18;
	if (r.kind == NR_GROUP)
	{
		ui_text ((long) (group_folded (nb, r.group) ? "\xE2\x96\xB8" : "\xE2\x96\xBE"), x + 6, base, sel ? ink : jet (J_TEXTE3), 13, (long) ui.font, 0);
		ui_text ((long) "\xF0\x9F\x97\x80", x + 22, base, sel ? ink : jet (J_TEXTE2), 14, (long) ui.font, 0);
		ui_text_fit ((long) r.group.c_str (), x + 44, base, ink, 14, (long) ui.font, w - 52);
		return 1;
	}
	const Section &s = nb->secs[(size_t) r.sec];
	unsigned c = sec_color (s.color);
	ui_rbox (x + ind + 25, y + h / 2 - 5, 10, 10, 3, c, c);
	bool cur = r.nb == g_nb && r.sec == g_sec;
	ui_text_fit ((long) s.name.c_str (), x + ind + 44, base, ink, 14, (long) (cur ? ui.font_b : ui.font), w - ind - 52);
	return 1;
}

// ---- the pages' list -----------------------------------------------------------------------------------------------
static void nav2_fill ()
{
	ui_list_clear (g_nav2);
	if (g_trashShown && cur_nb ())
	{
		g_trash = trash_list (*cur_nb ());
		for (size_t i = 0; i < g_trash.size (); i++) ui_list_add (g_nav2, (long) g_trash[i].title.c_str (), (long) i);
		ui_w_set_value (g_nav2, g_trashSel);
	}
	else if (g_searching)
	{
		for (size_t i = 0; i < g_hits.size (); i++) ui_list_add (g_nav2, (long) g_hits[i].title.c_str (), (long) i);
		ui_w_set_value (g_nav2, -1);
	}
	else if (Section *s = cur_sec ())
	{
		section_load (*cur_nb (), *s);
		for (size_t i = 0; i < s->pages.size (); i++)
			ui_list_add (g_nav2, (long) (s->pages[i].title.empty () ? TR ("Sans titre") : s->pages[i].title.c_str ()), (long) i);
		ui_w_set_value (g_nav2, g_pg);
	}
	ui_w_draw (g_nav2);
	ui_view_dirty (g_secHead);
}
static void short_date (long long t, char *o, int cap)
{
	if (!t) { o[0] = 0; return; }
	time_t tt = (time_t) t; struct tm tm; gmtime_r (&tt, &tm);
	snprintf (o, (size_t) cap, "%02d/%02d", tm.tm_mday, tm.tm_mon + 1);
}
static long nav2_cell (long, long row, long, long x0, long y0, long w0, long h0, long sel)
{
	int x = (int) x0, y = (int) y0, w = (int) w0, h = (int) h0;
	unsigned ink = sel ? accent_ink () : jet (J_TEXTE1), dim = sel ? accent_ink () : jet (J_TEXTE3);
	if (g_trashShown)
	{
		if (row < 0 || row >= (long) g_trash.size ()) return 0;
		const TrashEntry &e = g_trash[(size_t) row];
		std::string t = e.section ? fmt (TR ("Section « %s »"), e.title.c_str ()) : e.title.empty () ? std::string (TR ("Sans titre")) : e.title;
		int base = y + h / 2 + 5;
		ui_text_fit ((long) t.c_str (), x + 12, base, ink, 14, (long) ui.font, w - 12 - 56);
		long long left = (long long) TRASH_DAYS - ((long long) time (0) - e.when) / 86400;
		char d[16]; snprintf (d, sizeof d, TR ("%lld j"), left < 0 ? 0 : left);
		ui_text ((long) d, x + w - 46, base, dim, 12, (long) ui.font, 0);
		return 1;
	}
	if (g_searching)
	{
		if (row < 0 || row >= (long) g_hits.size ()) return 0;
		const Hit &hit = g_hits[(size_t) row];				// (one row: the page, then the words found around)
		int base = y + h / 2 + 5, tw = (w - 24) * 11 / 20;
		int x2 = (int) ui_text_fit ((long) hit.title.c_str (), x + 12, base, ink, 13, (long) ui.font_b, tw);
		ui_text_fit ((long) hit.snippet.c_str (), x2 + 8, base, dim, 12, (long) ui.font, x + w - 8 - x2 - 8);
		return 1;
	}
	Section *s = cur_sec ();
	if (!s || row < 0 || row >= (long) s->pages.size ()) return 0;
	const PageRef &p = s->pages[(size_t) row];
	int ind = p.level ? 22 : 0, base = y + h / 2 + 5;
	char d[16]; short_date (p.mtime, d, sizeof d);
	ui_text_fit ((long) (p.title.empty () ? TR ("Sans titre") : p.title.c_str ()), x + 12 + ind, base, p.title.empty () ? dim : ink, 14,
	             (long) (row == g_pg ? ui.font_b : ui.font), w - 12 - ind - 56);
	ui_text ((long) d, x + w - 50, base, dim, 12, (long) ui.font, 0);
	return 1;
}
static void sechead_paint (long, long w, long h)
{
	Section *s = cur_sec ();
	unsigned c = s ? sec_color (s->color) : jet (J_LIGNE);
	ui_fill (0, 0, w, h, g_searching ? jet (J_FACE) : ui_mix (jet (J_FACE), c, 28));
	ui_fill (0, h - 1, w, 1, jet (J_LIGNE));
	if (g_trashShown)
	{
		ui_fill (0, 0, w, h - 1, jet (J_FACE));
		ui_text ((long) TR ("Corbeille"), 18, 24, jet (J_TEXTE1), 16, (long) ui.font_b, 0);
		char t[96]; snprintf (t, sizeof t, TR ("Les pages y restent %d jours"), (int) TRASH_DAYS);
		ui_text ((long) t, 18, 43, jet (J_TEXTE2), 12, (long) ui.font, 0);
		return;
	}
	if (g_searching)
	{
		char t[96]; snprintf (t, sizeof t, g_hits.size () == 1 ? TR ("Résultats : 1 page") : TR ("Résultats : %d pages"), (int) g_hits.size ());
		ui_text ((long) t, 18, 24, jet (J_TEXTE1), 16, (long) ui.font_b, 0);
		ui_text_fit ((long) g_query.c_str (), 18, 43, jet (J_TEXTE2), 12, (long) ui.font, (int) w - 30);
		return;
	}
	if (!s) return;
	ui_fill (0, 0, 4, h, c);
	ui_text_fit ((long) s->name.c_str (), 18, 24, jet (J_TEXTE1), 16, (long) ui.font_b, (int) w - 30);
	char t[96]; snprintf (t, sizeof t, s->pages.size () == 1 ? TR ("1 page") : TR ("%d pages"), (int) s->pages.size ());
	ui_text ((long) t, 18, 43, jet (J_TEXTE2), 12, (long) ui.font, 0);
}

// ---- the pane's head (« Carnets », +) and foot (+ Section) ----------------------------------------------------------
static void nav1head_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (J_CREUX));
	ui_text ((long) TR ("Carnets"), 16, 23, jet (J_TEXTE2), 12, (long) ui.font_b, 0);
	ui_text ((long) "+", (int) w - 28, 24, jet (J_TEXTE2), 18, (long) ui.font, 0);
}
static void new_notebook ();
static void new_section (bool group);
static long nav1head_mouse (long, long kind, long x, long, long)
{
	if (kind == 2 && x >= NAV1_W - 44) new_notebook ();
	ui_cursor (x >= NAV1_W - 44 ? UC_HAND : UC_ARROW);
	return 0;
}
static void nav1foot_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (J_CREUX));
	ui_fill (0, 0, w, 1, jet (J_LIGNE));
	ui_text ((long) "+", 20, 30, jet (J_TEXTE2), 18, (long) ui.font, 0);
	ui_text ((long) TR ("Section"), 40, 29, jet (J_TEXTE1), 14, (long) ui.font, 0);
	(void) h;
}
static long nav1foot_mouse (long, long kind, long x, long, long)
{
	if (kind == 2 && x < 140) new_section (false);
	ui_cursor (x < 140 ? UC_HAND : UC_ARROW);
	return 0;
}

// ---- the status bar -------------------------------------------------------------------------------------------------
static void status_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (J_FACE));
	ui_fill (0, 0, w, 1, jet (J_LIGNE));
	char t[128];
	if (g_page && g_page->dirty) snprintf (t, sizeof t, "%s", TR ("Modifié"));
	else if (g_savedAt) { time_t tt = (time_t) g_savedAt; struct tm tm; gmtime_r (&tt, &tm); snprintf (t, sizeof t, TR ("Enregistré à %02d:%02d"), tm.tm_hour, tm.tm_min); }
	else snprintf (t, sizeof t, "%s", g_nbs.empty () ? TR ("Aucun carnet") : TR ("Enregistré"));
	ui_text ((long) t, 12, 17, jet (J_TEXTE2), 12, (long) ui.font, 0);
	std::string path;
	if (Notebook *nb = cur_nb ())
	{
		path = nb->name;
		if (g_trashShown) path += " \xE2\x80\xBA " + std::string (TR ("Corbeille"));
		else if (Section *s = cur_sec ())
		{
			if (!s->group.empty ()) path += " \xE2\x80\xBA " + s->group;
			path += " \xE2\x80\xBA " + s->name;
			if (g_page) { std::string tt = page_title_text (); path += " \xE2\x80\xBA " + (tt.empty () ? std::string (TR ("Sans titre")) : tt); }
		}
	}
	ui_text_fit ((long) path.c_str (), 200, 17, jet (J_TEXTE3), 12, (long) ui.font, (int) w - 520);
	int shown = secure_shown_seconds ();
	SheetObj *so = g_obj && g_obj->kind == BK_SHEET && g_obj->ext ? (SheetObj *) g_obj->ext : 0;
	if (so && so->r >= 0 && shown < 0)				// (a table's cell chosen: its name and what it holds)
	{
		char nm[16]; ss::cell_name (so->r, so->c, nm);
		ss::Buf e; ss::Sheet *sh = sheet_of (so);
		ss::cell_edit_text (so->book, sh, sh->cells.get (so->r, so->c), e);
		std::string line = std::string (nm) + "   " + (so->editing ? so->edit : std::string (e.str ()));
		int tw = wmin ((int) ui_text_width ((long) line.c_str (), 12, (long) ui.font), (int) w / 2);
		ui_text_fit ((long) line.c_str (), (int) w - 24 - tw, 17, jet (J_TEXTE1), 12, (long) ui.font, tw + 2);
	}
	else if (shown >= 0)
	{
		snprintf (t, sizeof t, TR ("Texte protégé affiché : %d s"), shown);
		int tw = (int) ui_text_width ((long) t, 12, (long) ui.font);
		ui_text ((long) t, (int) w - 24 - tw, 17, jet (J_ACCENT), 12, (long) ui.font_b, 0);
	}
	else if (g_page)
	{
		int todo = 0;
		with_docs ([&] { for (Box *b : g_page->boxes) for (int i = 0; i < b->doc.n; i++) { unsigned char tg = b->doc.p[i]->pf.tag; if ((tg & 0x7F) == TAG_TODO && !(tg & 0x80)) todo++; } });
		if (todo)
		{
			snprintf (t, sizeof t, todo == 1 ? TR ("1 tâche non cochée sur cette page") : TR ("%d tâches non cochées sur cette page"), todo);
			int tw = (int) ui_text_width ((long) t, 12, (long) ui.font);
			ui_text ((long) t, (int) w - 24 - tw, 17, jet (J_TEXTE2), 12, (long) ui.font, 0);
		}
	}
	(void) h;
}

// ---- the tools' state -------------------------------------------------------------------------------------------------
static void refresh_tools ()
{
	bool ed = g_act != 0;
	long all[] = { b_bold, b_italic, b_under, b_strike, b_clearf, b_bullets, b_numbers, b_outdent, b_indent, b_todo, b_important, b_question, g_style, g_color, g_hilite, g_tagMenu, b_secure };
	for (long w : all) ui_w_enable (w, ed);
	if (!ed) { status_dirty (); return; }
	CharFmt f = caret_fmt ();
	ui_w_set_value (b_bold, (f.flags & CF_BOLD) != 0);
	ui_w_set_value (b_italic, (f.flags & CF_ITALIC) != 0);
	ui_w_set_value (b_under, (f.flags & CF_UNDER) != 0);
	ui_w_set_value (b_strike, (f.flags & CF_STRIKE) != 0);
	const Para *q = g_doc.p[g_caret.p];
	ui_w_set_value (b_bullets, q->pf.list == LS_BULLET);
	ui_w_set_value (b_numbers, q->pf.list == LS_NUMBER);
	int tg = q->pf.tag & 0x7F;
	ui_w_set_value (b_todo, tg == TAG_TODO);
	ui_w_set_value (b_important, tg == TAG_IMPORTANT);
	ui_w_set_value (b_question, tg == TAG_QUESTION);
	static const int STYLE_ROW[] = { 0, 1, 2, 3, 0, 0, 4, 5 };
	ui_w_set_value (g_style, q->pf.style < 8 ? STYLE_ROW[q->pf.style] : 0);
	status_dirty ();
}

// ---- moving around ------------------------------------------------------------------------------------------------
static void banner_off () { g_bannerText = 0; g_bannerButtons[0] = g_bannerButtons[1] = g_bannerButtons[2] = 0; g_mode = VM_PAGE; }
static void show_page_at (int pg)
{
	mask_all ();
	save_page ();
	banner_off ();
	g_trashShown = false;
	g_versionTaken = false;
	Page *old = g_page;
	page_show (0);
	page_free (old);
	g_pg = -1;
	Section *s = cur_sec ();
	if (!s) { g_emptyText = g_nbs.empty () ? 0 : TR ("Cette section n'a pas de page. Fichier › Nouvelle page (Ctrl+N)."); nav2_fill (); refresh_tools (); return; }
	section_load (*cur_nb (), *s);
	if (pg >= (int) s->pages.size ()) pg = (int) s->pages.size () - 1;
	if (pg < 0) { g_emptyText = TR ("Cette section n'a pas de page. Fichier › Nouvelle page (Ctrl+N)."); nav2_fill (); refresh_tools (); return; }
	Page *p = page_load (cur_nb (), g_sec, s->pages[(size_t) pg].id);
	if (!p) p = page_new (cur_nb (), g_sec), snprintf (p->id, sizeof p->id, "%s", s->pages[(size_t) pg].id);
	g_pg = pg;
	page_show (p);
	if (!g_searching) ui_w_set_value (g_nav2, g_pg);
	ui_w_draw (g_nav2);
	refresh_tools ();
	show_saved ();
}
static void select_section (int nb, int sec, int pg = 0)
{
	save_page ();
	g_nb = nb; g_sec = sec;
	g_searching = false;
	nav1_fill ();
	nav2_fill ();
	show_page_at (pg);
}

// ---- pages ----------------------------------------------------------------------------------------------------------
static void drawer_close ();
// A new page after the one shown (sub: its subpage), made from template tpl ("": the section's default template, if any).
static void new_page (bool sub, const std::string &tpl = "", int color = -1, int rules = -1)
{
	Section *s = cur_sec ();
	if (!s) return;
	save_page ();
	Page *p = tpl_make (cur_nb (), g_sec, tpl.empty () ? s->tpl : tpl, color, rules);
	if (!p) p = page_new (cur_nb (), g_sec);
	PageRef r; snprintf (r.id, sizeof r.id, "%s", p->id); r.level = 0; r.mtime = p->created;
	r.title = doc_plain (p->boxes[0]->doc);
	if (r.title.find ('\n') != std::string::npos) r.title.resize (r.title.find ('\n'));
	int at = g_pg < 0 ? (int) s->pages.size () : g_pg + 1;
	if (g_pg >= 0)
	{
		r.level = sub ? 1 : s->pages[(size_t) g_pg].level;
		while (!sub && at < (int) s->pages.size () && s->pages[(size_t) at].level > 0) at++;	// (after the page's subpages)
	}
	s->pages.insert (s->pages.begin () + at, r);
	page_save (*p);
	section_save (*cur_nb (), *s);
	page_free (p);
	g_searching = false;
	nav2_fill ();
	show_page_at (at);
	drawer_close ();
	if (g_page)
	{
		act_enter (g_page->boxes[0]);
		g_caret = g_anchor = mkpos (0, g_doc.p[0]->len);		// (a template's title: typed after)
		wake (); ui_w_focus (g_pview);
	}
}
static void delete_page ()
{
	Section *s = cur_sec ();
	if (!s || g_pg < 0 || !g_page) return;
	std::string t = page_title_text ();
	std::string q = fmt (TR ("Supprimer la page « %s » ?"), t.empty () ? TR ("Sans titre") : t.c_str ());
	if (ui_message ((long) TR ("Supprimer la page"), (long) q.c_str (), UM_YESNO) != 1) return;
	std::string file = page_file (*cur_nb (), *s, s->pages[(size_t) g_pg].id);
	Page *old = g_page;
	page_show (0);
	page_free (old);
	make_dirs (trash_dir (*cur_nb ()));					// (the notebook's recycle bin: 60 days)
	TrashEntry te; te.section = false; te.id = s->pages[(size_t) g_pg].id; te.sec = s->id; te.title = t; te.when = (long long) time (0); te.level = s->pages[(size_t) g_pg].level;
	if (rename (file.c_str (), (trash_dir (*cur_nb ()) + "/" + te.id + ".xml").c_str ()) == 0) trash_note (*cur_nb (), te);
	int pg = g_pg;
	s->pages.erase (s->pages.begin () + pg);
	if (pg < (int) s->pages.size () && pg == 0) s->pages[0].level = 0;
	section_save (*cur_nb (), *s);
	g_pg = -1;
	nav2_fill ();
	show_page_at (pg > 0 ? pg - 1 : 0);
}
static void page_level (int dir)
{
	Section *s = cur_sec ();
	if (!s || g_pg <= 0) return;
	s->pages[(size_t) g_pg].level = dir > 0 ? 1 : 0;
	section_save (*cur_nb (), *s);
	nav2_fill ();
}
static void page_move (int dir)
{
	Section *s = cur_sec ();
	if (!s || g_pg < 0) return;
	int to = g_pg + dir;
	if (to < 0 || to >= (int) s->pages.size ()) return;
	std::swap (s->pages[(size_t) g_pg], s->pages[(size_t) to]);
	s->pages[0].level = 0;
	g_pg = to;
	section_save (*cur_nb (), *s);
	nav2_fill ();
}

// ---- sections and notebooks -------------------------------------------------------------------------------------------
static bool ask (const char *title, const char *question, std::string &io)
{
	char b[200]; snprintf (b, sizeof b, "%s", io.c_str ());
	if (ui_ask ((long) title, (long) question, (long) b, sizeof b) != 1) return false;
	io = b;
	while (!io.empty () && io.back () == ' ') io.pop_back ();
	return !io.empty ();
}
static void new_section (bool group)
{
	Notebook *nb = cur_nb ();
	if (!nb) return;
	std::string name = group ? TR ("Nouveau groupe") : TR ("Nouvelle section");
	if (!ask (group ? TR ("Nouveau groupe de sections") : TR ("Nouvelle section"), TR ("Nom :"), name)) return;
	Section s;
	new_id (s.id);
	s.name = group ? std::string (TR ("Nouvelle section")) : name;
	s.color = SECTION_COLORS[nb->secs.size () % 12];
	s.loaded = true;
	int at = (int) nb->secs.size ();
	if (g_sec >= 0 && !group) { s.group = nb->secs[(size_t) g_sec].group; at = g_sec + 1; }
	if (group) s.group = name;
	nb->secs.insert (nb->secs.begin () + at, s);
	notebook_save (*nb);
	section_save (*nb, nb->secs[(size_t) at]);
	select_section (g_nb, at);
	new_page (false);
}
static void rename_section ()
{
	Section *s = cur_sec ();
	if (!s) return;
	std::string n = s->name;
	if (!ask (TR ("Renommer la section"), TR ("Nom :"), n)) return;
	s->name = n;
	notebook_save (*cur_nb ());
	nav1_fill (); ui_view_dirty (g_secHead); status_dirty ();
}
static void section_color ()
{
	Section *s = cur_sec ();
	if (!s) return;
	static const char *const NAMES[12] = { "Bleu", "Sarcelle", "Vert", "Olive", "Jaune", "Orange", "Rouge", "Rose", "Violet", "Lavande", "Brun", "Gris" };
	char items[400]; int n = 0;
	for (int i = 0; i < 12; i++) { const char *t = TR (NAMES[i]); size_t l = strlen (t); memcpy (items + n, t, l + 1); n += (int) l + 1; }
	items[n] = 0;
	long k = ui_popup_local (NAV1_W - 40, RIB1 + RIB2 + 60, (long) items, 180);
	if (k < 0 || k >= 12) return;
	s->color = SECTION_COLORS[k];
	notebook_save (*cur_nb ());
	nav1_fill (); ui_view_dirty (g_secHead);
}
static void delete_section ()
{
	Notebook *nb = cur_nb (); Section *s = cur_sec ();
	if (!s) return;
	std::string q = fmt (TR ("Supprimer la section « %s » et ses pages ?"), s->name.c_str ());
	if (ui_message ((long) TR ("Supprimer la section"), (long) q.c_str (), UM_YESNO) != 1) return;
	save_page ();
	Page *old = g_page; page_show (0); page_free (old);
	make_dirs (trash_dir (*nb));
	TrashEntry te; te.section = true; te.id = s->id; char col[12]; snprintf (col, sizeof col, "%06X", s->color & 0xFFFFFF); te.sec = col;
	te.title = s->name; te.when = (long long) time (0); te.level = 0;
	if (rename (sec_dir (*nb, *s).c_str (), (trash_dir (*nb) + "/s" + s->id).c_str ()) == 0) trash_note (*nb, te);
	nb->secs.erase (nb->secs.begin () + g_sec);
	notebook_save (*nb);
	select_section (g_nb, nb->secs.empty () ? -1 : wmax (0, g_sec - 1));
}
static void open_notebook (const std::string &path, bool select)
{
	for (size_t i = 0; i < g_nbs.size (); i++) if (g_nbs[i]->path == path) { if (select) select_section ((int) i, g_nbs[i]->secs.empty () ? -1 : 0); return; }
	Notebook *nb = notebook_load (path);
	if (!nb) { ui_message ((long) TR ("Ouvrir un carnet"), (long) TR ("Ce dossier n'est pas un carnet de Folio."), UM_OK); return; }
	notebook_lock (*nb);
	trash_purge (*nb);				// (what is 60 days in the bin, versions 30 days old: gone)
	versions_purge (*nb);
	g_nbs.push_back (nb);
	open_list_write (g_nbs);
	if (select) select_section ((int) g_nbs.size () - 1, nb->secs.empty () ? -1 : 0);
	else nav1_fill ();
}
static void new_notebook ()
{
	long d = ui_dialog_begin (520, 330, (long) TR ("Nouveau carnet"));
	dlg_title (TR ("Nouveau carnet"));
	ui_label (20, 52, 300, 20, (long) TR ("Nom"), ULB_DIM);
	long name = ui_textbox (20, 74, 480, 32, 0);
	ui_w_set_text (name, (long) (g_nbs.empty () ? TR ("Mon carnet") : TR ("Nouveau carnet")));
	ui_label (20, 118, 300, 20, (long) TR ("Couleur"), ULB_DIM);
	long color = ui_dropdown (20, 140, 220, 32, (long) TR ("Bleu|Sarcelle|Vert|Olive|Jaune|Orange|Rouge|Rose|Violet|Lavande|Brun|Gris"));
	ui_w_set_value (color, (long) (g_nbs.size () % 12));
	ui_label (20, 184, 300, 20, (long) TR ("Emplacement"), ULB_DIM);
	long r1 = ui_radio (20, 206, 480, 24, (long) TR ("Mon dossier (HOME:/documents/folio)"), 1);
	long r2 = ui_radio (20, 232, 480, 24, (long) TR ("Autre dossier…"), 1);
	ui_w_set_value (r1, 1);
	long e = ui_dialog_button (d, 0, (long) TR ("Créer le carnet"), 1, UB_DEFAULT, 520 - 20);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	ui_w_focus (name);
	s_dlgFields[0] = name; s_dlgFields[1] = s_dlgFields[2] = s_dlgFields[3] = 0;
	long r = ui_dialog_run (d, (long) dlg_fn, 0);
	std::string nm = (const char *) ui_w_get_text (name);
	int ci = (int) ui_w_get_value (color);
	bool other = ui_w_get_value (r2) != 0;
	ui_dialog_end (d);
	if (r != 1 || nm.empty ()) return;
	std::string dir = folio_root ();
	if (other)
	{
		char b[512];
		if (ui_folder_choose ((long) "HOME:/", (long) b, sizeof b) != 1) return;
		dir = b;
	}
	make_dirs (dir);
	Notebook *nb = notebook_create (dir, nm, SECTION_COLORS[wclamp (ci, 0, 11)], TR ("Notes rapides"));
	if (!nb) { ui_message ((long) TR ("Nouveau carnet"), (long) TR ("Le carnet n'a pas pu être écrit."), UM_OK); return; }
	std::string path = nb->path;
	delete nb;
	open_notebook (path, true);
	new_page (false);
}
static void open_notebook_dialog ()
{
	char b[512];
	make_dirs (folio_root ());
	if (ui_folder_choose ((long) folio_root ().c_str (), (long) b, sizeof b) != 1) return;
	open_notebook (b, true);
}
static void close_notebook ()
{
	Notebook *nb = cur_nb ();
	if (!nb) return;
	save_page ();
	Page *old = g_page; page_show (0); page_free (old);
	notebook_unlock (*nb);
	g_nbs.erase (g_nbs.begin () + g_nb);
	delete nb;
	open_list_write (g_nbs);
	if (g_nbs.empty ()) { g_nb = g_sec = g_pg = -1; g_emptyText = TR ("Aucun carnet ouvert. Fichier › Nouveau carnet… ou Ouvrir un carnet… (Ctrl+O)."); nav1_fill (); nav2_fill (); show_page_at (-1); }
	else select_section (0, g_nbs[0]->secs.empty () ? -1 : 0);
}

// ---- search in every notebook open (Ctrl+E) -------------------------------------------------------------------------
// A letter without its accent, in lower case (« Réunion » is found by « reunion »).
static unsigned fold_cp (unsigned c)
{
	if (c < 128) return (unsigned) lower ((int) c);
	static const char *const A = "\xE0\xE1\xE2\xE3\xE4\xE5\xC0\xC1\xC2\xC3\xC4\xC5";
	if (c == 0xE7 || c == 0xC7) return 'c';
	if ((c >= 0xE8 && c <= 0xEB) || (c >= 0xC8 && c <= 0xCB)) return 'e';
	if ((c >= 0xEC && c <= 0xEF) || (c >= 0xCC && c <= 0xCF)) return 'i';
	if ((c >= 0xF2 && c <= 0xF6) || (c >= 0xD2 && c <= 0xD6)) return 'o';
	if ((c >= 0xF9 && c <= 0xFC) || (c >= 0xD9 && c <= 0xDC)) return 'u';
	for (int i = 0; A[i]; i++) if ((unsigned char) A[i] == c) return 'a';
	if (c == 0x153 || c == 0x152) return 'o';
	return c;
}
static std::vector<unsigned> folded (const std::string &s)
{
	std::vector<unsigned> v;
	unsigned *u = new unsigned[s.size () + 1];
	int n = utf8_cps (s, u, (int) s.size () + 1);
	for (int i = 0; i < n; i++) v.push_back (fold_cp (u[i]));
	delete[] u;
	return v;
}
// The text of a page file (its runs' text, the tags and entities gone), and its title.
static std::string file_text (const std::string &path, std::string &title)
{
	int n = 0;
	char *b = read_all (path, &n);
	std::string out;
	if (!b) return out;
	{
		Xml x (b, n);
		bool inTitle = false, inT = false;			// (only the runs' text: not the file's blanks between elements)
		for (int e; (e = x.next ()) != DKX_EOF; )
		{
			if (e == DKX_START && x.is ("Title")) inTitle = true;
			else if (e == DKX_END && x.is ("Title")) inTitle = false;
			else if (e == DKX_START && x.is ("T")) inT = !x.empty ();
			else if (e == DKX_END && x.is ("T")) inT = false;
			else if (e == DKX_END && x.is ("OE")) out += ' ';
			else if (e == DKX_TEXT && inT) { std::string t = x.text (); out += t; if (inTitle) title += t; }
		}
	}
	delete[] b;
	return out;
}
static void search (const std::string &q)
{
	save_page ();
	g_query = q;
	g_hits.clear ();
	std::vector<unsigned> k = folded (q);
	if (k.empty ()) { g_searching = false; nav2_fill (); return; }
	for (size_t n = 0; n < g_nbs.size (); n++)
		for (size_t s = 0; s < g_nbs[n]->secs.size (); s++)
		{
			Section &sec = g_nbs[n]->secs[s];
			section_load (*g_nbs[n], sec);
			for (const PageRef &p : sec.pages)
			{
				std::string title, t = file_text (page_file (*g_nbs[n], sec, p.id), title);
				std::vector<unsigned> f = folded (t);
				size_t at = std::string::npos;
				for (size_t i = 0; i + k.size () <= f.size () && at == std::string::npos; i++)
				{
					size_t j = 0;
					while (j < k.size () && f[i + j] == k[j]) j++;
					if (j == k.size ()) at = i;
				}
				if (at == std::string::npos) continue;
				// the snippet: the words around (code points back to UTF-8)
				unsigned *u = new unsigned[t.size () + 1];
				int m = utf8_cps (t, u, (int) t.size () + 1);
				int a = wmax (0, (int) at - 8), e = wmin (m, (int) at + (int) k.size () + 60);
				std::string snip = a > 0 ? "\xE2\x80\xA6" : "";
				for (int i = a; i < e; i++) { char c8[8]; int l = tf_utf8 (u[i] == 0x0B ? ' ' : u[i], c8); snip.append (c8, (size_t) l); }
				delete[] u;
				g_hits.push_back ({ (int) n, (int) s, p.id, title.empty () ? std::string (TR ("Sans titre")) : title, snip });
			}
		}
	g_searching = true;
	nav2_fill ();
}
static void open_hit (int i)
{
	if (i < 0 || i >= (int) g_hits.size ()) return;
	Hit h = g_hits[(size_t) i];
	save_page ();
	g_nb = h.nb; g_sec = h.sec;
	Section *s = cur_sec ();
	section_load (*cur_nb (), *s);
	int pg = 0;
	for (size_t k = 0; k < s->pages.size (); k++) if (h.pid == s->pages[k].id) pg = (int) k;
	nav1_fill ();
	show_page_at (pg);
	ui_view_dirty (g_secHead);
}
static void end_search ()
{
	if (!g_searching) return;
	g_searching = false;
	ui_w_set_text (g_search, (long) "");
	nav2_fill ();
	ui_w_set_value (g_nav2, g_pg);
}

// ---- inserting text ---------------------------------------------------------------------------------------------------
static void insert_text (const std::string &s)
{
	if (!g_act) return;
	unsigned *u = new unsigned[s.size () + 1];
	int n = utf8_cps (s, u, (int) s.size () + 1);
	ed_type (u, n);
	delete[] u;
	wake ();
}
static void insert_date (bool date, bool hour)
{
	time_t tt = time (0); struct tm tm; gmtime_r (&tt, &tm);
	char t[64] = "";
	if (date) snprintf (t, sizeof t, "%02d/%02d/%04d", tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900);
	if (hour) snprintf (t + strlen (t), sizeof t - strlen (t), "%s%02d:%02d", date ? " " : "", tm.tm_hour, tm.tm_min);
	insert_text (t);
}
static void insert_link ()
{
	if (!g_act) return;
	std::string u = "https://";
	if (!ask (TR ("Lien"), TR ("Adresse (un clic l'ouvrira dans Jet) :"), u)) return;
	insert_text (u + " ");
}

// ---- the clipboard: files, images, text ----------------------------------------------------------------------------
static void paste (bool plain)
{
	if (!g_page) return;
	if (!plain)
	{
		{
			static const char XD[] = "x-diagram\0";			// (shapes copied in Diagram, a diagram copied in Folio: a diagram)
			long rk = 0, dn = uikit_call3 ((long (*) ()) ui_clip_take, (long) XD, 0, 0, 0, &rk, 0);
			if (dn > 0)
			{
				std::string d ((size_t) dn, '\0');
				long got = uikit_call3 ((long (*) ()) ui_clip_take, (long) XD, (long) &d[0], dn, 0, &rk, 0);
				if (got > 0) { d.resize ((size_t) got); int x, y; insert_point (&x, &y); act_leave (); diag_add (&d, x, y); }
				wake ();
				return;
			}
		}
		static const char XS[] = "x-sheet\0";				// (a block copied in Sheet: a table that computes)
		long rank = 0, xn = uikit_call3 ((long (*) ()) ui_clip_take, (long) XS, 0, 0, 0, &rank, 0);
		if (xn > 0)
		{
			char *d = new char[(size_t) xn];
			long got = uikit_call3 ((long (*) ()) ui_clip_take, (long) XS, (long) d, xn, 0, &rank, 0);
			if (got > 0) { int x, y; insert_point (&x, &y); sheet_add (d, (size_t) got, x, y); }
			delete[] d;
			wake ();
			return;
		}
		enum { CAP = 32 << 10 };
		char *f = new char[CAP];
		long n = ui_clip_get_files ((long) f, CAP - 1);
		if (n > 0) { f[n] = 0; paths_add (f, -1, -1); delete[] f; wake (); return; }	// (files copied in Files: attached)
		delete[] f;
		long ih = 0, bytes = 0, iw = uikit_call3 ((long (*) ()) ui_clip_get_image, 0, 0, 0, 0, &ih, &bytes);
		if (iw > 0 && ih > 0 && bytes >= iw * ih * 4)						// (an image: a PNG in the notebook)
		{
			unsigned *px = new unsigned[(size_t) bytes / 4 + 1];
			long h2 = 0, b2 = 0, w2 = uikit_call3 ((long (*) ()) ui_clip_get_image, (long) px, bytes, 0, 0, &h2, &b2);
			if (w2 > 0 && h2 > 0)
			{
				for (long i = 0; i < w2 * h2; i++) px[i] |= 0xFF000000u;			// (the clipboard's pixels: opaque)
				unsigned len = 0;
				unsigned char *png = png_make (px, (int) w2, (int) h2, &len);
				if (png)
				{
					int x, y; insert_point (&x, &y);
					time_t tt = time (0); struct tm tm; gmtime_r (&tt, &tm);
					char nm[64]; snprintf (nm, sizeof nm, "image-%04d%02d%02d-%02d%02d%02d.png", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
					obj_add (png, len, nm, x, y, true);
					delete[] png;
				}
			}
			delete[] px;
			wake ();
			return;
		}
	}
	if (!g_act)								// (text with no box edited: a new one, where pasting goes)
	{
		int x, y; insert_point (&x, &y);
		Box *b = box_create (x, y);
		b->y = y;
		act_enter (b);
	}
	ed_paste (plain);
	wake ();
}
static void copy_object (bool cut)
{
	if (!g_obj || (g_obj->kind == BK_OTHER && !cut)) return;
	if (g_obj->kind == BK_OTHER) { obj_delete (); return; }			// (cut: deleted, nothing to copy)
	if (g_obj->kind == BK_SHEET) { sheet_copy (g_obj); if (cut) obj_delete (); return; }
	if (g_obj->kind == BK_DIAGRAM) { diag_copy (g_obj); if (cut) { diag_stop (g_obj); obj_delete (); } return; }
	std::string path = media_path (g_obj);
	if (g_obj->kind == BK_IMAGE && (image_load (g_obj), g_obj->px))
	{
		unsigned *px = new unsigned[(size_t) g_obj->iw * g_obj->ih];
		for (long i = 0; i < (long) g_obj->iw * g_obj->ih; i++) px[i] = g_obj->px[i] & 0xFFFFFF;
		ui_clip_set_image ((long) px, g_obj->iw, g_obj->ih);
		delete[] px;
	}
	else ui_clip_set_files ((long) path.c_str (), 0);		// (a file: pasted in Files, or on another page)
	if (cut) obj_delete ();
}
static void insert_file (bool image)
{
	if (!g_page) return;
	char b[1024];
	ui_file_filter (image ? (long) TR ("Images|*.png;*.jpg;*.jpeg;*.bmp|Tous les fichiers|*") : 0);
	long r = ui_file_open ((long) "HOME:/", (long) b, sizeof b);
	ui_file_filter (0);
	if (r != 1) return;
	paths_add (b, -1, -1);
	wake ();
}

// ---- links to pages: [[title]] --------------------------------------------------------------------------------
static std::string lower_str (const std::string &s) { std::vector<unsigned> f = folded (s); std::string o; for (unsigned c : f) { char u[8]; int n = tf_utf8 (c, u); o.append (u, (size_t) n); } return o; }
// The page of that title in the notebook (the section shown first); none: a new one in this section.
static void open_page_by_title (const std::string &title)
{
	Notebook *nb = cur_nb ();
	if (!nb || title.empty ()) return;
	std::string want = lower_str (title);
	for (int pass = 0; pass < 2; pass++)
		for (size_t s = 0; s < nb->secs.size (); s++)
		{
			if ((pass == 0) != ((int) s == g_sec)) continue;
			section_load (*nb, nb->secs[s]);
			for (size_t p = 0; p < nb->secs[s].pages.size (); p++)
				if (lower_str (nb->secs[s].pages[p].title) == want) { save_page (); g_nb = (int) (nb == cur_nb () ? g_nb : g_nb); g_sec = (int) s; g_searching = false; nav1_fill (); nav2_fill (); show_page_at ((int) p); return; }
		}
	Section *s = cur_sec ();
	if (!s) return;
	save_page ();
	Page *p = page_new (nb, g_sec);					// (a page that does not exist yet: made, its title given)
	Doc &d = p->boxes[0]->doc;
	unsigned *u = new unsigned[title.size () + 1];
	int n = utf8_cps (title, u, (int) title.size () + 1);
	para_insert (d.p[0], 0, u, n, d.p[0]->endCf);
	delete[] u;
	PageRef r; snprintf (r.id, sizeof r.id, "%s", p->id); r.level = 0; r.mtime = p->created; r.title = title;
	s->pages.push_back (r);
	page_save (*p);
	section_save (*nb, *s);
	page_free (p);
	nav2_fill ();
	show_page_at ((int) s->pages.size () - 1);
}
// « [[ » typed: the notebook's pages proposed (this section's first), the last line: a new page.
static bool wiki_choose (std::string &title)
{
	Notebook *nb = cur_nb ();
	if (!nb) return false;
	std::vector<std::string> titles;
	for (int pass = 0; pass < 2 && titles.size () < 18; pass++)
		for (size_t s = 0; s < nb->secs.size () && titles.size () < 18; s++)
		{
			if ((pass == 0) != ((int) s == g_sec)) continue;
			section_load (*nb, nb->secs[s]);
			for (const PageRef &p : nb->secs[s].pages) if (!p.title.empty () && titles.size () < 18) titles.push_back (p.title);
		}
	std::string items;
	for (const std::string &t : titles) { items += t; items += '\0'; }
	items += '-'; items += '\0'; items += TR ("Nouvelle page\xE2\x80\xA6"); items += '\0'; items += '\0';
	int cx = g_pvx + 200, cy = g_pvy + 200;
	if (g_act) { box_layout (g_act); const Para *q = g_doc.p[g_caret.p]; int l = line_of (q, g_caret.o); cx = g_pvx + g_act->x + ((para_dx64 (q) + x_of (q, g_caret.o)) >> 6); cy = g_pvy - g_sy + g_act->y + ((g_act->py[(size_t) g_caret.p] + q->ln[l].y64 + q->ln[l].h64) >> 6) + 4; }
	long k = ui_popup_local (cx, cy, (long) items.data (), 340);
	if (k >= 0 && k < (long) titles.size ()) { title = titles[(size_t) k]; return true; }
	if (k == (long) titles.size () + 1) return ask (TR ("Lien vers une page"), TR ("Titre de la page (cr\xC3\xA9\xC3\xA9" "e si elle n'existe pas) :"), title);
	return false;
}

// ---- the summary of the tags (the right pane) -------------------------------------------------------------------
enum { TAGSUM_W = 380 };
struct TagItem { int tag; bool done; std::string text, where; int nb, sec; std::string pid; };
static std::vector<TagItem> g_tagItems;
struct TagRow { int tag; int item; };				// item < 0: the heading of a tag
static std::vector<TagRow> g_tagRows;
static bool g_tagShown;
static long g_tagHead, g_tagScope, g_tagOpen, g_tagList, g_tagRefresh;

static void tagsum_scan ()
{
	save_page ();
	g_tagItems.clear ();
	int scope = (int) ui_w_get_value (g_tagScope);		// 0 this section, 1 this notebook, 2 every notebook
	for (size_t n = 0; n < g_nbs.size (); n++)
	{
		if (scope < 2 && (int) n != g_nb) continue;
		Notebook *nb = g_nbs[n];
		for (size_t s = 0; s < nb->secs.size (); s++)
		{
			if (scope == 0 && (int) s != g_sec) continue;
			Section &sec = nb->secs[s];
			section_load (*nb, sec);
			for (const PageRef &p : sec.pages)
			{
				int len = 0;
				char *b = read_all (page_file (*nb, sec, p.id), &len);
				if (!b) continue;
				{
					Xml x (b, len);
					int tag = 0; bool done = false, inT = false; std::string text;
					for (int e; (e = x.next ()) != DKX_EOF; )
					{
						if (e == DKX_START && x.is ("OE")) { tag = wclamp (x.num ("tag", 0), 0, 127); done = x.num ("done", 0) != 0; text.clear (); if (x.empty ()) tag = 0; }
						else if (e == DKX_START && x.is ("T")) inT = !x.empty ();
						else if (e == DKX_END && x.is ("T")) inT = false;
						else if (e == DKX_TEXT && inT && tag) text += x.text ();
						else if (e == DKX_END && x.is ("OE") && tag > 0 && tag < TAG_COUNT)
						{
							g_tagItems.push_back ({ tag, done, text, sec.name + " \xE2\x80\xBA " + (p.title.empty () ? std::string (TR ("Sans titre")) : p.title), (int) n, (int) s, p.id });
							tag = 0;
						}
					}
				}
				delete[] b;
			}
		}
	}
}
static void tagsum_fill ()
{
	bool open = ui_w_get_value (g_tagOpen) != 0;
	g_tagRows.clear ();
	ui_list_clear (g_tagList);
	for (int t = 1; t < TAG_COUNT; t++)
	{
		int count = 0;
		for (const TagItem &it : g_tagItems) if (it.tag == t && (!open || !it.done)) count++;
		if (!count) continue;
		g_tagRows.push_back ({ t, -1 });
		ui_list_add (g_tagList, (long) TR (TAG_NAMES[t]), -1);
		for (size_t i = 0; i < g_tagItems.size (); i++)
			if (g_tagItems[i].tag == t && (!open || !g_tagItems[i].done)) { g_tagRows.push_back ({ t, (int) i }); ui_list_add (g_tagList, (long) g_tagItems[i].text.c_str (), (long) i); }
	}
	ui_w_draw (g_tagList);
	ui_view_dirty (g_tagHead);
}
static long tagsum_cell (long, long row, long, long x0, long y0, long w0, long h0, long sel)
{
	if (row < 0 || row >= (long) g_tagRows.size ()) return 0;
	const TagRow &r = g_tagRows[(size_t) row];
	int x = (int) x0, y = (int) y0, w = (int) w0, h = (int) h0, base = y + h / 2 + 5;
	unsigned ink = sel ? accent_ink () : jet (J_TEXTE1);
	if (r.item < 0)
	{
		int n = 0; bool open = ui_w_get_value (g_tagOpen) != 0;
		for (const TagItem &it : g_tagItems) if (it.tag == r.tag && (!open || !it.done)) n++;
		char t[80]; snprintf (t, sizeof t, "%s (%d)", TR (TAG_NAMES[r.tag]), n);
		ui_text ((long) t, x + 12, base, sel ? ink : jet (J_TEXTE2), 13, (long) ui.font_b, 0);
		return 1;
	}
	const TagItem &it = g_tagItems[(size_t) r.item];
	draw_tag (it.tag, it.done, x + 10, y + h / 2 + 6);
	int x2 = (int) ui_text_fit ((long) (it.text.empty () ? "\xE2\x80\xA6" : it.text.c_str ()), x + 34, base, it.done ? jet (J_TEXTE3) : ink, 13, (long) ui.font, (w - 44) * 3 / 5);
	ui_text_fit ((long) it.where.c_str (), x2 + 10, base, sel ? ink : jet (J_TEXTE3), 12, (long) ui.font, x + w - 8 - x2 - 10);
	return 1;
}
static void tagsum_head_paint (long, long w, long h)
{
	ui_fill (0, 0, w, h, jet (J_FACE));
	ui_text ((long) TR ("R\xC3\xA9sum\xC3\xA9 des indicateurs"), 16, 26, jet (J_TEXTE1), 16, (long) ui.font_b, 0);
	ui_text ((long) "\xC3\x97", (int) w - 30, 27, jet (J_TEXTE2), 18, (long) ui.font, 0);
}
static void layout_window (int w, int h);
static long tagsum_head_mouse (long, long kind, long x, long, long)
{
	if (kind == 2 && x > TAGSUM_W - 44) { g_tagShown = false; layout_window ((int) ui.w, (int) ui.h); }
	return 0;
}
static void tagsum_toggle ()
{
	g_tagShown = !g_tagShown;
	if (g_tagShown) { tagsum_scan (); tagsum_fill (); }
	layout_window ((int) ui.w, (int) ui.h);
}
static void open_page_id (int nb, int sec, const std::string &pid)
{
	save_page ();
	g_nb = nb; g_sec = sec;
	Section *s = cur_sec ();
	if (!s) return;
	section_load (*cur_nb (), *s);
	int pg = 0;
	for (size_t k = 0; k < s->pages.size (); k++) if (pid == s->pages[k].id) pg = (int) k;
	g_searching = false;
	nav1_fill (); nav2_fill ();
	show_page_at (pg);
}

// ---- the recycle bin and the versions -----------------------------------------------------------------------------
static std::string day_text (long long t, bool hour)
{
	time_t tt = (time_t) t; struct tm tm; gmtime_r (&tt, &tm);
	char b[96];
	if (hour) snprintf (b, sizeof b, "%s %d %s %d, %02d:%02d", TR (DAYS_FR[tm.tm_wday]), tm.tm_mday, TR (MONTHS_FR[tm.tm_mon]), tm.tm_year + 1900, tm.tm_hour, tm.tm_min);
	else snprintf (b, sizeof b, "%d %s", tm.tm_mday, TR (MONTHS_FR[tm.tm_mon]));
	return b;
}
static void leave_page ()
{
	mask_all ();
	save_page ();
	Page *old = g_page; page_show (0); page_free (old);
	banner_off ();
}
// The notebook's bin in the pages' list.
static void show_trash (int nb)
{
	leave_page ();
	g_nb = nb; g_trashShown = true; g_searching = false; g_trashSel = -1; g_pg = -1;
	g_emptyText = TR ("Choisissez une page de la corbeille pour la voir, la restaurer ou la supprimer pour de bon.");
	nav1_fill (); nav2_fill ();
	refresh_tools (); status_dirty ();
}
static void show_trash_entry (int i)
{
	Notebook *nb = cur_nb ();
	if (!nb || i < 0 || i >= (int) g_trash.size ()) return;
	leave_page ();
	g_trashSel = i;
	const TrashEntry &e = g_trash[(size_t) i];
	long long gone = e.when + (long long) TRASH_DAYS * 86400;
	g_bannerBuf = fmt (TR ("Dans la corbeille depuis le %s"), day_text (e.when, false).c_str ()) + " \xC2\xB7 " + fmt (TR ("supprim\xC3\xA9" "e pour de bon le %s"), day_text (gone, false).c_str ());
	g_bannerText = g_bannerBuf.c_str ();
	g_bannerButtons[0] = TR ("Restaurer"); g_bannerButtons[1] = TR ("Supprimer pour de bon"); g_bannerButtons[2] = 0;
	g_mode = VM_TRASH;
	if (e.section) g_emptyText = TR ("Une section supprim\xC3\xA9" "e, avec ses pages : Restaurer la remet dans le carnet.");
	else
	{
		Page *p = page_load_path (nb, 0, e.id.c_str (), trash_dir (*nb) + "/" + e.id + ".xml");
		if (p) { p->readOnly = true; page_show (p); }
	}
	ui_view_dirty (g_pview);
	refresh_tools ();
}
static void trash_restore ()
{
	Notebook *nb = cur_nb ();
	if (!nb || g_trashSel < 0 || g_trashSel >= (int) g_trash.size ()) return;
	TrashEntry e = g_trash[(size_t) g_trashSel];
	leave_page ();
	if (e.section)
	{
		Section sec; snprintf (sec.id, sizeof sec.id, "%s", e.id.c_str ()); sec.name = e.title;
		sec.color = (unsigned) strtoul (e.sec.c_str (), 0, 16); sec.loaded = false;
		if (rename ((trash_dir (*nb) + "/s" + e.id).c_str (), sec_dir (*nb, sec).c_str ()) != 0) return;
		unlink ((trash_dir (*nb) + "/" + e.id + ".info").c_str ());
		nb->secs.push_back (sec);
		notebook_save (*nb);
		g_trashShown = false;
		select_section (g_nb, (int) nb->secs.size () - 1);
		return;
	}
	int si = -1;
	for (size_t k = 0; k < nb->secs.size (); k++) if (e.sec == nb->secs[k].id) si = (int) k;
	if (si < 0) si = g_sec >= 0 && g_sec < (int) nb->secs.size () ? g_sec : 0;		// (its section is gone: the one shown)
	if (si >= (int) nb->secs.size ()) { ui_message ((long) TR ("Restaurer"), (long) TR ("Ce carnet n'a plus de section : cr\xC3\xA9" "ez-en une d'abord."), UM_OK); return; }
	Section &s = nb->secs[(size_t) si];
	section_load (*nb, s);
	make_dirs (sec_dir (*nb, s));
	if (rename ((trash_dir (*nb) + "/" + e.id + ".xml").c_str (), page_file (*nb, s, e.id.c_str ()).c_str ()) != 0) return;
	unlink ((trash_dir (*nb) + "/" + e.id + ".info").c_str ());
	PageRef r; snprintf (r.id, sizeof r.id, "%s", e.id.c_str ()); r.level = 0; r.title = e.title; r.mtime = (long long) time (0);
	s.pages.push_back (r);
	section_save (*nb, s);
	g_trashShown = false;
	g_sec = si;
	nav1_fill (); nav2_fill ();
	show_page_at ((int) s.pages.size () - 1);
}
static void trash_delete_forever ()
{
	Notebook *nb = cur_nb ();
	if (!nb || g_trashSel < 0 || g_trashSel >= (int) g_trash.size ()) return;
	TrashEntry e = g_trash[(size_t) g_trashSel];
	std::string q = fmt (TR ("Supprimer pour de bon « %s » ? Ce ne sera plus possible de le retrouver."), e.title.c_str ());
	if (ui_message ((long) TR ("Supprimer pour de bon"), (long) q.c_str (), UM_YESNO) != 1) return;
	leave_page ();
	trash_forget (*nb, e);
	show_trash (g_nb);
}

// Page > Versions of the page: the versions kept, newest first; one shown read-only.
static void show_version (long long at)
{
	Notebook *nb = cur_nb (); Section *s = cur_sec ();
	if (!nb || !s || g_pg < 0) return;
	std::string pid = s->pages[(size_t) g_pg].id;
	leave_page ();
	Page *p = page_load_path (nb, g_sec, pid.c_str (), versions_dir (*nb, *s, pid.c_str ()) + "/" + std::to_string (at) + ".xml");
	if (!p) { show_page_at (g_pg); return; }
	p->readOnly = true;
	g_versionAt = at;
	g_bannerBuf = fmt (TR ("Version du %s \xC2\xB7 lecture seule"), day_text (at, true).c_str ());
	g_bannerText = g_bannerBuf.c_str ();
	g_bannerButtons[0] = TR ("Restaurer cette version"); g_bannerButtons[1] = TR ("Revenir \xC3\xA0 l'actuelle"); g_bannerButtons[2] = 0;
	g_mode = VM_VERSION;
	page_show (p);
	refresh_tools ();
}
static void versions_menu ()
{
	Notebook *nb = cur_nb (); Section *s = cur_sec ();
	if (!nb || !s || g_pg < 0) return;
	save_page ();
	std::vector<long long> v = versions_list (*nb, *s, s->pages[(size_t) g_pg].id);
	if (v.empty ()) { ui_message ((long) TR ("Versions de la page"), (long) TR ("Cette page n'a pas encore de version : une version est gard\xC3\xA9" "e avant chaque s\xC3\xA9" "ance de travail sur elle."), UM_OK); return; }
	std::string items;
	for (size_t i = 0; i < v.size () && i < 24; i++) { items += day_text (v[i], true); items += '\0'; }
	items += '\0';
	long k = ui_popup_local (g_pvx + 60, g_pvy + 60, (long) items.data (), 340);
	if (k >= 0 && k < (long) v.size ()) show_version (v[(size_t) k]);
}
static void version_restore ()
{
	Notebook *nb = cur_nb (); Section *s = cur_sec ();
	if (!nb || !s || g_pg < 0) return;
	std::string pid = s->pages[(size_t) g_pg].id;
	int n = 0;
	char *b = read_all (versions_dir (*nb, *s, pid.c_str ()) + "/" + std::to_string (g_versionAt) + ".xml", &n);
	if (!b) return;
	leave_page ();
	int m = 0;									// (the page as it is: a version too, nothing is lost)
	char *cur = read_all (page_file (*nb, *s, pid.c_str ()), &m);
	if (cur) { make_dirs (versions_dir (*nb, *s, pid.c_str ())); write_all (versions_dir (*nb, *s, pid.c_str ()) + "/" + std::to_string ((long long) time (0)) + ".xml", std::string (cur, (size_t) m)); delete[] cur; }
	write_all (page_file (*nb, *s, pid.c_str ()), std::string (b, (size_t) n));
	delete[] b;
	s->loaded = false;
	show_page_at (g_pg);
	Page *p = g_page;
	if (p) { s->pages[(size_t) g_pg].title = page_title_text (); section_save (*nb, *s); nav2_fill (); }
}
static void on_banner (int k)
{
	if (g_mode == VM_TRASH) { if (k == 0) trash_restore (); else if (k == 1) trash_delete_forever (); }
	else if (g_mode == VM_VERSION) { if (k == 0) version_restore (); else show_page_at (g_pg); }
}

// ---- export, print (export.h) ------------------------------------------------------------------------------------------
enum { EX_PAGE, EX_SECTION, EX_NOTEBOOK };
// Each page of the scope, shown as g_page in turn: onSection (name) before a section's pages (a notebook), onPage (level,
// title) for a page (its bookmark's level).
template <class S, class P> static void ex_each (int scope, S onSection, P onPage)
{
	Notebook *nb = cur_nb ();
	if (!nb) return;
	struct ColumnOff { bool was; ColumnOff () : was (g_column) { if (was) { column_leave (); g_column = false; } } ~ColumnOff () { g_column = was; } } col;	// (pocket: the pages as they are)
	Page *keep = g_page;
	if (scope == EX_PAGE) { if (keep) onPage (0, page_title_text ()); return; }
	for (int si = 0; si < (int) nb->secs.size (); si++)
	{
		if (scope == EX_SECTION && si != g_sec) continue;
		Section &sec = nb->secs[(size_t) si];
		section_load (*nb, sec);
		if (sec.pages.empty ()) continue;
		int base = 0;
		if (scope == EX_NOTEBOOK) { onSection (sec.name); base = 1; }
		for (const PageRef &r : sec.pages)
		{
			if (keep && si == g_sec && !strcmp (r.id, keep->id)) { onPage (base + r.level, page_title_text ()); continue; }
			Page *p = page_load (nb, si, r.id);
			if (!p) continue;
			g_page = p;
			onPage (base + r.level, r.title);
			g_page = keep;
			page_free (p);
			s_layDoc = 0;
		}
	}
	g_page = keep;
	s_layDoc = 0;
	if (g_page) layout_page ();
}
static std::string ex_name (int scope)
{
	Notebook *nb = cur_nb ();
	Section *s = cur_sec ();
	std::string t = scope == EX_NOTEBOOK && nb ? nb->name : scope == EX_SECTION && s ? s->name : page_title_text ();
	if (t.empty ()) t = TR ("Sans titre");
	return t;
}
// The dialog of screen n. -> false: cancelled.
static bool export_dialog (bool print, int &scope, ExOpts &o)
{
	if (!cur_nb () || !cur_sec ()) return false;
	const char *title = print ? TR ("Imprimer") : TR ("Exporter en PDF");
	long d = ui_dialog_begin (600, 440, (long) title);
	dlg_title (title);
	ui_label (20, 52, 400, 20, (long) TR ("Que faut-il exporter ?"), ULB_DIM);
	std::string a = fmt (TR ("La page \xC2\xAB %s \xC2\xBB"), ex_name (EX_PAGE).c_str ());
	char b[256]; snprintf (b, sizeof b, TR ("La section \xC2\xAB %s \xC2\xBB (%d pages)"), ex_name (EX_SECTION).c_str (), (int) cur_sec ()->pages.size ());
	std::string c = fmt (TR ("Le carnet \xC2\xAB %s \xC2\xBB"), ex_name (EX_NOTEBOOK).c_str ());
	long r0 = ui_radio (20, 76, 560, 26, (long) a.c_str (), 1);
	long r1 = ui_radio (20, 104, 560, 26, (long) b, 1);
	long r2 = ui_radio (20, 132, 560, 26, (long) c.c_str (), 1);
	ui_w_set_value (g_page ? r0 : r1, 1);
	if (!g_page) ui_w_enable (r0, 0);
	ui_label (20, 178, 400, 20, (long) TR ("Mise en page"), ULB_DIM);
	long l0 = ui_radio (20, 202, 560, 26, (long) TR ("Feuilles A4 (une page longue est coup\xC3\xA9" "e en feuilles)"), 2);
	long l1 = ui_radio (20, 230, 560, 26, (long) TR ("Une longue page pour chaque page"), 2);
	ui_w_set_value (l0, 1);
	if (print) { ui_w_enable (l1, 0); }
	long col = ui_checkbox (20, 270, 560, 24, (long) TR ("Couleur de page et lignes de r\xC3\xA8gle"), 1);
	ui_w_set_value (col, 1);
	ui_label (20, 310, 560, 40, (long) TR ("Les passages s\xC3\xA9" "curis\xC3\xA9s sont export\xC3\xA9s masqu\xC3\xA9s, jamais en clair."), ULB_DIM);
	long e = ui_dialog_button (d, 0, (long) (print ? TR ("Imprimer\xE2\x80\xA6") : TR ("Exporter\xE2\x80\xA6")), 1, UB_DEFAULT, 600 - 20);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	long r = ui_dialog_run (d, 0, 0);
	scope = ui_w_get_value (r2) ? EX_NOTEBOOK : ui_w_get_value (r1) ? EX_SECTION : EX_PAGE;
	o.longPage = !print && ui_w_get_value (l1) != 0;
	o.color = ui_w_get_value (col) != 0;
	ui_dialog_end (d);
	return r == 1;
}
static void cmd_export ()
{
	int scope; ExOpts o;
	save_page ();
	if (!export_dialog (false, scope, o)) { ui_w_focus (g_pview); return; }
	std::string name = ex_name (scope);
	std::string def = safe_name (name) + ".pdf";
	char path[512] = "";
	make_dirs (home_dir () + "/documents");
	ui_file_filter ((long) "*.pdf");
	long ok = ui_file_save ((long) "HOME:/documents", (long) def.c_str (), (long) path, sizeof path);
	ui_file_filter (0);
	if (!ok || !path[0]) { ui_w_focus (g_pview); return; }
	std::string out = path;
	if (out.size () < 4 || strcasecmp (out.c_str () + out.size () - 4, ".pdf")) out += ".pdf";
	ui_cursor (UC_WAIT);
	pdfw::Writer w;
	w.info (name.c_str (), 0, 0, "Folio (Korin OS)");
	ex_each (scope, [&] (const std::string &sec) { w.outline (0, sec.c_str (), w.pages (), 0); },
	         [&] (int level, const std::string &t) { ex_page (w, o, level, t); });
	int pages = w.pages ();
	unsigned n = 0;
	unsigned char *pdf = w.finish (&n);
	bool done = pdf && n && write_all (out, std::string ((const char *) pdf, n));
	delete[] pdf;
	ui_cursor (UC_ARROW);
	char m[640];
	char sz[96];
	if (pages == 1) snprintf (sz, sizeof sz, TR ("1 page, %d Ko."), (int) ((n + 1023) / 1024));
	else snprintf (sz, sizeof sz, TR ("%d pages, %d Ko."), pages, (int) ((n + 1023) / 1024));
	if (done) snprintf (m, sizeof m, "%s\n\n%s", out.c_str (), sz);
	else snprintf (m, sizeof m, TR ("Le fichier %s n'a pas pu \xC3\xAA" "tre \xC3\xA9" "crit."), out.c_str ());
	ui_message ((long) TR ("Exporter en PDF"), (long) m, UM_OK);
	ui_view_dirty (g_pview);
	ui_w_focus (g_pview);
}
static void cmd_print ()
{
	int scope; ExOpts o;
	save_page ();
	PrintPrinter pr[4];
	if (!printerkit_kit_open () || print_printers ((long) pr, 4) <= 0)
	{
		ui_message ((long) TR ("Imprimer"), (long) TR ("Aucune imprimante n'est install\xC3\xA9" "e. Ajoutez-en une dans R\xC3\xA9glages \xE2\x80\xBA Imprimantes, ou exportez la page en PDF (Ctrl+Maj+E)."), UM_OK);
		ui_w_focus (g_pview);
		return;
	}
	if (!export_dialog (true, scope, o)) { ui_w_focus (g_pview); return; }
	int total = 0;
	ex_each (scope, [&] (const std::string &) { }, [&] (int, const std::string &) { total += ex_count (o); });
	std::string name = ex_name (scope);
	long j = print_ask (name.c_str (), wmax (1, total), 1, A4W_PX * 0.75f, A4H_PX * 0.75f);
	if (!j) { ui_w_focus (g_pview); return; }
	ui_cursor (UC_WAIT);
	{
		PrintWriter w (j);
		ex_each (scope, [&] (const std::string &) { }, [&] (int level, const std::string &t) { ex_page (w, o, level, t); });
	}
	long id = print_end (j);
	ui_cursor (UC_ARROW);
	if (id < 0) ui_message ((long) TR ("Imprimer"), (long) TR ("Le document n'a pas pu \xC3\xAA" "tre mis dans la file d'impression."), UM_OK);
	ui_view_dirty (g_pview);
	ui_w_focus (g_pview);
}

// ---- page templates (templates.h) ---------------------------------------------------------------------------------------
static void save_as_template ()
{
	if (!g_page) return;
	long d = ui_dialog_begin (520, 220, (long) TR ("Enregistrer comme mod\xC3\xA8le"));
	dlg_title (TR ("Enregistrer la page comme mod\xC3\xA8le"));
	ui_label (20, 52, 480, 20, (long) TR ("Nom du mod\xC3\xA8le"), ULB_DIM);
	long name = ui_textbox (20, 74, 480, 32, 0);
	std::string t = page_title_text ();
	ui_w_set_text (name, (long) (t.empty () ? TR ("Mon mod\xC3\xA8le") : t.c_str ()));
	ui_label (20, 116, 480, 40, (long) TR ("Le texte de la page est gard\xC3\xA9 ; les images, fichiers, tableaux et passages s\xC3\xA9" "curis\xC3\xA9s ne le sont pas."), ULB_DIM);
	long e = ui_dialog_button (d, 0, (long) TR ("Enregistrer"), 1, UB_DEFAULT, 520 - 20);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	ui_w_focus (name);
	s_dlgFields[0] = name; s_dlgFields[1] = s_dlgFields[2] = s_dlgFields[3] = 0;
	long r = ui_dialog_run (d, (long) dlg_fn, 0);
	std::string nm = (const char *) ui_w_get_text (name);
	ui_dialog_end (d);
	if (r != 1 || nm.empty ()) return;
	bool ok = false;
	with_docs ([&] { ok = tpl_save (*g_page, nm); });
	if (!ok) ui_message ((long) TR ("Enregistrer comme mod\xC3\xA8le"), (long) TR ("Le mod\xC3\xA8le n'a pas pu \xC3\xAA" "tre \xC3\xA9" "crit."), UM_OK);
}
static void cmd_templates ()
{
	Section *s = cur_sec ();
	if (!s || g_trashShown || g_mode != VM_PAGE) return;
	for (;;)
	{
		std::string key; int color = 0, rules = 0; bool isDefault = false;
		int r = tpl_dialog (s->tpl, key, color, rules, isDefault, g_page != 0);
		if (r == 3) { save_as_template (); continue; }
		if (r != 1) { if (g_pview) ui_w_focus (g_pview); return; }
		std::string was = s->tpl;
		if (isDefault) s->tpl = key == "b:blank" ? "" : key;
		else if (s->tpl == key) s->tpl = "";
		if (s->tpl != was) section_save (*cur_nb (), *s);
		new_page (false, key, color, rules);
		return;
	}
}

// ---- a table in the text (Insert > Table…) ---------------------------------------------------------------------------
static void table_dialog ()
{
	if (!g_page || g_page->readOnly || g_mode != VM_PAGE) return;
	if (!g_act || g_act->title) goto_first_box ();
	if (!g_act || g_act->title) return;
	if (in_table (g_doc.p[g_caret.p])) { ui_message ((long) TR ("Ins\xC3\xA9rer un tableau"), (long) TR ("Le curseur est d\xC3\xA9j\xC3\xA0 dans un tableau : ajoutez-y des lignes ou des colonnes (clic droit)."), UM_OK); return; }
	long d = ui_dialog_begin (420, 230, (long) TR ("Ins\xC3\xA9rer un tableau"));
	dlg_title (TR ("Ins\xC3\xA9rer un tableau"));
	static const char NUMS[] = "1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16|17|18|19|20";
	ui_label (20, 52, 180, 20, (long) TR ("Colonnes"), ULB_DIM);
	long cols = ui_dropdown (20, 74, 170, 32, (long) NUMS);
	ui_label (210, 52, 180, 20, (long) TR ("Lignes"), ULB_DIM);
	long rows = ui_dropdown (210, 74, 170, 32, (long) NUMS);
	ui_w_set_value (cols, 2); ui_w_set_value (rows, 2);
	ui_label (20, 120, 380, 40, (long) TR ("Tab passe \xC3\xA0 la cellule suivante ; dans la derni\xC3\xA8re, il ajoute une ligne."), ULB_DIM);
	long e = ui_dialog_button (d, 0, (long) TR ("Ins\xC3\xA9rer"), 1, UB_DEFAULT, 420 - 20);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	long r = ui_dialog_run (d, 0, 0);
	int nc = (int) ui_w_get_value (cols) + 1, nr = (int) ui_w_get_value (rows) + 1;
	ui_dialog_end (d);
	ui_w_focus (g_pview);
	if (r != 1) return;
	cmd_table_insert (nr, nc);
	page_touch ();
}

// ---- the menus ----------------------------------------------------------------------------------------------------------
enum {
	M_NEWPAGE = 1, M_SUBPAGE, M_NEWSECTION, M_NEWGROUP, M_NEWNB, M_OPENNB, M_CLOSENB, M_RENSEC, M_SECCOLOR, M_DELSEC, M_DELPAGE, M_EXPORT, M_PRINT,
	M_UNDO = 20, M_REDO, M_CUT, M_COPY, M_PASTE, M_PASTEPLAIN, M_SELALL, M_SEARCH, M_SECURE,
	M_BOLD = 40, M_ITALIC, M_UNDER, M_STRIKE, M_NORMAL, M_H1, M_H2, M_H3, M_QUOTE, M_CODE, M_BULLETS, M_NUMBERS, M_INDENT, M_OUTDENT,
	M_LEFT, M_CENTER, M_RIGHT, M_CLEARF,
	M_TAG0 = 70, M_TAG1, /* … M_TAG9 = 79 */
	M_PAGEDOWNLVL = 90, M_PAGEUPLVL, M_PAGEUP, M_PAGEDOWN, M_DATE, M_TIME, M_DATETIME, M_LINK, M_IMAGE, M_FILE, M_TABLE = 60,
	M_NAV = 100, M_ABOUT, M_TAGSUM = 69, M_PAGECOLOR = 110, M_TEMPLATES = 117, M_SAVETPL = 119, M_RULES = 120,
	M_TEXTTABLE = 130, M_TBLOP = 131 /* … M_TBLOP + TO_SELECT */, M_DIAGRAM = 150
};
static const char MENUS[] =
	"M*\n" "I101\t\xC3\x80 propos de Folio\n"
	"MFichier\n" "I1\tNouvelle page\tCtrl+N\n" "I2\tNouvelle sous-page\n" "I3\tNouvelle section\tCtrl+T\n" "I4\tNouveau groupe de sections\n"
	"I5\tNouveau carnet\xE2\x80\xA6\n" "-\n" "I6\tOuvrir un carnet\xE2\x80\xA6\tCtrl+O\n" "I7\tFermer le carnet\n" "-\n"
	"I8\tRenommer la section\xE2\x80\xA6\n" "I9\tCouleur de la section\xE2\x80\xA6\n" "I10\tSupprimer la section\xE2\x80\xA6\n"
	"-\n" "I12\tExporter en PDF\xE2\x80\xA6\tCtrl+Maj+E\n" "I13\tImprimer\xE2\x80\xA6\tCtrl+P\n"
	"MÉdition\n" "I20\tAnnuler\tCtrl+Z\n" "I21\tRétablir\tCtrl+Y\n" "-\n" "I22\tCouper\tCtrl+X\n" "I23\tCopier\tCtrl+C\n" "I24\tColler\tCtrl+V\n"
	"I25\tColler sans mise en forme\tCtrl+Maj+V\n" "-\n" "I26\tTout choisir\tCtrl+A\n" "I27\tRechercher partout\tCtrl+E\n" "-\n" "I28\tS\xC3\xA9" "curiser la s\xC3\xA9lection\xE2\x80\xA6\tCtrl+Maj+L\n"
	"MInsertion\n" "I117\tMod\xC3\xA8les de page\xE2\x80\xA6\n" "-\n" "I130\tTableau\xE2\x80\xA6\tCtrl+Alt+T\n" "STableau\n" "I131\tIns\xC3\xA9rer une ligne au-dessus\n" "I132\tIns\xC3\xA9rer une ligne au-dessous\n" "I133\tIns\xC3\xA9rer une colonne \xC3\xA0 gauche\n" "I134\tIns\xC3\xA9rer une colonne \xC3\xA0 droite\n" "-\n" "I135\tSupprimer les lignes\n" "I136\tSupprimer les colonnes\n" "I137\tSupprimer le tableau\n" "-\n" "I138\tFusionner les cellules\n" "I139\tScinder la cellule\n" "I140\tLargeurs de colonnes \xC3\xA9gales\n" "-\n" "I141\tToutes les bordures\n" "I143\tLignes seulement\n" "I142\tSans bordure\n" "-\n" "I144\tOmbrer les cellules\n" "I145\tRetirer l'ombrage\n" "-\n" "I146\tChoisir le tableau\n" "E\n" "I60\tTableau calcul\xC3\xA9\n" "I150\tDiagramme\n" "I98\tImage\xE2\x80\xA6\n" "I99\tFichier joint\xE2\x80\xA6\n" "-\n" "I94\tDate\tAlt+Maj+D\n" "I95\tHeure\tAlt+Maj+T\n" "I96\tDate et heure\tAlt+Maj+F\n" "-\n" "I97\tLien\xE2\x80\xA6\tCtrl+K\n"
	"MFormat\n" "I40\tGras\tCtrl+B\n" "I41\tItalique\tCtrl+I\n" "I42\tSoulign\xC3\xA9\tCtrl+U\n" "I43\tBarr\xC3\xA9\n" "-\n"
	"I44\tNormal\tCtrl+Maj+N\n" "I45\tTitre 1\tCtrl+Alt+1\n" "I46\tTitre 2\tCtrl+Alt+2\n" "I47\tTitre 3\tCtrl+Alt+3\n" "I48\tCitation\n" "I49\tCode\n" "-\n"
	"I50\tListe \xC3\xA0 puces\tCtrl+.\n" "I51\tListe num\xC3\xA9rot\xC3\xA9" "e\tCtrl+/\n" "I52\tAugmenter le retrait\n" "I53\tDiminuer le retrait\n" "-\n"
	"I54\tAligner \xC3\xA0 gauche\n" "I55\tCentrer\n" "I56\tAligner \xC3\xA0 droite\n" "-\n" "I57\tEffacer la mise en forme\n"
	"MIndicateurs\n" "I71\t\xC3\x80 faire\tCtrl+1\n" "I72\tImportant\tCtrl+2\n" "I73\tQuestion\tCtrl+3\n" "I74\t\xC3\x80 retenir\tCtrl+4\n"
	"I75\tD\xC3\xA9" "finition\tCtrl+5\n" "I76\tId\xC3\xA9" "e\tCtrl+6\n" "I77\tContact\tCtrl+7\n" "I78\tAdresse\tCtrl+8\n" "I79\tT\xC3\xA9l\xC3\xA9phone\tCtrl+9\n"
	"-\n" "I70\tRetirer les indicateurs\tCtrl+0\n" "-\n" "I69\tR\xC3\xA9sum\xC3\xA9 des indicateurs\tCtrl+Maj+S\n"
	"MPage\n" "I1\tNouvelle page\tCtrl+N\n" "I2\tNouvelle sous-page\n" "-\n" "I90\tAbaisser en sous-page\n" "I91\tRemonter d'un niveau\n"
	"I92\tMonter la page\n" "I93\tDescendre la page\n" "-\n"
	"SCouleur de page\n" "I110\tAucune\n" "I111\tBleu\n" "I112\tVert\n" "I113\tJaune\n" "I114\tRose\n" "I115\tGris\n" "I116\tSable\n" "E\n"
	"SLignes de r\xC3\xA8gle\n" "I120\tAucune\n" "I121\tLign\xC3\xA9" "es\n" "I122\tQuadrill\xC3\xA9 5 mm\n" "I123\tQuadrill\xC3\xA9 1 cm\n" "E\n"
	"-\n" "I119\tEnregistrer comme mod\xC3\xA8le\xE2\x80\xA6\n" "I118\tVersions de la page\xE2\x80\xA6\n" "-\n" "I11\tSupprimer la page\n"
	"MAffichage\n" "I100\tVolet des carnets\n";

static void toggle_nav () { g_navShown = !g_navShown; layout_window ((int) ui.w, (int) ui.h); }
static void drawer_close () { if (g_column && g_navShown) { g_navShown = false; layout_window ((int) ui.w, (int) ui.h); } }	// (pocket)

static void command (long id)
{
	if (id >= M_TAG0 && id <= M_TAG0 + 9) { cmd_tag ((int) (id - M_TAG0)); return; }
	if (g_page && !g_page->readOnly && id >= M_PAGECOLOR && id <= M_PAGECOLOR + 6) { g_page->color = (int) (id - M_PAGECOLOR); page_touch (); ui_view_dirty (g_pview); return; }
	if (g_page && !g_page->readOnly && id >= M_RULES && id <= M_RULES + 3) { g_page->rules = (int) (id - M_RULES); page_touch (); ui_view_dirty (g_pview); return; }
	if (id == M_TAGSUM) { tagsum_toggle (); return; }
	if (id == 118) { versions_menu (); return; }
	if (id == M_TEMPLATES) { cmd_templates (); return; }
	if (id == M_TEXTTABLE) { table_dialog (); return; }
	if (id == M_DIAGRAM) { if (g_page && !g_page->readOnly && g_mode == VM_PAGE) { int x, y; insert_point (&x, &y); act_leave (); if (Box *b = diag_add (0, x, y)) diag_start (b); } return; }
	if (id >= M_TBLOP && id <= (long) M_TBLOP + (long) TO_SELECT) { cmd_table ((int) (id - M_TBLOP)); return; }
	if (id == M_SAVETPL) { save_as_template (); return; }
	if (id == M_EXPORT) { cmd_export (); return; }
	if (id == M_PRINT) { cmd_print (); return; }
	switch (id)
	{
	case M_NEWPAGE: new_page (false); break;
	case M_SUBPAGE: new_page (true); break;
	case M_NEWSECTION: new_section (false); break;
	case M_NEWGROUP: new_section (true); break;
	case M_NEWNB: new_notebook (); break;
	case M_OPENNB: open_notebook_dialog (); break;
	case M_CLOSENB: close_notebook (); break;
	case M_RENSEC: rename_section (); break;
	case M_SECCOLOR: section_color (); break;
	case M_DELSEC: delete_section (); break;
	case M_DELPAGE: delete_page (); break;
	case M_UNDO: if (g_act) { ed_undo (); wake (); } break;
	case M_REDO: if (g_act) { ed_redo (); wake (); } break;
	case M_CUT: if (g_obj) copy_object (true); else if (g_act) { g_maskAll = true; ed_cut (); g_maskAll = false; wake (); } break;
	case M_COPY: if (g_obj) copy_object (false); else if (g_act) { g_maskAll = true; ed_copy (); g_maskAll = false; } break;	// (a passage: its dots)
	case M_SECURE: secure_selection (); break;
	case M_PASTE: paste (false); break;
	case M_PASTEPLAIN: paste (true); break;
	case M_IMAGE: insert_file (true); break;
	case M_TABLE: sheet_insert_new (); wake (); break;
	case M_FILE: insert_file (false); break;
	case M_SELALL: cmd_select_all (); break;
	case M_SEARCH: ui_w_focus (g_search); break;
	case M_BOLD: cmd_toggle (CF_BOLD); break;
	case M_ITALIC: cmd_toggle (CF_ITALIC); break;
	case M_UNDER: cmd_toggle (CF_UNDER); break;
	case M_STRIKE: cmd_toggle (CF_STRIKE); break;
	case M_NORMAL: cmd_style (ST_NORMAL); break;
	case M_H1: cmd_style (ST_H1); break;
	case M_H2: cmd_style (ST_H2); break;
	case M_H3: cmd_style (ST_H3); break;
	case M_QUOTE: cmd_style (ST_QUOTE); break;
	case M_CODE: cmd_style (ST_CODE); break;
	case M_BULLETS: cmd_list (LS_BULLET); break;
	case M_NUMBERS: cmd_list (LS_NUMBER); break;
	case M_INDENT: cmd_indent (1); break;
	case M_OUTDENT: cmd_indent (-1); break;
	case M_LEFT: cmd_align (AL_LEFT); break;
	case M_CENTER: cmd_align (AL_CENTER); break;
	case M_RIGHT: cmd_align (AL_RIGHT); break;
	case M_CLEARF: cmd_clear_format (); break;
	case M_PAGEDOWNLVL: page_level (1); break;
	case M_PAGEUPLVL: page_level (-1); break;
	case M_PAGEUP: page_move (-1); break;
	case M_PAGEDOWN: page_move (1); break;
	case M_DATE: insert_date (true, false); break;
	case M_TIME: insert_date (false, true); break;
	case M_DATETIME: insert_date (true, true); break;
	case M_LINK: insert_link (); break;
	case M_NAV: toggle_nav (); break;
	case M_ABOUT:
		ui_message ((long) "Folio", (long) TR ("Folio, le carnet de notes de Korin OS : carnets, sections, pages libres, indicateurs, enregistrement automatique."), UM_OK);
		break;
	}
	refresh_tools ();
}

// ---- the window --------------------------------------------------------------------------------------------------
struct Tool { long w; int width, gap; const char *tip; bool hidden; };	// (tip: a button's, its line in « … »; 0: not a button)
static std::vector<Tool> g_rowTools[3];
static long g_more[3];					// « … » : the tools that do not fit in the row (the Pi, a narrow window)
static long tool (int tab, const char *glyph, const char *label, const char *tip, int fl, int width = 0)
{
	long b = ui_toolbar_add (g_tools[tab], (long) glyph, (long) label, fl & ~UTB_SEP);
	if (tip) ui_w_tip (b, (long) TR (tip));
	int wd = width ? width : label ? 40 + (int) ui_text_width ((long) TR (label), 13, (long) ui.font) : (int) ui_metric (UMT_CTL);
	g_rowTools[tab].push_back ({ b, wd, fl & UTB_SEP ? 14 : 2, tip, false });
	return b;
}
static long tool_widget (int tab, long w, int width, int gap)
{
	ui_w_set_parent (w, g_tools[tab]);
	g_rowTools[tab].push_back ({ w, width, gap, 0, false });
	return w;
}
static void place_row (int tab, int y, int h, int w)
{
	int x = 8, total = 8, mw = (int) ui_metric (UMT_CTL);
	for (Tool &t : g_rowTools[tab]) total += t.gap + t.width;
	int room = total <= w - 8 ? w - 8 : w - 8 - mw - 8;		// (« … » at the end when they do not all fit)
	bool full = false;
	for (Tool &t : g_rowTools[tab])
	{
		bool fits = !full && x + t.gap + t.width <= room;
		if (!fits) full = true;
		t.hidden = !fits;
		ui_w_show (t.w, fits);
		if (!fits) continue;
		ui_w_move (t.w, x + t.gap, y, t.width, h);
		x += t.gap + t.width;
	}
	ui_w_show (g_more[tab], total > w - 8);
	if (total > w - 8) ui_w_move (g_more[tab], w - 8 - mw, y, mw, h);
}
static void on_widget (long w, long code);
// « … » : the hidden buttons of the row, in a menu.
static void more_menu (int tab)
{
	std::vector<long> ws;
	std::string items;
	for (const Tool &t : g_rowTools[tab])
		if (t.hidden && t.tip) { items += TR (t.tip); items += '\0'; ws.push_back (t.w); }
	if (ws.empty ()) return;
	items += '\0';
	long k = ui_popup_local ((int) ui.w - 300, RIB1 + RIB2, (long) items.data (), 290);
	if (k >= 0 && k < (long) ws.size ()) on_widget (ws[(size_t) k], UN_ACTIVATE);
}

static void build_tools ()
{
	int c = (int) ui_metric (UMT_CTL);
	RIB2 = c + 12;
	for (int i = 0; i < 3; i++) g_tools[i] = ui_toolbar (0, RIB1, 100, RIB2);
	// Accueil
	b_undo = tool (0, "\xE2\x86\xB6", 0, "Annuler (Ctrl+Z)", 0);
	b_redo = tool (0, "\xE2\x86\xB7", 0, "R\xC3\xA9tablir (Ctrl+Y)", 0);
	b_paste = tool (0, "\xE2\x96\xA3", 0, "Coller (Ctrl+V)", UTB_SEP);
	b_cut = tool (0, "\xE2\x9C\x82", 0, "Couper (Ctrl+X)", 0);
	b_copy = tool (0, "\xE2\x8A\x9E", 0, "Copier (Ctrl+C)", 0);
	g_style = tool_widget (0, ui_dropdown (0, 0, 140, c, (long) TR ("Normal|Titre 1|Titre 2|Titre 3|Citation|Code")), 140, 14);
	ui_w_tip (g_style, (long) TR ("Style du paragraphe"));
	b_bold = tool (0, "B", 0, "Gras (Ctrl+B)", UTB_TOGGLE | UTB_SEP);
	b_italic = tool (0, "I", 0, "Italique (Ctrl+I)", UTB_TOGGLE);
	b_under = tool (0, "U", 0, "Soulign\xC3\xA9 (Ctrl+U)", UTB_TOGGLE);
	b_strike = tool (0, "S", 0, "Barr\xC3\xA9", UTB_TOGGLE);
	g_color = tool_widget (0, ui_colorpicker (0, 0, 30, c, 0xC0262D), 30, 6); ui_w_tip (g_color, (long) TR ("Couleur du texte"));
	g_hilite = tool_widget (0, ui_colorpicker (0, 0, 30, c, 0xFFF07A), 30, 2); ui_w_tip (g_hilite, (long) TR ("Surligneur"));
	b_clearf = tool (0, "\xE2\x8C\xAB", 0, "Effacer la mise en forme", 0);
	b_bullets = tool (0, "\xE2\x80\xA2", 0, "Liste \xC3\xA0 puces (Ctrl+.)", UTB_TOGGLE | UTB_SEP);
	b_numbers = tool (0, "1.", 0, "Liste num\xC3\xA9rot\xC3\xA9" "e (Ctrl+/)", UTB_TOGGLE);
	b_outdent = tool (0, "\xC2\xAB", 0, "Diminuer le retrait (Maj+Tab)", 0);
	b_indent = tool (0, "\xC2\xBB", 0, "Augmenter le retrait (Tab)", 0);
	b_todo = tool (0, "\xE2\x98\x91", "\xC3\x80 faire", "\xC3\x80 faire (Ctrl+1)", UTB_TOGGLE | UTB_SEP);
	b_important = tool (0, "\xE2\x98\x85", "Important", "Important (Ctrl+2)", UTB_TOGGLE);
	b_question = tool (0, "?", "Question", "Question (Ctrl+3)", UTB_TOGGLE);
	b_tagsum = tool (0, "\xE2\x9A\x91", "R\xC3\xA9sum\xC3\xA9", "R\xC3\xA9sum\xC3\xA9 des indicateurs (Ctrl+Maj+S)", UTB_SEP);
	b_secure = tool (0, "\xE2\x9A\xB7", "S\xC3\xA9" "curiser", "S\xC3\xA9" "curiser la s\xC3\xA9lection (Ctrl+Maj+L)", UTB_SEP);
	g_tagMenu = tool_widget (0, ui_dropdown (0, 0, 150, c, (long) TR ("Indicateurs\xE2\x80\xA6|\xC3\x80 retenir|D\xC3\xA9" "finition|Id\xC3\xA9" "e|Contact|Adresse|T\xC3\xA9l\xC3\xA9phone|Aucun")), 150, 2);
	// Insertion
	b_newPage = tool (1, "+", "Nouvelle page", "Nouvelle page (Ctrl+N)", 0);
	b_subPage = tool (1, "\xE2\x86\xB3", "Sous-page", "Nouvelle sous-page", 0);
	b_tpl = tool (1, "\xE2\x96\xA5", "Mod\xC3\xA8les", "Mod\xC3\xA8les de page\xE2\x80\xA6", 0);
	b_textTable = tool (1, "\xE2\x96\xA4", "Tableau", "Tableau dans le texte (Ctrl+Alt+T)", UTB_SEP);
	b_table = tool (1, "\xE2\x96\xA6", "Tableau calcul\xC3\xA9", "Tableau calcul\xC3\xA9 (les formules de Sheet)", 0);
	b_diagram = tool (1, "\xE2\x97\x87", "Diagramme", "Un diagramme dans la page (formes, liens ; double-clic pour le modifier)", 0);
	b_image = tool (1, "\xE2\x96\xA8", "Image", "Image\xE2\x80\xA6", UTB_SEP);
	b_file = tool (1, "\xE2\x8E\x98", "Fichier joint", "Fichier joint\xE2\x80\xA6", 0);
	b_link = tool (1, "\xF0\x9F\x94\x97", "Lien", "Lien (Ctrl+K)", UTB_SEP);
	b_date = tool (1, "\xF0\x9F\x93\x85", "Date", "Date (Alt+Maj+D)", UTB_SEP);
	b_time = tool (1, "\xE2\x8C\x9A", "Heure", "Heure (Alt+Maj+T)", 0);
	b_dateTime = tool (1, "\xE2\x8F\xB1", "Date et heure", "Date et heure (Alt+Maj+F)", 0);
	// Affichage
	b_navToggle = tool (2, "\xE2\x96\xA4", "Volet des carnets", "Montrer ou cacher le volet des carnets", UTB_TOGGLE);
	ui_w_set_value (b_navToggle, 1);
	for (int i = 0; i < 3; i++) { g_more[i] = ui_toolbar_add (g_tools[i], (long) "\xE2\x80\xA6", 0, 0); ui_w_tip (g_more[i], (long) TR ("Les autres outils")); }
}

static void layout_window (int w, int h)
{
	ui_fill (0, 0, w, h, jet (J_FACE));
	// row 1: the pane's button, the search, the tabs, the saved state (the window's buttons' place left free)
	ui_w_move (g_bSide, 8, 4, 32, 32);
	int sw = wclamp (w / 4, 180, 420);
	ui_w_move (g_search, 48, 4, sw, 32);
	int tx = 48 + sw + 24;
	ui_w_move (g_tabs, tx, 4, wmin (330, wmax (200, w - tx - CAP_W - 140)), 32);
	ui_w_move (g_saved, w - CAP_W - 120, 8, 110, 24);
	ui_fill (0, RIB1, w, 1, jet (J_LIGNE));
	for (int i = 0; i < 3; i++)
	{
		ui_w_move (g_tools[i], 0, RIB1 + 1, w, RIB2);
		ui_w_show (g_tools[i], i == g_tab);
		if (i == g_tab) place_row (i, RIB1 + 1 + 6, RIB2 - 12, w);
		else for (Tool &t : g_rowTools[i]) ui_w_show (t.w, false);
	}
	bool pocket = w < 900;						// (the Pi's 800 x 600, a narrow window: the pocket layout)
	if (pocket != g_column) { if (!pocket) column_leave (); g_column = pocket; if (pocket && g_navShown && !g_pocketOnce) g_navShown = false; g_pocketOnce = true; }
	ui_w_show (g_saved, !pocket || w >= 760);
	int top = RIB1 + 1 + RIB2, bottom = h - (pocket ? 0 : STATUS_H), x = 0;
	bool nav1 = g_navShown;						// (pocket: the drawer, sections and pages, over a narrowed page)
	ui_w_show (g_nav1, nav1); ui_w_show (g_nav1Head, nav1); ui_w_show (g_nav1Foot, nav1);
	if (nav1)
	{
		ui_fill (0, top, NAV1_W, bottom - top, jet (J_CREUX));
		ui_w_move (g_nav1Head, 0, top, NAV1_W - 1, 36);
		ui_w_move (g_nav1, 0, top + 36, NAV1_W - 1, bottom - top - 36 - 48);
		ui_w_move (g_nav1Foot, 0, bottom - 48, NAV1_W - 1, 48);
		ui_fill (NAV1_W - 1, top, 1, bottom - top, jet (J_LIGNE));
		x = NAV1_W;
	}
	bool nav2 = g_navShown || !pocket;
	int n2w = pocket ? wmin ((int) NAV2_W, wmax (200, w - x - 240)) : NAV2_W;
	ui_w_show (g_secHead, nav2); ui_w_show (g_pageAdd, nav2); ui_w_show (g_nav2, nav2);
	if (nav2)
	{
		ui_w_move (g_secHead, x, top, n2w - 1, SECHEAD_H);
		ui_w_move (g_pageAdd, x + 8, top + SECHEAD_H + 6, n2w - 16, 32);
		ui_w_move (g_nav2, x, top + SECHEAD_H + 44, n2w - 1, bottom - top - SECHEAD_H - 44);
		ui_fill (x + n2w - 1, top, 1, bottom - top, jet (J_LIGNE));
		x += n2w;
	}
	int tsw = g_tagShown ? TAGSUM_W : 0;
	ui_w_show (g_tagHead, g_tagShown); ui_w_show (g_tagScope, g_tagShown); ui_w_show (g_tagOpen, g_tagShown);
	ui_w_show (g_tagList, g_tagShown); ui_w_show (g_tagRefresh, g_tagShown);
	if (g_tagShown)
	{
		int px = w - TAGSUM_W;
		ui_fill (px, top, TAGSUM_W, bottom - top, jet (J_FACE));
		ui_fill (px, top, 1, bottom - top, jet (J_LIGNE));
		ui_w_move (g_tagHead, px + 1, top, TAGSUM_W - 1, 44);
		ui_w_move (g_tagScope, px + 16, top + 48, TAGSUM_W - 32, 32);
		ui_w_move (g_tagOpen, px + 16, top + 88, TAGSUM_W - 32, 24);
		ui_w_move (g_tagList, px + 1, top + 120, TAGSUM_W - 1, bottom - top - 120 - 52);
		ui_w_move (g_tagRefresh, px + 16, bottom - 44, 140, 32);
	}
	ui_w_move (g_pview, x, top, w - x - tsw, bottom - top);
	g_pvx = x; g_pvy = top;
	g_vw = w - x - tsw; g_vh = bottom - top;
	ui_w_show (g_status, !pocket);
	if (!pocket) ui_w_move (g_status, 0, bottom, w, STATUS_H);
	ui_view_dirty (g_pview); ui_view_dirty (g_secHead); ui_view_dirty (g_status);
	ui_w_draw (0);
	ui_view_flush ();
	ui_update_all ();
}
static long on_resize (long w, long h) { layout_window ((int) w, (int) h); return 0; }

static void build_window ()
{
	g_bSide = ui_pushbutton (0, 0, 32, 32, (long) "\xE2\x98\xB0", UB_GHOST);
	ui_w_tip (g_bSide, (long) TR ("Volet des carnets"));
	g_search = ui_textbox (0, 0, 100, 32, 0);
	ui_textbox_hint (g_search, (long) TR ("Rechercher (Ctrl+E)"));
	g_tabs = ui_segmented (0, 0, 300, 32, (long) TR ("Accueil|Insertion|Affichage"));
	ui_w_set_value (g_tabs, 0);
	g_saved = ui_label (0, 0, 110, 24, (long) TR ("Enregistré"), ULB_DIM | ULB_RIGHT);
	build_tools ();
	g_nav1Head = ui_view (0, 0, NAV1_W, 36, 0);
	ui_view_on (g_nav1Head, (long) nav1head_paint, (long) nav1head_mouse, 0, 0);
	ui_w_tip (g_nav1Head, (long) TR ("Nouveau carnet"));
	g_nav1 = ui_list (0, 0, 10, 10, UL_SIDEBAR | UL_NOSORT);
	ui_list_cell (g_nav1, (long) nav1_cell);
	g_nav1Foot = ui_view (0, 0, NAV1_W, 48, 0);
	ui_view_on (g_nav1Foot, (long) nav1foot_paint, (long) nav1foot_mouse, 0, 0);
	g_secHead = ui_view (0, 0, 10, SECHEAD_H, 0);
	ui_view_on (g_secHead, (long) sechead_paint, 0, 0, 0);
	g_pageAdd = ui_pushbutton (0, 0, 10, 32, (long) TR ("+ Ajouter une page"), UB_GHOST);
	g_nav2 = ui_list (0, 0, 10, 10, UL_NOSORT);
	ui_list_cell (g_nav2, (long) nav2_cell);
	page_create_view (0, 0, 10, 10);
	g_tagHead = ui_view (0, 0, TAGSUM_W, 44, 0);
	ui_view_on (g_tagHead, (long) tagsum_head_paint, (long) tagsum_head_mouse, 0, 0);
	g_tagScope = ui_dropdown (0, 0, 300, 32, (long) TR ("Cette section|Ce carnet|Tous les carnets"));
	ui_w_set_value (g_tagScope, 1);
	g_tagOpen = ui_checkbox (0, 0, 300, 24, (long) TR ("Seulement les \xC3\xA9l\xC3\xA9ments non coch\xC3\xA9s"), 1);
	g_tagList = ui_list (0, 0, 10, 10, UL_NOSORT);
	ui_list_cell (g_tagList, (long) tagsum_cell);
	g_tagRefresh = ui_pushbutton (0, 0, 140, 32, (long) TR ("Actualiser"), 0);
	g_status = ui_view (0, 0, 10, STATUS_H, 0);
	ui_view_on (g_status, (long) status_paint, 0, 0, 0);
	ui_menu ((long) MENUS);
}

// A widget's event.
static void on_widget (long w, long code)
{
	if (w == g_pview && code == UN_CONTEXT)	// (the right button on the page)
	{
		page_context ((int) ui_ev_field (&ui, EV_X) - g_pvx, (int) ui_ev_field (&ui, EV_Y) - g_pvy);
		return;
	}
	for (int i = 0; i < 3; i++) if (w == g_more[i] && code == UN_ACTIVATE) { more_menu (i); return; }
	if (w == g_bSide && code == UN_ACTIVATE) toggle_nav ();
	else if (w == g_tabs && code == UN_CHANGE) { g_tab = (int) ui_w_get_value (g_tabs); layout_window ((int) ui.w, (int) ui.h); }
	else if ((w == g_tagScope && code == UN_CHANGE) || (w == g_tagRefresh && code == UN_ACTIVATE)) { tagsum_scan (); tagsum_fill (); }
	else if (w == g_tagOpen && code == UN_CHANGE) tagsum_fill ();
	else if (w == g_tagList && (code == UN_CHANGE || code == UN_ACTIVATE))
	{
		long r = ui_w_get_value (g_tagList);
		if (r >= 0 && r < (long) g_tagRows.size () && g_tagRows[(size_t) r].item >= 0)
		{ TagItem it = g_tagItems[(size_t) g_tagRows[(size_t) r].item]; open_page_id (it.nb, it.sec, it.pid); }
	}
	else if (w == g_search && code == UN_ACTIVATE) search ((const char *) ui_w_get_text (g_search));
	else if (w == g_pageAdd && code == UN_ACTIVATE) { end_search (); new_page (false); }
	else if (w == g_nav1 && (code == UN_CHANGE || code == UN_ACTIVATE || code == UN_CONTEXT))
	{
		long r = ui_w_get_value (g_nav1);
		if (r < 0 || r >= (long) g_rows.size ()) return;
		NavRow row = g_rows[(size_t) r];
		Notebook *nb = g_nbs[(size_t) row.nb];
		if (row.kind == NR_NOTEBOOK && code != UN_CONTEXT)
		{
			bool folded = nb_folded (nb);
			if (folded) { for (size_t i = 0; i < g_closedNb.size (); i++) if (g_closedNb[i] == nb->path) { g_closedNb.erase (g_closedNb.begin () + (long) i); break; } }
			else g_closedNb.push_back (nb->path);
			nav1_fill ();
		}
		else if (row.kind == NR_GROUP && code != UN_CONTEXT)
		{
			bool folded = group_folded (nb, row.group);
			if (folded) { for (size_t i = 0; i < nb->closedGroups.size (); i++) if (nb->closedGroups[i] == row.group) { nb->closedGroups.erase (nb->closedGroups.begin () + (long) i); break; } }
			else nb->closedGroups.push_back (row.group);
			notebook_save (*nb);
			nav1_fill ();
		}
		else if (row.kind == NR_TRASH) show_trash (row.nb);
		else if (row.kind == NR_SECTION)
		{
			if (g_trashShown || g_mode != VM_PAGE || row.nb != g_nb || row.sec != g_sec) select_section (row.nb, row.sec);
			if (code == UN_CONTEXT)
			{
				static const char ITEMS[] = "Renommer\0Couleur de la section\0Nouvelle section\0-\0Supprimer la section\0";
				char t[200]; int n = 0;
				for (const char *p = ITEMS; *p; p += strlen (p) + 1) { const char *s = TR (p); size_t l = strlen (s); memcpy (t + n, s, l + 1); n += (int) l + 1; }
				t[n] = 0;
				long k = ui_popup_local (ui_ev_field (&ui, EV_X), ui_ev_field (&ui, EV_Y), (long) t, 240);
				if (k == 0) rename_section (); else if (k == 1) section_color (); else if (k == 2) new_section (false); else if (k == 4) delete_section ();
			}
		}
		else if (row.kind == NR_NOTEBOOK && code == UN_CONTEXT)
		{
			static const char ITEMS[] = "Nouvelle section\0Nouveau groupe de sections\0-\0Fermer le carnet\0";
			char t[200]; int n = 0;
			for (const char *p = ITEMS; *p; p += strlen (p) + 1) { const char *s = TR (p); size_t l = strlen (s); memcpy (t + n, s, l + 1); n += (int) l + 1; }
			t[n] = 0;
			if (row.nb != g_nb) select_section (row.nb, nb->secs.empty () ? -1 : 0);
			long k = ui_popup_local (ui_ev_field (&ui, EV_X), ui_ev_field (&ui, EV_Y), (long) t, 260);
			if (k == 0) new_section (false); else if (k == 1) new_section (true); else if (k == 3) close_notebook ();
		}
	}
	else if (w == g_nav2 && (code == UN_CHANGE || code == UN_ACTIVATE || code == UN_CONTEXT))
	{
		long r = ui_w_get_value (g_nav2);
		if (g_searching) { open_hit ((int) r); return; }
		if (g_trashShown) { if (r >= 0 && r != g_trashSel) show_trash_entry ((int) r); return; }
		if (r >= 0 && r != g_pg) show_page_at ((int) r);
		if (code != UN_CONTEXT && r >= 0) drawer_close ();		// (pocket: the drawer closes)
		if (code == UN_CONTEXT && r >= 0)
		{
			static const char ITEMS[] = "Nouvelle page dessous\0Nouvelle sous-page\0-\0Abaisser en sous-page\0Remonter d'un niveau\0Monter\0Descendre\0-\0Supprimer la page\0";
			char t[300]; int n = 0;
			for (const char *p = ITEMS; *p; p += strlen (p) + 1) { const char *s = TR (p); size_t l = strlen (s); memcpy (t + n, s, l + 1); n += (int) l + 1; }
			t[n] = 0;
			long k = ui_popup_local (ui_ev_field (&ui, EV_X), ui_ev_field (&ui, EV_Y), (long) t, 260);
			switch (k) { case 0: new_page (false); break; case 1: new_page (true); break; case 3: page_level (1); break; case 4: page_level (-1); break;
			             case 5: page_move (-1); break; case 6: page_move (1); break; case 8: delete_page (); break; }
		}
	}
	else if (code == UN_ACTIVATE || code == UN_CHANGE)
	{
		if (w == b_undo) command (M_UNDO); else if (w == b_redo) command (M_REDO);
		else if (w == b_paste) command (M_PASTE); else if (w == b_cut) command (M_CUT); else if (w == b_copy) command (M_COPY);
		else if (w == b_bold) command (M_BOLD); else if (w == b_italic) command (M_ITALIC); else if (w == b_under) command (M_UNDER); else if (w == b_strike) command (M_STRIKE);
		else if (w == b_clearf) command (M_CLEARF);
		else if (w == b_bullets) command (M_BULLETS); else if (w == b_numbers) command (M_NUMBERS);
		else if (w == b_indent) command (M_INDENT); else if (w == b_outdent) command (M_OUTDENT);
		else if (w == b_secure) command (M_SECURE);
		else if (w == b_tagsum) command (M_TAGSUM);
		else if (w == b_todo) command (M_TAG0 + (int) TAG_TODO); else if (w == b_important) command (M_TAG0 + (int) TAG_IMPORTANT); else if (w == b_question) command (M_TAG0 + (int) TAG_QUESTION);
		else if (w == g_style) { static const int ST[] = { ST_NORMAL, ST_H1, ST_H2, ST_H3, ST_QUOTE, ST_CODE }; long v = ui_w_get_value (g_style); if (v >= 0 && v < 6) cmd_style (ST[v]); }
		else if (w == g_tagMenu) { static const int TG[] = { -1, TAG_REMEMBER, TAG_DEFINITION, TAG_IDEA, TAG_CONTACT, TAG_ADDRESS, TAG_PHONE, 0 }; long v = ui_w_get_value (g_tagMenu); if (v > 0 && v < 8) cmd_tag (TG[v]); ui_w_set_value (g_tagMenu, 0); }
		else if (w == g_color) cmd_color ((unsigned) ui_w_get_value (g_color), false);
		else if (w == g_hilite) cmd_color ((unsigned) ui_w_get_value (g_hilite), true);
		else if (w == b_newPage) command (M_NEWPAGE); else if (w == b_subPage) command (M_SUBPAGE);
		else if (w == b_table) command (M_TABLE);
		else if (w == b_tpl) command (M_TEMPLATES);
		else if (w == b_textTable) command (M_TEXTTABLE);
		else if (w == b_diagram) command (M_DIAGRAM);
		else if (w == b_image) command (M_IMAGE); else if (w == b_file) command (M_FILE);
		else if (w == b_link) command (M_LINK); else if (w == b_date) command (M_DATE); else if (w == b_time) command (M_TIME); else if (w == b_dateTime) command (M_DATETIME);
		else if (w == b_navToggle) toggle_nav ();
		else return;
		if (g_act) ui_w_focus (g_pview);
		refresh_tools ();
	}
}

// Sheet's clock (TODAY, NOW): the system's, in UTC.
static void sheet_clock (int *y, int *mo, int *d, int *h, int *mi, int *sec)
{
	time_t t = time (0); struct tm tm; gmtime_r (&t, &tm);
	*y = tm.tm_year + 1900; *mo = tm.tm_mon + 1; *d = tm.tm_mday; *h = tm.tm_hour; *mi = tm.tm_min; *sec = tm.tm_sec;
}
static void quit ()
{
	mask_all ();
	wipe (g_pwCache);
	save_page ();
	open_list_write (g_nbs);
	for (Notebook *nb : g_nbs) notebook_unlock (*nb);
}

int main (int argc, char **argv)
{
	if (!uikit_open (&ui) || !documentkit_kit_open () || !archivekit_kit_open ()) return 1;	// (the XML of the pages; Letters' code)
	char dict[96];
	snprintf (dict, sizeof dict, "/apps/%s.app/lang-%s.txt", APP, (const char *) ui_lang ());
	ui_tr_load ((long) dict);
	s_jet = (const unsigned *) ui_tokens ();
	STYLES = FOLIO_STYLES;				// (Letters' engine with Folio's fonts)
	doc_init (g_doc);
	L.zoom = 100;
	g_onChange = on_edit;
	g_appField = app_field;			// (secured passages: secure.h)
	g_extFree = [] (Box *b) { if (b->kind == BK_DIAGRAM) diag_obj_free (b); else sheet_obj_free (b); };	// (pieces of Sheet: sheetobj.h; diagrams: diagobj.h)
	dga::s_jet = s_jet;				// (the diagrams' canvas: the same theme)
	g_diagDraw = diag_draw; g_diagMouse = diag_mouse; g_diagKey = diag_key; g_diagMenu = diag_menu; g_diagStop = diag_stop;
	g_diagEditing = [] (Box *b) { return b->ext && ((DiagObj *) b->ext)->editing; };
	g_sheetLayout = sheet_layout; g_sheetDraw = sheet_draw; g_sheetMouse = sheet_mouse; g_sheetKey = sheet_key; g_sheetMenu = sheet_menu;
	g_sheetOnLabel = [] (Box *b, int x) { int bx = open_btn_x (b); return x >= bx && x < bx + open_btn_w (); };
	ss::g_now = sheet_clock;
	ss::fn_init ();
	g_onSecure = on_secure;
	g_onPageTouch = drawer_close;
	g_onPageLink = open_page_by_title;
	g_onBanner = on_banner;
	g_onWikiStart = wiki_choose;
	g_secureShown = [] (const char *id) { return g_revealed.count (id) != 0; };
	g_onPageChange = on_page_change;

	long scr[4] = { 1024, 768, 0, 0 };
	ui_screen ((long) scr);
	int sw = (int) scr[0], sh = (int) (scr[1] - scr[2] - scr[3]);
	int w = sw <= 1280 ? sw - 40 : wmin (sw - 120, 1600), h = sw <= 1280 ? sh - 40 : wmin (sh - 80, 1000);
	if (ui_window_ex (-1, -1, w, h, (long) "Folio", WF_RESIZABLE) <= 0) return 1;
	if (sw <= 1280) ui_maximize ();		// (a small screen: all of it)
	ui_min_size (640, 420);
	ui_on_resize ((long) on_resize, 0);
	build_window ();

	for (const std::string &p : open_list_read ()) open_notebook (p, false);
	if (argc > 1 && argv[1][0]) open_notebook (argv[1], true);
	else if (!g_nbs.empty ()) select_section (0, g_nbs[0]->secs.empty () ? -1 : 0);
	if (g_nbs.empty ()) g_emptyText = TR ("Bienvenue dans Folio. Créez votre premier carnet : Fichier › Nouveau carnet… (ou le + du volet des carnets). Il aura une section « Notes rapides » ; tout s'enregistre seul.");
	nav1_fill ();
	layout_window ((int) ui.w, (int) ui.h);
	refresh_tools ();
	if (g_nbs.empty ()) new_notebook ();

	for (;;)
	{
		long t = ui_event (50);
		if (t == WEV_CLOSE) break;
		if (t == WEV_MENU) command (ui_ev_field (&ui, EV_CODE));
		else if (t == WEV_DROP && g_page)					// (files dropped from Files: where they fell on the page)
		{
			static char b[2048];
			long kind = 0, n = uikit_drop_get (b, sizeof b - 1, &kind);
			int ex = (int) ui_ev_field (&ui, EV_X) - g_pvx, ey = (int) ui_ev_field (&ui, EV_Y) - g_pvy;
			if (n > 0 && kind == UDT_FILES)
			{
				b[n] = 0;
				bool in = ex >= 0 && ey >= 0 && ex < g_vw && ey < g_vh;
				act_leave ();
				paths_add (b, in ? ex : -1, in ? ey + g_sy : -1);
				ui_view_dirty (g_pview);
			}
			else if (n > 0 && kind == UDT_TEXT && g_act) { b[n] = 0; insert_text (b); }
		}
		else if (t > 0)
		{
			long code = 0, taken = 0;
			long wid = uikit_w_event (&code, &taken);
			if (code) on_widget (wid, code);
			if (t == WEV_KEY && ui_ev_field (&ui, EV_KIND) && !taken)
			{
				if (ui_ev_field (&ui, EV_CODE) == KEY_ESC && g_searching) end_search ();
				long id = ui_menu_key (0);
				if (id >= 0) command (id);
			}
		}
		else ui_w_idle ();
		// the caret blinks; the page is written a second after the last change
		if (g_act && ticks () - g_blinkAt >= 53) { g_caretOn = !g_caretOn; g_blinkAt = ticks (); ui_view_dirty (g_pview); }
		if (g_page && g_page->dirty && ticks () - g_page->changedAt >= 100) save_page ();
		bool shownBefore = !g_revealed.empty ();
		secure_tick ();
		sheet_tick ();
		diag_tick ();
		if (shownBefore != !g_revealed.empty ()) status_dirty ();			// (shown, or just masked again)
		else if (shownBefore) { static unsigned last; if (ticks () - last >= 100) { last = ticks (); status_dirty (); } }
		ui_view_flush ();
	}
	quit ();
	return 0;
}
