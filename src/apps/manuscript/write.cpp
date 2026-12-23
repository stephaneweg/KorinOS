//
// write.cpp -- la page ou l'on ecrit, et le plan a sa gauche
//
#include "ui.h"
#include <algorithm>

long g_pageView, g_planView;

// ---- la page ---------------------------------------------------------------------------------------------------------------------
enum { TOP_PAD = 34, BAR_H = 40 };
static long s_bar;
static Hots s_barHots;
static int s_bx, s_by;						// ou est la barre dans la fenetre
static int s_w = 10, s_h = 10, s_x, s_y, s_scroll, s_colX;
static bool s_drag, s_on = true;
static double s_blink;
static Hots s_hots;
static struct { int kind; size_t caret; double t; } s_last;		// la frappe en cours : une seule annulation

static int text_size (int st) { return st & PS_HEAD ? g.size * 5 / 4 : g.size; }
static long text_font (int st) { return serif ((st & 3) | (st & PS_HEAD ? PS_BOLD : 0)); }
static int measure (const char *s, int n, int st) { return (int) ui_text_prefix ((long) s, n, text_size (st), text_font (st)); }
static int title_h () { return TOP_PAD + 22 + g.size * 2 + 14; }
static int total_h () { return title_h () + g.page.rows () * g.page.row_h + 60 + s_h / 3; }
static void clamp () { s_scroll = std::max (0, std::min (s_scroll, total_h () - s_h)); }

void page_dirty () { ui_view_dirty (g_pageView); ui_view_dirty (s_bar); }
void page_focus () { if (g.reading) { ui_w_focus (g_readView); return; } if (g.cards) { ui_w_focus (g_cardsView); return; } ui_w_focus (g_pageView); s_on = true; s_blink = now_s (); }
static void place_text ()
{
	int col = std::min (s_w - 72, g.size * 31);
	s_colX = (s_w - col) / 2;
	page_metrics (g.page, col);
	g.page.layout ();
	clamp ();
}
void page_font () { g.page.forget (); place_text (); page_reveal (); read_again (); }
void page_sync ()
{
	const Scene *s = scene_at (g.novel, g.scene);
	if (!s) return;
	static int shown;
	if (shown == g.scene && *s->text == g.page.md) return;
	if (shown == g.scene)
	{
		// la meme scene, changee ailleurs : le curseur garde sa place dans ce qui n'a pas bouge
		const Str a = g.page.md, &b = *s->text;
		size_t c = g.page.md_at (g.page.caret), p = 0;
		while (p < a.size () && p < b.size () && a[p] == b[p]) p++;
		if (c > p) c = a.size () - c <= b.size () ? std::max (p, b.size () - (a.size () - c)) : b.size ();
		g.page.set (b, c);
	}
	else { g.page.set (*s->text, 0); s_scroll = 0; }
	shown = g.scene;
	s_last.kind = 0;
	clamp ();
	page_dirty ();
}
void page_reveal ()
{
	int x, row;
	g.page.where (g.page.caret, &x, &row);
	int y = title_h () + row * g.page.row_h, m = g.page.row_h * 2;
	if (row == 0) { if (s_scroll > y - m) s_scroll = 0; }
	else if (y - m < s_scroll) s_scroll = y - m;
	if (y + g.page.row_h + m > s_scroll + s_h) s_scroll = y + g.page.row_h + m - s_h;
	clamp ();
	s_on = true;
	s_blink = now_s ();
	page_dirty ();
}
bool page_blink ()
{
	if (g.screen != SC_WRITE || ui_w_get_focus () != g_pageView || now_s () - s_blink < 0.55) return false;
	s_blink = now_s ();
	s_on = !s_on;
	ui_view_dirty (g_pageView);
	return true;
}

static void band (size_t a, size_t b, unsigned c);
static void band_md (size_t a, size_t n, unsigned c) { band (g.page.at_md (a), g.page.at_md (a + n), c); }
static void band (size_t a, size_t b, unsigned c)			// un fond sous [a, b[
{
	int x, r0, r1;
	g.page.where (a, &x, &r0);
	g.page.where (b, &x, &r1);
	for (int r = r0; r <= r1; r++)
	{
		int y = title_h () + r * g.page.row_h - s_scroll, x0, x1;
		if (y > s_h || y + g.page.row_h < 0) continue;
		g.page.range (a, b, r, &x0, &x1);
		if (x1 > x0) ui_fill (s_colX + x0, y + 1, x1 - x0, g.page.row_h - 2, c);
	}
}
void draw_row (const Page &pg, const Para &p, size_t k, int x, int y, bool justify)
{
	const Row &r = p.rows[k];
	const int rh = pg.row_h, step = pg.step, base = rh / 2 + g.size * 7 / 20;
	const unsigned ink = jet (TJ_TEXT2), text = jet (p.kind == BK_QUOTE ? TJ_TEXT2 : TJ_TEXT1);
	// justifiee : le blanc qui reste se partage entre les mots (jamais la derniere ligne)
	struct Word { Str s; int x, w, st, gaps; };
	std::vector<Word> words;
	int gaps = 0, end = 0;
	if (justify && k + 1 < p.rows.size () && p.kind != BK_HEAD)
	{
		for (const Span &sp : r.spans) for (int a = sp.a; a < sp.b; )
		{
			if (p.s[a] == ' ') { gaps++; a++; continue; }
			int b = a;
			while (b < sp.b && p.s[b] != ' ') b++;
			Word w = { p.s.substr ((size_t) a, (size_t) (b - a)), sp.x + measure (p.s.data () + sp.a, a - sp.a, sp.style), 0, sp.style, gaps };
			w.w = measure (w.s.data (), (int) w.s.size (), w.st);
			end = w.x + w.w;
			words.push_back (w);
			a = b;
		}
		gaps = words.empty () ? 0 : words.back ().gaps;
	}
	const int extra = pg.width - end;
	if (gaps && extra > 0 && extra < pg.width / 4)
		for (const Word &w : words)
		{
			int wx = x + w.x + extra * w.gaps / gaps;
			ui_text ((long) w.s.c_str (), wx, y + base, text, text_size (w.st), text_font (w.st), 0);
			if (w.st & PS_STRIKE) ui_fill (wx, y + base - g.size * 3 / 10, w.w, 2, ink);
		}
	else for (const Span &sp : r.spans)
	{
		if (!sp.w) continue;
		ui_text ((long) p.s.substr ((size_t) sp.a, (size_t) (sp.b - sp.a)).c_str (), x + sp.x, y + base, text, text_size (sp.style), text_font (sp.style), 0);
		if (sp.style & PS_STRIKE) ui_fill (x + sp.x, y + base - g.size * 3 / 10, sp.w, 2, ink);
	}
	// ce qui tient la place des signes : puces, numeros, traits
	if (p.kind == BK_QUOTE) for (int d = 0; d < p.depth && d * step < p.x0; d++) ui_fill (x + d * step + 4, y, 3, rh, jet (TJ_LINE_STRONG));
	if (k) return;
	if (p.kind == BK_RULE) ui_fill (x + pg.width / 3, y + rh / 2, pg.width / 3, 1, jet (TJ_LINE_STRONG));
	if (p.kind == BK_BULLET)
	{
		int cx = x + p.x0 - step * 5 / 12, cy = y + base - g.size * 3 / 10, q = std::max (3, g.size / 6);
		if (p.depth % 3 == 2) ui_fill (cx - q, cy - q, q * 2, q * 2, ink);
		else { ui_vp_disc (cx * 16, cy * 16, q * 16, ink); if (p.depth % 3 == 1) ui_vp_disc (cx * 16, cy * 16, q * 16 - 22, jet (TJ_SURFACE)); }
	}
	if (p.kind == BK_NUMBER)
	{
		Str t = std::to_string (p.num) + ".";
		ui_text ((long) t.c_str (), x + p.x0 - g.size * 2 / 5 - ui_text_width ((long) t.c_str (), g.size, serif ()), y + base, ink, g.size, serif (), 0);
	}
}
void page_metrics (Page &pg, int width)
{
	pg.measure = measure;
	pg.width = std::max (width, 120);
	pg.indent = g.size * 3 / 2;
	pg.step = pg.row_h = g.size * 8 / 5;
}
static void page_paint (long, long w, long h)
{
	s_hots.v.clear ();
	unsigned bg = jet (TJ_SURFACE);
	ui_fill (0, 0, w, h, bg);
	const Scene *s = scene_at (g.novel, g.scene);
	if (!s) return;
	Where at = find_scene (g.novel, g.scene);
	int y = TOP_PAD - s_scroll;
	Str c = chapter_label (g.novel, at);
	ui_text_fit ((long) c.c_str (), s_colX, y + 12, jet (TJ_TEXT2), 13, F_UI (), g.page.width);
	const char *t = s->title.empty () ? TR ("Scène sans titre") : s->title.c_str ();
	ui_text_fit ((long) t, s_colX, y + 22 + g.size * 3 / 2, jet (s->title.empty () ? TJ_TEXT3 : TJ_TEXT1), g.size * 3 / 2, serif (), g.page.width);

	for (const Ref &r : g.touched) { size_t a, n; if (r.scene == g.scene && ref_place (g.novel, r, &a, &n)) band_md (a, n, ui_mix (bg, jet (TJ_SUCCESS), 44)); }
	for (const Ref &r : g.refs) { size_t a, n; if (r.scene == g.scene && ref_place (g.novel, r, &a, &n)) band_md (a, n, ui_mix (bg, jet (TJ_ACCENT), 36)); }
	if (g.page.selected ()) band (g.page.from (), g.page.to (), ui_mix (bg, jet (TJ_ACCENT), 76));

	const int base = g.page.row_h / 2 + g.size * 7 / 20;
	for (const Para &p : g.page.paras)
	{
		int py = title_h () + p.row * g.page.row_h - s_scroll;
		if (py > h) break;
		if (py + (int) p.rows.size () * g.page.row_h < 0) continue;
		for (size_t k = 0; k < p.rows.size (); k++)
		{
			int ry = py + (int) k * g.page.row_h;
			if (ry <= h && ry + g.page.row_h >= 0) draw_row (g.page, p, k, s_colX, ry, false);
		}
	}
	// les remarques : un trait sous le passage
	for (const Remark &r : s->remarks)
	{
		size_t a, len;
		if (!find_bare (*s->text, r.quote, &a, &len)) continue;
		int x, r0, r1, x0, x1;
		size_t e = g.page.at_md (a + len);
		a = g.page.at_md (a);
		g.page.where (a, &x, &r0);
		g.page.where (e, &x, &r1);
		for (int k = r0; k <= r1; k++) { g.page.range (a, e, k, &x0, &x1); if (x1 > x0) ui_fill (s_colX + x0, title_h () + (k + 1) * g.page.row_h - s_scroll - 5, x1 - x0, 2, jet (TJ_WARNING)); }
	}
	int cx, cr;
	g.page.where (g.page.caret, &cx, &cr);
	if (g.page.text.empty () && ui_w_get_focus () != g_pageView)
		ui_text ((long) TR ("Écrivez ici."), s_colX, title_h () - s_scroll + base, jet (TJ_TEXT3), g.size, serif (PS_ITALIC), 0);
	int cy = title_h () + cr * g.page.row_h - s_scroll;
	if (s_on && ui_w_get_focus () == g_pageView) ui_fill (s_colX + cx - 1, cy + (g.page.row_h - g.size * 5 / 4) / 2, 2, g.size * 5 / 4, jet (TJ_ACCENT));

	// la suite du roman, au bout du texte
	std::vector<int> ids = scene_ids (g.novel);
	for (size_t i = 0; i + 1 < ids.size (); i++)
	{
		if (ids[i] != g.scene) continue;
		const Scene *n = scene_at (g.novel, ids[i + 1]);
		Str l = Str (TR ("Scène suivante")) + (scene_label (*n).empty () ? "" : " : " + scene_label (*n));
		int ny = title_h () + g.page.rows () * g.page.row_h + 28 - s_scroll, nw = (int) ui_text_width ((long) l.c_str (), 13, F_UI ()), id = ids[i + 1];
		ui_text_fit ((long) l.c_str (), s_colX, ny + 14, s_hots.hover (s_colX, ny, nw, 20) ? accent () : jet (TJ_TEXT2), 13, F_UI (), g.page.width);
		s_hots.add (s_colX, ny, nw, 20, [id] { open_scene (id); page_focus (); });
	}
	// une selection : la joindre au copilote d'un clic
	if (g.page.selected () && !s_drag)
	{
		const char *l = TR ("Référencer au copilote");
		int bw = (int) ui_text_width ((long) l, 13, F_UI ()) + 24, bx = std::max (8, std::min (s_colX + cx + 6, (int) w - bw - 8));
		int x0, r0, by;
		g.page.where (g.page.from (), &x0, &r0);
		by = g.page.caret == g.page.to () ? cy + g.page.row_h + 4 : title_h () + r0 * g.page.row_h - s_scroll - 34;
		by = std::max (6, std::min (by, (int) h - 36));
		bool hot = s_hots.hover (bx, by, bw, 28);
		ui_rbox (bx - 1, by - 1, bw + 2, 30, 8, jet (TJ_LINE_STRONG), jet (TJ_LINE_STRONG));
		unsigned c0 = hot ? jet (TJ_ACCENT) : jet (TJ_RAISED);
		ui_rbox (bx, by, bw, 28, 7, c0, c0);
		ui_text ((long) l, bx + 12, by + 19, jet (hot ? TJ_ACCENT_INK : TJ_TEXT1), 13, F_UI (), 0);
		s_hots.add (bx, by, bw, 28, [] { ref_selection (); });
	}
	// l'ascenseur, discret
	int all = total_h ();
	if (all > h) { int bh = std::max (24, (int) (h * h / all)); ui_rbox (w - 7, 2 + (h - 4 - bh) * s_scroll / std::max (1, all - (int) h), 4, bh, 2, jet (TJ_LINE_STRONG), jet (TJ_LINE_STRONG)); }
}

// ---- ecrire --------------------------------------------------------------------------------------------------------------------------
static void before (int kind)						// 1 : frappe, 2 : effacement, 3 : a part
{
	double t = now_s ();
	if (kind == 3 || kind != s_last.kind || g.page.caret != s_last.caret || t - s_last.t > 1.5) mark ();
	s_last.kind = kind;
	s_last.t = t;
}
static void after ()
{
	Scene *s = scene_at (g.novel, g.scene);
	if (!s) return;
	s->text = text_of (g.page.md);
	if (s->state == ST_TODO && !g.page.md.empty ()) { s->state = ST_DRAFT; side_sync (); }
	s_last.caret = g.page.caret;
	touch ();
	page_reveal ();
}
static void utf8 (unsigned c, Str &o)
{
	if (c < 0x80) o += (char) c;
	else if (c < 0x800) { o += (char) (0xC0 | c >> 6); o += (char) (0x80 | (c & 63)); }
	else if (c < 0x10000) { o += (char) (0xE0 | c >> 12); o += (char) (0x80 | (c >> 6 & 63)); o += (char) (0x80 | (c & 63)); }
	else { o += (char) (0xF0 | c >> 18); o += (char) (0x80 | (c >> 12 & 63)); o += (char) (0x80 | (c >> 6 & 63)); o += (char) (0x80 | (c & 63)); }
}
static void type (unsigned c)
{
	Str s;
	utf8 (c, s);
	before (1);
	g.page.insert (s);
	if ((c == ' ' || c == '*' || c == '~') && g.page.shortcut ()) { s_last.kind = 0; after (); return; }
	// « -- » en tete de paragraphe : le tiret de dialogue
	size_t k = g.page.caret;
	if (c == ' ' && k >= 3 && g.page.text.compare (k - 3, 3, "-- ") == 0 && (k == 3 || g.page.text[k - 4] == '\n'))
	{
		g.page.go (k - 3, false);
		g.page.go (k, true);
		g.page.insert ("\xE2\x80\x94 ");
	}
	after ();
}
static Str s_copied, s_copiedMd;
void page_edit (int what)
{
	Page &p = g.page;
	if (what == UTE_ALL) { p.go (0, false); p.go (p.text.size (), true); page_dirty (); return; }
	if ((what == UTE_CUT || what == UTE_COPY) && p.selected ())
	{
		Str o = p.copy (false);
		s_copied = o; s_copiedMd = p.copy (true);		// (colle ici, il garde sa mise en forme)
		ui_clip_set ((long) o.data (), (long) o.size ());
		if (what == UTE_CUT) { before (3); p.erase (true, false); after (); }
	}
	if (what == UTE_PASTE)
	{
		std::vector<char> b (4 << 20);
		long n = ui_clip_get ((long) b.data (), (long) b.size () - 1);
		if (n <= 0) return;
		Str in, o;
		if (Str (b.data (), (size_t) n) == s_copied) { before (3); p.paste (s_copiedMd); after (); return; }
		for (long i = 0; i < n && b[i]; i++) if (b[i] != '\r') in += b[i] == '\t' ? ' ' : b[i];
		for (size_t i = 0; i < in.size (); i++) { if (in[i] == '\n' && !o.empty () && o.back () == '\n') continue; o += in[i]; }
		before (3);
		while (!o.empty () && o.back () == '\n' && o.find ('\n') + 1 == o.size ()) o.pop_back ();
		p.paste (o);
		after ();
	}
}
void page_format (int what)
{
	if (g.cards) return;
	static const int BIT[] = { PS_BOLD, PS_ITALIC, PS_STRIKE }, KIND[] = { BK_TEXT, BK_HEAD, BK_QUOTE, BK_BULLET, BK_NUMBER };
	if (what <= PF_STRIKE && !g.page.selected () && !g.page.in_word ()) { g.page.toggle (BIT[what]); page_focus (); page_dirty (); return; }	// (pour ce que l'on va taper)
	before (3);
	if (what <= PF_STRIKE) g.page.toggle (BIT[what]);
	else if (what <= PF_NUMBER) g.page.make (KIND[what - PF_TEXT]);
	else if (what == PF_CLEAR) g.page.clear_format ();
	else g.page.shift (what == PF_MORE ? 1 : -1);
	after ();
	page_focus ();
}

static long page_key (long, long code, long ch, long mods)
{
	Page &p = g.page;
	bool ctrl = (mods & UI_MOD_CTRL) != 0, shift = (mods & UI_MOD_SHIFT) != 0, alt = (mods & UI_MOD_ALT) != 0;
	if (alt && !ctrl && (code == KEY_UP || code == KEY_DOWN)) return -1;
	int pg = std::max (1, s_h / p.row_h - 2);
	switch (code)
	{
	case KEY_LEFT: p.left (ctrl, shift); page_reveal (); return 0;
	case KEY_RIGHT: p.right (ctrl, shift); page_reveal (); return 0;
	case KEY_UP: p.vertical (-1, shift); page_reveal (); return 0;
	case KEY_DOWN: p.vertical (1, shift); page_reveal (); return 0;
	case KEY_PGUP: p.vertical (-pg, shift); page_reveal (); return 0;
	case KEY_PGDN: p.vertical (pg, shift); page_reveal (); return 0;
	case KEY_HOME: if (ctrl) p.go (0, shift); else p.home (shift); page_reveal (); return 0;
	case KEY_END: if (ctrl) p.go (p.text.size (), shift); else p.end (shift); page_reveal (); return 0;
	case KEY_BACKSPACE:
	case KEY_DELETE:
		if (p.selected ()) before (3);
		else if (code == KEY_BACKSPACE ? !p.caret && p.kind_now () == BK_TEXT : p.caret >= p.text.size ()) return 0;
		else before (2);
		p.erase (code == KEY_DELETE, ctrl);
		after ();
		return 0;
	case KEY_ENTER:
		if (ctrl) return -1;
		before (3);
		p.enter ();
		after ();
		return 0;
	case KEY_TAB:						// dans une liste, une citation, ou en tete de paragraphe : le retrait
	{
		if (ctrl || alt) return -1;
		int k = p.kind_now ();
		if (!is_list (k) && k != BK_QUOTE && !p.selected () && (shift || (p.caret && p.text[p.caret - 1] != '\n'))) return 0;
		page_format (shift ? PF_LESS : PF_MORE);
		return 0;
	}
	case KEY_ESC: return -1;
	}
	if (ch < 32 || ch == 127 || (ctrl && !alt)) return -1;
	type ((unsigned) ch);
	return 0;
}
static void bar_leave ();
static size_t at_point (int x, int y)
{
	int row = (y + s_scroll - title_h ()) / g.page.row_h;
	return y + s_scroll < title_h () ? 0 : g.page.hit (x - s_colX, row);
}
static void page_menu (int x, int y)
{
	bool sel = g.page.selected ();
	Str no = sel ? "" : "!";
	switch (popup (g_pageView, s_x + x, s_y + y, { no + "Référencer au copilote", no + "Ajouter une remarque...", "-", no + "Couper", no + "Copier", "Coller", "-", no + "Italique", no + "Gras", "Effacer la mise en forme" }))
	{
	case 0: ref_selection (); break;
	case 1: add_remark (); break;
	case 3: page_edit (UTE_CUT); break;
	case 4: page_edit (UTE_COPY); break;
	case 5: page_edit (UTE_PASTE); break;
	case 7: page_format (PF_ITALIC); break;
	case 8: page_format (PF_BOLD); break;
	case 9: page_format (PF_CLEAR); break;
	}
}
static long page_mouse (long v, long kind, long x, long y, long info)
{
	int b = (int) (info >> 8) & 0xFF, clicks = (int) info & 0xFF;
	bool shift = (info >> 16) & UI_MOD_SHIFT;
	if (s_barHots.mx >= 0) bar_leave ();
	if (!s_drag)
	{
		s_hots.mouse (v, kind, x, y, info);
		if (s_hots.over >= 0) return 0;
		ui_w_cursor (v, UC_TEXT);
	}
	if (kind == 1 && (b & 1))
	{
		size_t at = at_point ((int) x, (int) y);
		if (clicks == 2) g.page.word_at (at);
		else if (clicks >= 3) g.page.para_at (at);
		else { g.page.go (at, shift); s_drag = true; }
		s_last.kind = 0;
		s_on = true;
		s_blink = now_s ();
		page_dirty ();
	}
	else if (kind == 1 && (b & 2))
	{
		size_t at = at_point ((int) x, (int) y);
		if (!g.page.selected () || at < g.page.from () || at > g.page.to ()) g.page.go (at, false);
		int px = (int) x, py = (int) y;
		later ([px, py] { page_menu (px, py); });
		page_dirty ();
	}
	else if (kind == 0 && s_drag && (b & 1)) { g.page.go (at_point ((int) x, (int) y), true); page_reveal (); }
	else if (kind == 2 && s_drag) { s_drag = false; page_dirty (); }
	return 0;
}
static long page_wheel (long, long n) { s_scroll -= (int) n * g.page.row_h * 3; clamp (); page_dirty (); return 0; }

// ---- la barre de mise en forme --------------------------------------------------------------------------------------------------------------
static const char *const KINDS[] = { "Texte", "Intertitre", "Citation", "Liste à puces", "Liste numérotée" };
static const char *const TIPS[PF_COUNT] = { "Gras (Ctrl+B)", "Italique (Ctrl+I)", "Barré", 0, 0, 0, "Liste à puces", "Liste numérotée", "Diminuer le retrait (Maj+Tab)", "Augmenter le retrait (Tab)", "Effacer la mise en forme" };
static int s_barWhat[PF_COUNT + 1], s_barX[PF_COUNT + 1], s_barN, s_tip = -1;
static void bar_icon (int what, int x, int y, unsigned c)			// dans 16 x 16
{
	auto line = [&] (int a, int b, int w) { ui_fill (x + a, y + b, w, 2, c); };
	auto stroke = [&] (int a, int b, int d, int e) { ui_vp_line ((x + a) * 16, (y + b) * 16, (x + d) * 16, (y + e) * 16, 26, c); };
	switch (what)
	{
	case PF_BOLD: case PF_ITALIC: case PF_STRIKE:
	{
		const char *t = TR (what == PF_BOLD ? "G" : what == PF_ITALIC ? "I" : "S");
		long f = serif (what == PF_BOLD ? PS_BOLD : what == PF_ITALIC ? PS_ITALIC : 0);
		int w = (int) ui_text_width ((long) t, 17, f);
		ui_text ((long) t, x + 8 - w / 2, y + 14, c, 17, f, 0);
		if (what == PF_STRIKE) line (1, 8, 14);
		break;
	}
	case PF_BULLET: for (int i = 0; i < 3; i++) { ui_vp_disc ((x + 2) * 16, (y + 3 + i * 5) * 16, 28, c); line (6, 2 + i * 5, 10); } break;
	case PF_NUMBER:
		for (int i = 0; i < 2; i++) { ui_text ((long) (i ? "2" : "1"), x - 1, y + 7 + i * 9, c, 9, F_BOLD (), 0); line (6, 3 + i * 9, 10); }
		break;
	case PF_LESS: case PF_MORE:
		line (0, 1, 16); line (8, 5, 8); line (8, 9, 8); line (0, 13, 16);
		if (what == PF_MORE) { stroke (1, 5, 4, 8); stroke (4, 8, 1, 11); } else { stroke (4, 5, 1, 8); stroke (1, 8, 4, 11); }
		break;
	case PF_CLEAR: { ui_text ((long) "T", x + 1, y + 13, c, 16, serif (), 0); stroke (10, 9, 15, 14); stroke (15, 9, 10, 14); break; }
	}
}
static void bar_paint (long, long w, long h)
{
	Hots &H = s_barHots;
	H.v.clear ();
	ui_fill (0, 0, w, h, jet (TJ_SURFACE));
	ui_fill (0, h - 1, w, 1, jet (TJ_LINE));
	s_barN = 0;
	const int kind = g.page.kind_now (), st = g.page.style_now (), y = 5;
	int B = 30, gap = 2, sep = 11;
	static const int ORDER[] = { PF_BOLD, PF_ITALIC, PF_STRIKE, -1, PF_BULLET, PF_NUMBER, -1, PF_LESS, PF_MORE, -1, PF_CLEAR };
	int kw = 0;
	for (const char *k : KINDS) kw = std::max (kw, (int) ui_text_width ((long) TR (k), 13, F_UI ()));
	kw += 38;
	auto total = [&] { int n = kw + sep; for (int o : ORDER) n += o < 0 ? sep : B + gap; return n; };
	int all = total ();
	if (all > w - 16) { B = 27; gap = 1; sep = 7; kw -= 8; all = total (); }	// (l'ecran du Pi)
	int x = std::max (8, ((int) w - all) / 2);
	// le genre du paragraphe
	bool hot = H.hover (x, y, kw, 29);
	ui_rbox (x, y, kw, 29, 7, jet (TJ_LINE_STRONG), jet (TJ_LINE_STRONG));
	unsigned bg = jet (hot ? TJ_HOVER : TJ_SURFACE), ink = jet (TJ_TEXT2);
	ui_rbox (x + 1, y + 1, kw - 2, 27, 6, bg, bg);
	const char *kn = kind == BK_RULE ? TR ("Trait") : kind < 0 ? "" : TR (KINDS[kind]);
	ui_text ((long) kn, x + 11, y + 19, jet (TJ_TEXT1), 13, F_UI (), 0);
	ui_vp_line ((x + kw - 18) * 16, (y + 13) * 16, (x + kw - 14) * 16, (y + 17) * 16, 22, ink);
	ui_vp_line ((x + kw - 14) * 16, (y + 17) * 16, (x + kw - 10) * 16, (y + 13) * 16, 22, ink);
	H.add (x, y, kw, 29, [x]
	{
		int k = popup (s_bar, s_bx + x, s_by + BAR_H - 4, { KINDS[0], KINDS[1], KINDS[2], KINDS[3], KINDS[4] });
		if (k >= 0 && k != g.page.kind_now ()) page_format (PF_TEXT + k); else page_focus ();
	});
	s_barWhat[s_barN] = -1; s_barX[s_barN++] = x;
	x += kw + sep;
	for (int o : ORDER)
	{
		if (o < 0) { if (x + 9 < w) ui_fill (x + sep / 2 - 1, y + 6, 1, 18, jet (TJ_LINE_STRONG)); x += sep; continue; }
		if (x + B > w - 4) break;
		bool on = o == PF_BOLD ? st & PS_BOLD : o == PF_ITALIC ? st & PS_ITALIC : o == PF_STRIKE ? st & PS_STRIKE : o == PF_BULLET ? kind == BK_BULLET : o == PF_NUMBER ? kind == BK_NUMBER : false;
		unsigned c = on ? ui_mix (jet (TJ_SURFACE), jet (TJ_ACCENT), 44) : H.hover (x, y, B, 29) ? jet (TJ_HOVER) : jet (TJ_SURFACE);
		ui_rbox (x, y, B, 29, 6, c, c);
		bar_icon (o, x + (B - 16) / 2, y + 7, on ? accent () : jet (TJ_TEXT1));
		H.add (x, y, B, 29, [o] { page_format (o); });
		s_barWhat[s_barN] = o; s_barX[s_barN++] = x;
		x += B + 2;
	}
}
static void bar_leave ()							// (la souris passee sur la page : la barre n'en sait rien)
{
	s_barHots.mouse (s_bar, 3, 0, 0, 0);
	s_barHots.over = s_tip = -1;
	ui_tip_at (0, 0, 0);
	ui_view_dirty (s_bar);
}
static long bar_mouse (long v, long kind, long x, long y, long info)
{
	s_barHots.mouse (v, kind, x, y, info);
	int o = s_barHots.over, t = o >= 0 && o < s_barN && kind != 1 ? s_barWhat[o] : -1;
	if (t != s_tip) { s_tip = t; if (t >= 0) ui_tip_at (s_bx + s_barX[o], s_by + BAR_H + 2, (long) TR (TIPS[t])); else ui_tip_at (0, 0, 0); }
	return 0;
}

// ---- le plan -------------------------------------------------------------------------------------------------------------------------------
static Hots s_planHots;
static int s_planScroll, s_planH, s_ph = 10, s_py;
void plan_dirty () { ui_view_dirty (g_planView); }
void state_dot (int x, int y, int st, unsigned c, unsigned bg)
{
	ui_vp_disc (x * 16, y * 16, 5 * 16, c);
	if (st == ST_DONE) return;
	ui_vp_disc (x * 16, y * 16, 60, bg);
	if (st == ST_DRAFT) ui_fill (x - 4, y - 4, 4, 8, c);
}
bool ask (const char *title, const char *q, Str &s)
{
	char b[300];
	snprintf (b, sizeof b, "%s", s.c_str ());
	if (ui_ask ((long) TR (title), (long) TR (q), (long) b, sizeof b) != 1) return false;
	s = trim (b);
	return true;
}
void new_scene (int after)
{
	Where w = find_scene (g.novel, after);
	if (!w.ok ()) return;
	mark ();
	int id = add_scene (g.novel, chapter_number (g.novel, w.part, w.chapter), w.scene + 1, Scene ());
	touch ();
	open_scene (id);
	page_focus ();
}
static void new_chapter_in (int part, int at)
{
	Str t;
	if (!ask ("Nouveau chapitre", "Titre du chapitre :", t)) return;
	mark ();
	int k = add_chapter (g.novel, part, at, t), id = add_scene (g.novel, k, 0, Scene ());
	touch ();
	open_scene (id);
	page_focus ();
}
void new_chapter (int after) { Where w; if (chapter_at (g.novel, after, &w)) new_chapter_in (w.part, w.chapter + 1); }
void new_part ()
{
	Str t;
	if (!ask ("Nouvelle partie", "Titre de la partie :", t)) return;
	mark ();
	Part p;
	p.title = t;
	int at = has_books (g.novel) ? book_end (g.novel, std::max (0, find_scene (g.novel, g.scene).part)) : (int) g.novel.parts.size ();	// (a la fin de ce tome)
	g.novel.parts.insert (g.novel.parts.begin () + at, p);
	int k = add_chapter (g.novel, at, 0, ""), id = add_scene (g.novel, k, 0, Scene ());
	touch ();
	open_scene (id);
}
Str book_label (const Novel &n, int part)
{
	part = book_first (n, part);
	const Str &t = n.parts[part].book;
	Str k = fmt (TR ("Tome %d"), book_number (n, part)), f = fold (t);
	if (t.empty ()) return k;
	for (const char *w : { "tome ", "livre ", "volume ", "book " }) if (f.compare (0, strlen (w), w) == 0) return t;
	return k + " : " + t;
}
Str chapter_label (const Novel &n, const Where &w)
{
	const Str &t = n.parts[w.part].chapters[w.chapter].title;
	return (has_books (n) ? fmt (TR ("Tome %d"), book_number (n, w.part)) + ", " : Str ()) + fmt (TR ("Chapitre %d"), chapter_shown (n, w.part, w.chapter)) + (t.empty () ? Str () : ", " + t);
}
static void new_book_after (int part)					// apres le tome de cette partie
{
	Str t;
	if (!ask ("Nouveau tome", "Titre du tome :", t)) return;
	mark ();
	int at = has_books (g.novel) ? book_end (g.novel, part) : (int) g.novel.parts.size ();
	g.novel.parts.insert (g.novel.parts.begin () + at, Part ());
	start_book (g.novel, at, 0, t);
	int k = add_chapter (g.novel, at, 0, ""), id = add_scene (g.novel, k, 0, Scene ());
	touch ();
	open_scene (id);
}
void new_book () { new_book_after (std::max (0, find_scene (g.novel, g.scene).part)); }
static void book_here (int part, int chapter)				// un tome commence a ce chapitre
{
	Str t = chapter ? Str () : g.novel.parts[part].title;		// (une partie importee qui est un tome : son titre)
	bool was = !t.empty ();
	if (!ask ("Nouveau tome", "Titre du tome :", t)) return;
	mark ();
	if (was && t == g.novel.parts[part].title) g.novel.parts[part].title.clear ();
	start_book (g.novel, part, chapter, t);
	touch ();
}
void scene_delete (int id)
{
	if (!scene_at (g.novel, id)) return;
	if (scene_ids (g.novel).size () < 2) { ui_message ((long) "Manuscrit", (long) TR ("Un roman garde au moins une scène."), UM_OK); return; }
	if (scene_words (*scene_at (g.novel, id)) && ui_message ((long) "Manuscrit", (long) TR ("Supprimer cette scène et son texte ? Ctrl+Z la rend."), UM_OKCANCEL) != 1) return;
	std::vector<int> ids = scene_ids (g.novel);			// (la voisine prend la place)
	size_t at = std::find (ids.begin (), ids.end (), id) - ids.begin ();
	mark ();
	remove_scene (g.novel, id);
	if (g.scene == id) g.scene = at + 1 < ids.size () ? ids[at + 1] : ids[at - 1];
	refresh ();
}
void scene_menu (int id, long view, int x, int y)
{
	Where w = find_scene (g.novel, id);
	if (!w.ok ()) return;
	int k = chapter_number (g.novel, w.part, w.chapter), last = (int) g.novel.parts[w.part].chapters[w.chapter].scenes.size () - 1;
	bool top = w.scene == 0 && k == 1, end = w.scene == last && k == chapter_count (g.novel);
	switch (popup (view, x, y, { "Renommer la scène...", "Nouvelle scène après", Str (top ? "!" : "") + "Monter", Str (end ? "!" : "") + "Descendre", "-", "Référencer au copilote", "-", "Supprimer la scène..." }))
	{
	case 0:
	{
		Str t = scene_at (g.novel, id)->title;
		if (ask ("Scène", "Titre de la scène :", t)) { mark (); scene_at (g.novel, id)->title = t; touch (); side_sync (); }
		break;
	}
	case 1: new_scene (id); break;
	case 2:
		mark ();
		if (w.scene) move_scene (g.novel, id, k, w.scene - 1); else move_scene (g.novel, id, k - 1, -1);
		touch ();
		break;
	case 3:
		mark ();
		if (w.scene < last) move_scene (g.novel, id, k, w.scene + 1); else move_scene (g.novel, id, k + 1, 0);
		touch ();
		break;
	case 5: { Ref r; r.kind = RF_SCENE; r.scene = id; add_ref (r); break; }
	case 7:
		scene_delete (id);
		break;
	}
}
void chapter_menu (int k, int x, int y)
{
	Where w;
	Chapter *c = chapter_at (g.novel, k, &w);
	if (!c) return;
	int n = (int) g.novel.parts[w.part].chapters.size ();
	int pick = popup (g_planView, x, y, { "Renommer le chapitre...", "Nouvelle scène", "Nouveau chapitre après...", Str (w.chapter ? "" : "!") + "Monter", Str (w.chapter + 1 < n ? "" : "!") + "Descendre", "-", "Référencer au copilote", "-", Str (c->scenes.empty () ? "" : "!") + "Supprimer le chapitre vide", Str (w.chapter || w.part ? "" : "!") + "Commencer un tome ici..." });
	switch (pick)
	{
	case 0: { Str t = c->title; if (ask ("Chapitre", "Titre du chapitre :", t)) { mark (); chapter_at (g.novel, k)->title = t; touch (); } break; }
	case 1: { mark (); int id = add_scene (g.novel, k, -1, Scene ()); touch (); open_scene (id); page_focus (); break; }
	case 2: new_chapter (k); break;
	case 3: case 4:
	{
		mark ();
		std::vector<Chapter> &v = g.novel.parts[w.part].chapters;
		std::swap (v[w.chapter], v[w.chapter + (pick == 3 ? -1 : 1)]);
		touch ();
		break;
	}
	case 6: { Ref r; r.kind = RF_CHAPTER; r.scene = k; add_ref (r); break; }
	case 9: book_here (w.part, w.chapter); break;
	case 8: mark (); { std::vector<Chapter> &v = g.novel.parts[w.part].chapters; v.erase (v.begin () + w.chapter); } touch (); break;
	}
}
void part_menu (int p, int x, int y)
{
	switch (popup (g_planView, x, y, { "Renommer la partie...", "Nouveau chapitre...", "-", Str (p && !g.novel.parts[p].opens ? "" : "!") + "Commencer un tome ici..." }))
	{
	case 0: { Str t = g.novel.parts[p].title; if (ask ("Partie", "Titre de la partie :", t)) { mark (); g.novel.parts[p].title = t; touch (); } break; }
	case 1: new_chapter_in (p, -1); break;
	case 3: book_here (p, 0); break;
	}
}
void book_menu (int p, int x, int y)
{
	bool last = book_end (g.novel, p) == (int) g.novel.parts.size ();
	int pick = popup (g_planView, x, y, { "Renommer le tome...", "Nouveau chapitre...", "Nouveau tome après...", Str (p ? "" : "!") + "Monter", Str (last ? "!" : "") + "Descendre", "-", Str (p ? "" : "!") + "Réunir au tome précédent" });
	switch (pick)
	{
	case 0: { Str t = g.novel.parts[p].book; if (ask ("Tome", "Titre du tome :", t)) { mark (); g.novel.parts[p].book = t; touch (); } break; }
	case 1: new_chapter_in (book_end (g.novel, p) - 1, -1); break;
	case 2: new_book_after (p); break;
	case 3: case 4: mark (); move_book (g.novel, p, pick == 3 ? -1 : 1); touch (); break;
	case 6: mark (); join_book (g.novel, p); touch (); break;
	}
}
static void plan_paint (long, long w, long h)
{
	Hots &H = s_planHots;
	H.v.clear ();
	ui_fill (0, 0, w, h, jet (TJ_SUNKEN));
	ui_clip (0, 40, w, h - 40);
	Where cur = find_scene (g.novel, g.scene);
	int y = 44 - s_planScroll, k = 0, y0 = y;
	const bool books = has_books (g.novel);
	const int open = books && cur.ok () ? book_first (g.novel, cur.part) : 0;	// (seul le tome ouvert montre ses chapitres)
	unsigned on = ui_mix (jet (TJ_SUNKEN), jet (TJ_ACCENT), 40);
	auto row = [&] (int hh, bool sel, std::function<void ()> run, std::function<void ()> menu)
	{
		int top = std::max (y, 40);
		if (sel) ui_fill (0, y, w - 1, hh, on);
		else if (H.hover (0, top, (int) w - 1, y + hh - top)) ui_fill (0, y, w - 1, hh, jet (TJ_HOVER));
		if (y + hh > 40) H.add (0, top, (int) w - 1, y + hh - top, run, menu);
	};
	for (size_t p = 0; p < g.novel.parts.size (); p++)
	{
		if (g.novel.parts[p].opens)
		{
			int pi = (int) p, yy = s_py + y + 42, words = 0, first = 0;
			for (int i = pi; i < book_end (g.novel, pi); i++) for (const Chapter &ch : g.novel.parts[i].chapters) for (const Scene &s : ch.scenes) { words += scene_words (s); if (!first) first = s.id; }
			if (p) y += 6;
			auto menu = [pi, yy] { book_menu (pi, 40, yy); };
			row (34, false, first && pi != open ? std::function<void ()> ([first] { open_scene (first); }) : menu, menu);
			Str ws = words ? number (words) : Str ();
			int ww = (int) ui_text_width ((long) ws.c_str (), 12, F_UI ()), cy = y + 17;
			unsigned ink = jet (TJ_TEXT2);				// le chevron : ouvert, replie
			if (pi == open) { ui_vp_line (14 * 16, (cy - 2) * 16, 18 * 16, (cy + 2) * 16, 22, ink); ui_vp_line (18 * 16, (cy + 2) * 16, 22 * 16, (cy - 2) * 16, 22, ink); }
			else { ui_vp_line (16 * 16, (cy - 4) * 16, 20 * 16, cy * 16, 22, ink); ui_vp_line (20 * 16, cy * 16, 16 * 16, (cy + 4) * 16, 22, ink); }
			ui_text_fit ((long) book_label (g.novel, pi).c_str (), 30, y + 23, jet (TJ_TEXT1), 16, serif (PS_BOLD), w - 30 - ww - 20);
			ui_text ((long) ws.c_str (), w - 12 - ww, y + 22, jet (TJ_TEXT2), 12, F_UI (), 0);
			y += 34;
		}
		if (books && book_first (g.novel, (int) p) != open) { k += (int) g.novel.parts[p].chapters.size (); continue; }
		if (part_shown (g.novel, (int) p))
		{
			int pi = (int) p, yy = s_py + y + 30;
			y += 8;
			row (28, false, nullptr, [pi, yy] { part_menu (pi, 40, yy); });
			ui_text_fit ((long) (g.novel.parts[p].title.empty () ? TR ("Sans titre") : g.novel.parts[p].title.c_str ()), 16, y + 19, jet (TJ_TEXT1), 15, serif (PS_BOLD), w - 28);
			y += 28;
		}
		for (size_t c = 0; c < g.novel.parts[p].chapters.size (); c++)
		{
			const Chapter &ch = g.novel.parts[p].chapters[c];
			bool here = cur.part == (int) p && cur.chapter == (int) c;
			int words = 0, first = ch.scenes.empty () ? 0 : ch.scenes[0].id, n = ++k, yy = s_py + y + 26;
			for (const Scene &s : ch.scenes) words += scene_words (s);
			auto menu = [n, yy] { chapter_menu (n, 40, yy); };
			std::function<void ()> open = menu;
			if (first) open = [first] { open_scene (first); page_focus (); };
			row (28, false, open, menu);
			Str num = std::to_string (chapter_shown (g.novel, (int) p, (int) c)), ws = words ? number (words) : Str ();
			long f = here ? F_BOLD () : F_UI ();
			int nw = (int) ui_text_width ((long) num.c_str (), 13, f), ww = (int) ui_text_width ((long) ws.c_str (), 12, f);
			ui_text ((long) num.c_str (), 34 - nw, y + 19, jet (TJ_TEXT2), 13, f, 0);
			ui_text_fit ((long) (ch.title.empty () ? TR ("Sans titre") : ch.title.c_str ()), 42, y + 19, jet (ch.title.empty () ? TJ_TEXT3 : TJ_TEXT1), 13, f, w - 42 - ww - 20);
			ui_text ((long) ws.c_str (), w - 12 - ww, y + 19, jet (TJ_TEXT2), 12, f, 0);
			y += 28;
			if (!here) continue;					// les scenes du chapitre ouvert seulement
			for (const Scene &s : ch.scenes)
			{
				int id = s.id, sy = s_py + y + 26;
				bool sel = id == g.scene;
				row (28, sel, [id] { open_scene (id); page_focus (); }, [id, sy] { scene_menu (id, g_planView, 60, sy); });
				state_dot (47, y + 14, s.state, sel ? accent () : jet (TJ_TEXT2), sel ? on : jet (TJ_SUNKEN));
				Str sw = scene_words (s) ? number (scene_words (s)) : Str ();
				int aw = (int) ui_text_width ((long) sw.c_str (), 12, F_UI ());
				ui_text_fit ((long) (scene_label (s).empty () ? TR ("Scène sans titre") : scene_label (s).c_str ()), 60, y + 19, sel ? accent () : jet (s.title.empty () ? TJ_TEXT2 : TJ_TEXT1), 13, F_UI (), w - 60 - aw - 20);
				ui_text ((long) sw.c_str (), w - 12 - aw, y + 19, sel ? accent () : jet (TJ_TEXT2), 12, F_UI (), 0);
				y += 28;
			}
		}
	}
	s_planH = y - y0 + 60;
	ui_clip (0, 0, 0, 0);
	ui_text ((long) TR ("Plan"), 16, 26, jet (TJ_TEXT1), 13, F_BOLD (), 0);
	int px = (int) w - 38;
	if (H.hover (px, 8, 26, 26)) ui_rbox (px, 8, 26, 26, 6, jet (TJ_HOVER), jet (TJ_HOVER));
	ui_fill (px + 7, 20, 12, 2, jet (TJ_TEXT2));
	ui_fill (px + 12, 15, 2, 12, jet (TJ_TEXT2));
	H.add (px, 8, 26, 26, [px]
	{
		switch (popup (g_planView, px - 80, s_py + 36, { "Nouvelle scène", "Nouveau chapitre...", "Nouvelle partie...", "Nouveau tome..." }))
		{
		case 0: new_scene (g.scene); break;
		case 1: { Where q = find_scene (g.novel, g.scene); new_chapter (chapter_number (g.novel, q.part, q.chapter)); break; }
		case 2: new_part (); break;
		case 3: new_book (); break;
		}
	});
	ui_fill (w - 1, 0, 1, h, jet (TJ_LINE));
}
static long plan_mouse (long v, long k, long x, long y, long i) { return s_planHots.mouse (v, k, x, y, i); }
static long plan_wheel (long, long n)
{
	s_planScroll = std::max (0, std::min (s_planScroll - (int) n * 56, s_planH - s_ph + 40));
	plan_dirty ();
	return 0;
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
void write_init ()
{
	g_planView = ui_view (0, 0, 10, 10, 0);
	ui_view_on (g_planView, (long) plan_paint, (long) plan_mouse, 0, (long) plan_wheel);
	s_bar = ui_view (0, 0, 10, 10, 0);
	ui_view_on (s_bar, (long) bar_paint, (long) bar_mouse, 0, 0);
	g_pageView = ui_view (0, 0, 10, 10, UVW_FOCUS);
	ui_view_on (g_pageView, (long) page_paint, (long) page_mouse, (long) page_key, (long) page_wheel);
}
void write_show (bool on) { ui_w_show (g_pageView, on); ui_w_show (s_bar, on && !g.focus); }
void write_place (int x, int y, int w, int h, int planW)
{
	s_ph = h; s_py = y;
	s_bx = x; s_by = y;
	int py = y, ph = h;
	if (!g.focus) { view_place (s_bar, x, y, w, BAR_H); y += BAR_H; h -= BAR_H; }
	s_x = x; s_y = y; s_w = w; s_h = h;
	view_place (g_pageView, x, y, w, h);
	if (planW) view_place (g_planView, 0, py, planW, ph);
	place_text ();
}
