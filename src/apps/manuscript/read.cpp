//
// read.cpp -- le mode lecture : le roman en pages, comme un livre (une ou deux colonnes), son sommaire
//
// Un chapitre a la fois est mis en lignes ; une page montre les siennes, une autre taille ou une autre fenetre garde le
// passage qu'on lit. Tourner la page fait suivre la scene ouverte : quitter la lecture ramene la ou l'on en etait.
//
#include "ui.h"
#include <algorithm>
#include <memory>

long g_readView;
enum { CONTENTS_W = 300, HEAD = 46, FEET = 40, GUTTER = 72 };
enum { LN_BLANK, LN_TITLE, LN_BREAK, LN_ROW };
struct Ln { int kind, scene, para, row; };				// scene : dans s_pages
static struct { int part = -1, chapter = -1; } s_at;			// le chapitre montre
static std::vector<std::unique_ptr<Page> > s_pages;			// ses scenes, mises en lignes
static std::vector<int> s_ids;
static std::vector<std::vector<Ln> > s_leaves;				// ses pages
static int s_leaf, s_w = 10, s_h = 10, s_colW, s_cols = 1, s_rows = 1, s_left, s_top;
static bool s_contents;
static int s_cTop, s_cAll;
static Hots s_hots;

void read_dirty () { ui_view_dirty (g_readView); }
bool read_contents_on () { return s_contents; }
static const Chapter *chapter () { return s_at.part >= 0 && s_at.part < (int) g.novel.parts.size () && s_at.chapter >= 0 && s_at.chapter < (int) g.novel.parts[s_at.part].chapters.size () ? &g.novel.parts[s_at.part].chapters[s_at.chapter] : 0; }
static int title_rows () { return 7; }
static void measure_view ()
{
	const int x = s_contents ? CONTENTS_W : 0, w = s_w - x;
	const int want = g.size * 29, side = 48;				// (une soixantaine de signes par ligne)
	s_cols = w >= want * 2 + GUTTER + side * 2 - g.size * 8 ? 2 : 1;
	s_colW = std::max (160, std::min (want, (w - side * 2 - (s_cols - 1) * GUTTER) / s_cols));
	s_left = x + (w - s_cols * s_colW - (s_cols - 1) * GUTTER) / 2;
	const int rh = g.size * 8 / 5;
	s_rows = std::max (3, (s_h - HEAD - FEET) / rh);
	s_rows = std::min (s_rows, 38);
	s_top = HEAD + (s_h - HEAD - FEET - s_rows * rh) / 2;
}
// le chapitre -> ses pages
static void lay ()
{
	s_pages.clear (); s_ids.clear (); s_leaves.clear ();
	const Chapter *c = chapter ();
	if (!c) return;
	measure_view ();
	std::vector<Ln> all;
	for (int i = 0; i < title_rows (); i++) all.push_back ({ LN_TITLE, -1, 0, i });
	for (const Scene &s : c->scenes)
	{
		if (trim (*s.text).empty ()) continue;
		std::unique_ptr<Page> p (new Page);
		page_metrics (*p, s_colW);
		p->set (*s.text);
		const int k = (int) s_pages.size ();
		if (k) for (int kind : { LN_BLANK, LN_BREAK, LN_BLANK }) all.push_back ({ kind, k, 0, 0 });
		for (size_t a = 0; a < p->paras.size (); a++)
		{
			const Para &x = p->paras[a];
			if (x.kind == BK_HEAD && a) all.push_back ({ LN_BLANK, k, (int) a, 0 });
			for (size_t r = 0; r < x.rows.size (); r++) all.push_back ({ LN_ROW, k, (int) a, (int) r });
			if (x.kind == BK_HEAD) all.push_back ({ LN_BLANK, k, (int) a, 0 });
		}
		s_pages.push_back (std::move (p));
		s_ids.push_back (s.id);
	}
	for (size_t i = 0; i < all.size (); )
	{
		std::vector<Ln> leaf;
		while (i < all.size () && all[i].kind == LN_BLANK) i++;		// (pas de blanc en haut d'une page)
		while (i < all.size () && (int) leaf.size () < s_rows) leaf.push_back (all[i++]);
		// un intertitre ne reste pas seul en bas
		size_t keep = leaf.size ();
		while (i < all.size () && keep > 1 && (leaf[keep - 1].kind == LN_BLANK || leaf[keep - 1].kind == LN_BREAK || (leaf[keep - 1].kind == LN_ROW && s_pages[leaf[keep - 1].scene]->paras[leaf[keep - 1].para].kind == BK_HEAD))) keep--;
		if (keep > 1 && keep < leaf.size ()) { i -= leaf.size () - keep; leaf.resize (keep); }
		if (!leaf.empty ()) s_leaves.push_back (leaf);
	}
	if (s_leaves.empty ()) s_leaves.push_back ({});
}
static size_t row_at (const Ln &l) { const Para &p = s_pages[l.scene]->paras[l.para]; return p.at + (size_t) p.rows[l.row].a; }
static void follow ()							// la scene ouverte suit la page
{
	int id = 0;
	size_t at = 0;
	for (int k = s_leaf; k < s_leaf + s_cols && k < (int) s_leaves.size () && !id; k++)
		for (const Ln &l : s_leaves[k]) if (l.kind == LN_ROW) { id = s_ids[l.scene]; at = s_pages[l.scene]->md_at (row_at (l)); break; }
	const Chapter *c = chapter ();
	if (!id && c && c->scenes.size ()) id = c->scenes[0].id;
	if (!id) return;
	g.scene = id;
	page_sync ();
	g.page.go (g.page.at_md (at), false);
	redraw_all ();
}
static void seek (int scene, size_t at)					// la page ou est ce passage
{
	s_leaf = 0;
	for (size_t k = 0; k < s_leaves.size (); k++) for (const Ln &l : s_leaves[k])
	{
		if (l.kind != LN_ROW || s_ids[l.scene] != scene) continue;
		if (at < 1 && k <= 1 && !l.scene) return;			// (le debut du chapitre : avec son titre)
		if (row_at (l) <= s_pages[l.scene]->at_md (at)) s_leaf = (int) k; else return;
	}
}
static void even () { s_leaf -= s_leaf % s_cols; }
void read_open (int scene, size_t at)
{
	Where w = find_scene (g.novel, scene);
	if (!w.ok ()) return;
	s_at.part = w.part; s_at.chapter = w.chapter;
	lay ();
	seek (scene, at);
	even ();
	follow ();
	if (s_contents) s_cTop = -1;						// (le sommaire vient au chapitre)
}
void read_again () { if (g.reading) read_open (g.scene, g.page.md_at (g.page.caret)); }
void read_contents () { s_contents = !s_contents; s_cTop = -1; read_again (); }
static bool go_chapter (int by)
{
	int no = chapter_number (g.novel, s_at.part, s_at.chapter) + by;
	Where w;
	if (no < 1 || !chapter_at (g.novel, no, &w)) return false;
	s_at.part = w.part; s_at.chapter = w.chapter;
	lay ();
	s_leaf = 0;
	return true;
}
void read_turn (int by)
{
	if (by > 0) { if (s_leaf + s_cols < (int) s_leaves.size ()) s_leaf += s_cols; else if (!go_chapter (1)) return; }
	else if (s_leaf > 0) s_leaf = std::max (0, s_leaf - s_cols);
	else { if (!go_chapter (-1)) return; s_leaf = (int) s_leaves.size () - 1; even (); }
	if (s_contents) s_cTop = -1;
	follow ();
}
void read_line (Str &left, Str &right)
{
	const Chapter *c = chapter ();
	if (!c) return;
	int all = std::max (1, novel_words (g.novel)), before = 0, here = 0, rest = 0;
	for (size_t p = 0; p < g.novel.parts.size (); p++) for (size_t k = 0; k < g.novel.parts[p].chapters.size (); k++)
		if ((int) p < s_at.part || ((int) p == s_at.part && (int) k < s_at.chapter)) for (const Scene &s : g.novel.parts[p].chapters[k].scenes) before += scene_words (s);
	for (const Scene &s : c->scenes) here += scene_words (s);
	const int n = (int) s_leaves.size (), last = std::min (n, s_leaf + s_cols);
	rest = here * (n - s_leaf) / std::max (1, n);
	left = fmt (TR ("Page %d sur %d du chapitre"), last, n);
	int pc = last >= n && before + here >= all ? 100 : (int) ((before + (long) here * s_leaf / std::max (1, n)) * 100 / all);
	right = fmt (TR ("%d %% du roman, fin du chapitre dans %d min"), pc, std::max (1, (rest + 115) / 230));
}

// ---- le dessin -----------------------------------------------------------------------------------------------------------------------
static void centered (const Str &t, int x, int w, int y, unsigned c, int size, long font)
{
	int tw = std::min (w, (int) ui_text_width ((long) t.c_str (), size, font));
	ui_text_fit ((long) t.c_str (), x + (w - tw) / 2, y, c, size, font, w);
}
static void paint_title (int x, int y)
{
	const Part &p = g.novel.parts[s_at.part];
	const Chapter &c = p.chapters[s_at.chapter];
	const int rh = g.size * 8 / 5;
	Str over;
	if (s_at.chapter == 0 && p.opens) over = book_label (g.novel, s_at.part);
	if (s_at.chapter == 0 && !p.title.empty ()) over += (over.empty () ? "" : " \xE2\x80\x94 ") + p.title;
	if (!over.empty ()) centered (over, x, s_colW, y + rh, jet (TJ_TEXT2), g.size, serif (PS_ITALIC));
	Str n = fmt (TR ("Chapitre %d"), chapter_shown (g.novel, s_at.part, s_at.chapter));
	if (c.title.empty ()) { centered (n, x, s_colW, y + rh * 4, jet (TJ_TEXT1), g.size * 8 / 5, serif ()); return; }
	centered (n, x, s_colW, y + rh * 5 / 2, jet (TJ_TEXT2), 13, F_UI ());
	centered (c.title, x, s_colW, y + rh * 4, jet (TJ_TEXT1), g.size * 8 / 5, serif ());
}
static void paint_contents (int h)
{
	Hots &H = s_hots;
	ui_fill (0, 0, CONTENTS_W, h, jet (TJ_SUNKEN));
	ui_fill (CONTENTS_W - 1, 0, 1, h, jet (TJ_LINE));
	ui_clip (0, 0, CONTENTS_W - 1, h);
	auto walk = [&] (bool draw)					// -> la place du chapitre lu
	{
		int y = 12, mine = 0;
		for (size_t p = 0; p < g.novel.parts.size (); p++)
		{
			const Part &q = g.novel.parts[p];
			if (q.opens) { if (draw) ui_text_fit ((long) book_label (g.novel, (int) p).c_str (), 16, y - s_cTop + 22, jet (TJ_TEXT1), 16, serif (PS_BOLD), CONTENTS_W - 32); y += 34; }
			if (part_shown (g.novel, (int) p)) { if (draw) ui_text_fit ((long) (q.title.empty () ? TR ("Sans titre") : q.title.c_str ()), 16, y - s_cTop + 20, jet (TJ_TEXT2), 15, serif (PS_ITALIC), CONTENTS_W - 32); y += 30; }
			for (size_t c = 0; c < q.chapters.size (); c++)
			{
				bool on = (int) p == s_at.part && (int) c == s_at.chapter;
				if (on) mine = y;
				int ry = y - s_cTop;
				y += 28;
				if (!draw || ry > h || ry + 28 < 0) continue;
				if (on) ui_fill (0, ry, CONTENTS_W - 1, 28, ui_mix (jet (TJ_SUNKEN), jet (TJ_ACCENT), 44));
				else if (H.hover (0, ry, CONTENTS_W - 1, 28)) ui_fill (0, ry, CONTENTS_W - 1, 28, jet (TJ_HOVER));
				Str n = std::to_string (chapter_shown (g.novel, (int) p, (int) c));
				ui_text ((long) n.c_str (), 40 - ui_text_width ((long) n.c_str (), 13, F_UI ()), ry + 19, jet (TJ_TEXT2), 13, F_UI (), 0);
				ui_text_fit ((long) (q.chapters[c].title.empty () ? TR ("Sans titre") : q.chapters[c].title.c_str ()), 50, ry + 19, on ? accent () : jet (TJ_TEXT1), 14, F_UI (), CONTENTS_W - 62);
				int id = q.chapters[c].scenes.size () ? q.chapters[c].scenes[0].id : 0;
				if (id) H.add (0, ry, CONTENTS_W - 1, 28, [id] { read_open (id, 0); page_focus (); });
			}
		}
		s_cAll = y + 12;
		return mine;
	};
	if (s_cTop < 0) s_cTop = walk (false) - h / 3;
	else walk (false);
	s_cTop = std::max (0, std::min (s_cTop, s_cAll - h));
	walk (true);
	ui_clip (0, 0, 0, 0);
}
static void arrow (int x, int y, int by, bool hot)
{
	if (hot) ui_rbox (x, y, 32, 32, 8, jet (TJ_HOVER), jet (TJ_HOVER));
	int a = x + (by > 0 ? 13 : 19), b = x + (by > 0 ? 19 : 13);
	unsigned c = jet (hot ? TJ_TEXT1 : TJ_TEXT3);
	ui_vp_line (a * 16, (y + 9) * 16, b * 16, (y + 16) * 16, 28, c);
	ui_vp_line (b * 16, (y + 16) * 16, a * 16, (y + 23) * 16, 28, c);
}
static void read_paint (long, long w, long h)
{
	Hots &H = s_hots;
	H.v.clear ();
	const unsigned bg = jet (TJ_SURFACE);
	ui_fill (0, 0, w, h, bg);
	const Chapter *c = chapter ();
	if (!c || s_leaves.empty ()) return;
	const int rh = g.size * 8 / 5, x0 = s_contents ? CONTENTS_W : 0, mid = x0 + ((int) w - x0) / 2;
	// tourner : toute la moitie de la page, la fleche au bord
	bool first = s_leaf == 0 && chapter_number (g.novel, s_at.part, s_at.chapter) == 1, last = s_leaf + s_cols >= (int) s_leaves.size () && chapter_number (g.novel, s_at.part, s_at.chapter) == chapter_count (g.novel);
	bool hl = H.hover (x0, 0, mid - x0, (int) h), hr = H.hover (mid, 0, (int) w - mid, (int) h);
	if (!first) { H.add (x0, 0, mid - x0, (int) h, [] { read_turn (-1); page_focus (); }); arrow (x0 + 8, (int) h / 2 - 16, -1, hl); }
	if (!last) { H.add (mid, 0, (int) w - mid, (int) h, [] { read_turn (1); page_focus (); }); arrow ((int) w - 40, (int) h / 2 - 16, 1, hr); }
	for (int col = 0; col < s_cols && s_leaf + col < (int) s_leaves.size (); col++)
	{
		const int x = s_left + col * (s_colW + GUTTER), no = s_leaf + col;
		// en haut de la page : le roman a gauche, le chapitre a droite
		if (no) centered (s_cols == 2 && col == 0 ? g.novel.title : c->title.empty () ? fmt (TR ("Chapitre %d"), chapter_shown (g.novel, s_at.part, s_at.chapter)) : c->title, x, s_colW, std::max (20, s_top - 20), jet (TJ_TEXT3), 13, serif (PS_ITALIC));
		int y = s_top;
		for (const Ln &l : s_leaves[no])
		{
			if (l.kind == LN_TITLE && l.row == 0) paint_title (x, y);
			if (l.kind == LN_BREAK) for (int i = -1; i <= 1; i++) ui_vp_disc ((x + s_colW / 2 + i * 14) * 16, (y + rh / 2) * 16, 28, jet (TJ_TEXT3));
			if (l.kind == LN_ROW) draw_row (*s_pages[l.scene], s_pages[l.scene]->paras[l.para], (size_t) l.row, x, y, true);
			y += rh;
		}
		if (s_pages.empty ()) centered (TR ("Rien d'écrit dans ce chapitre."), x, s_colW, s_top + rh * (title_rows () + 1), jet (TJ_TEXT3), g.size, serif (PS_ITALIC));
		centered (std::to_string (no + 1), x, s_colW, std::min ((int) h - 12, s_top + s_rows * rh + 26), jet (TJ_TEXT3), 12, F_UI ());
	}
	if (s_cols == 2) ui_fill (s_left + s_colW + GUTTER / 2, s_top, 1, s_rows * rh, jet (TJ_LINE));
	if (s_contents) paint_contents ((int) h);
}
static long read_mouse (long v, long k, long x, long y, long i) { if (k == 1) page_focus (); return s_hots.mouse (v, k, x, y, i); }
static long read_wheel (long, long n)
{
	if (s_contents && s_hots.mx >= 0 && s_hots.mx < CONTENTS_W) { s_cTop = std::max (0, s_cTop - (int) n * 56); read_dirty (); return 0; }
	static double was;						// (un pave tactile en envoie dix pour un geste)
	double t = now_s ();
	if (n && t - was > 0.15) { was = t; read_turn (n < 0 ? 1 : -1); }
	return 0;
}
static long read_key (long, long code, long ch, long mods)
{
	if (mods & (UI_MOD_CTRL | UI_MOD_ALT)) return -1;
	switch (code)
	{
	case KEY_RIGHT: case KEY_DOWN: case KEY_PGDN: read_turn (1); return 0;
	case KEY_LEFT: case KEY_UP: case KEY_PGUP: case KEY_BACKSPACE: read_turn (-1); return 0;
	case KEY_HOME: s_leaf = 0; follow (); return 0;
	case KEY_END: s_leaf = (int) s_leaves.size () - 1; even (); follow (); return 0;
	case KEY_ENTER: later ([] { show_read (false); }); return 0;		// (corriger ici)
	}
	if (ch == ' ') { read_turn (mods & UI_MOD_SHIFT ? -1 : 1); return 0; }
	return -1;
}
void read_init ()
{
	g_readView = ui_view (0, 0, 10, 10, UVW_FOCUS);
	ui_view_on (g_readView, (long) read_paint, (long) read_mouse, (long) read_key, (long) read_wheel);
}
void read_place (int x, int y, int w, int h)
{
	bool other = w != s_w || h != s_h;
	s_w = w; s_h = h;
	view_place (g_readView, x, y, w, h);
	if (other) read_again ();
}
