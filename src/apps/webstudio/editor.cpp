//
// editor.cpp -- le code a l'ecran : lignes, couleurs, problemes soulignes, completion ; chercher et remplacer ; aller a
//
#include "ui.h"
#include <algorithm>
#include <map>
#include <string.h>
#include <time.h>

CodeView g_code, g_sql;
long g_edit;
static double secs () { struct timespec t; clock_gettime (CLOCK_MONOTONIC, &t); return (double) t.tv_sec + (double) t.tv_nsec / 1e9; }

unsigned code_color (int k)
{
	unsigned t = jet (TJ_TEXT1), a = accent ();
	unsigned violet = ui_mix (jet (TJ_DANGER), a, 150);
	switch (k)
	{
	case T_TAG: case T_KEYWORD: return a;
	case T_ATTR: return ui_mix (jet (TJ_WARNING), t, 110);
	case T_STRING: return ui_mix (jet (TJ_SUCCESS), t, 60);
	case T_COMMENT: return jet (TJ_TEXT3);
	case T_NUMBER: case T_ENTITY: return ui_mix (jet (TJ_DANGER), t, 80);
	case T_PROP: return ui_mix (violet, t, 50);
	case T_SELECTOR: case T_HEAD: return ui_mix (a, violet, 128);
	case T_FUNC: return ui_mix (violet, t, 90);
	case T_META: return violet;
	case T_PUNCT: return jet (TJ_TEXT2);
	}
	return t;
}

// ---- une vue de code ---------------------------------------------------------------------------------------------------------------------------
static CodeView *of (long v) { return v == g_sql.view ? &g_sql : &g_code; }
static void s_paint (long v, long w, long h) { of (v)->paint ((int) w, (int) h); }
static long s_mouse (long v, long k, long x, long y, long i) { return of (v)->mouse (k, x, y, i); }
static long s_key (long v, long h, long c, long m) { return of (v)->press (h, c, m); }
static long s_wheel (long v, long n) { return of (v)->wheel (n); }
void CodeView::init ()
{
	view = ui_view (0, 0, 10, 10, UVW_FOCUS);
	ui_view_on (view, (long) s_paint, (long) s_mouse, (long) s_key, (long) s_wheel);
	ui_w_cursor (view, UC_TEXT);
}
void CodeView::metrics ()
{
	static const char *const M = "MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMM";
	cw = (double) ui_text_width ((long) M, g.size, F_MONO ()) / 64;
	rh = g.size + 7;
	int d = 2;
	for (size_t n = code ? code->lines.size () : 1; n >= 100; n /= 10) d++;
	gutter = diff ? 14 : g.numbers ? (int) (d * cw) + 34 : 24;
}
void CodeView::attach (Code *c, Doc *d, int *t, int *l)
{
	bool other = code != c;
	code = c; doc = d; top = t; left = l;
	if (other) { open = false; drag = false; v.drag = h.drag = false; }
	dirty ();
}
void CodeView::reveal (bool middle)
{
	if (!code || H < 1) return;
	metrics ();
	int page = std::max (1, H / rh - 1), n = code->caret.line, x = (int) (code->cells (n, code->caret.col) * cw), room = W - gutter - 40;
	if (n < *top || n >= *top + page) *top = middle || n > *top + 2 * page || n < *top - page ? n - page / 2 : n < *top ? n : n - page + 1;
	*top = std::max (0, *top);
	if (x < *left) *left = std::max (0, x - 60);
	else if (x > *left + room) *left = x - room + 60;
	on = true;
	blink = secs ();
	dirty ();
}
Pos CodeView::at_point (int x, int y)
{
	Pos p;
	p.line = std::max (0, std::min (*top + (y < 0 ? -1 : y / rh), (int) code->lines.size () - 1));
	p.col = code->col_at (p.line, std::max (0, (int) ((x - gutter - 6 + *left) / cw + 0.5)));
	return p;
}
static void wave (int x, int y, int w, unsigned c) { for (int i = 0; i < w; i++) { static const int UP[] = { 0, 1, 2, 1 }; ui_pixel (x + i, y + UP[i & 3], c); ui_pixel (x + i, y + UP[i & 3] + 1, ui_mix (c, jet (TJ_SURFACE), 128)); } }

void CodeView::paint_line (int n, int y)
{
	const Str &s = code->lines[(size_t) n];
	const int x0 = gutter + 6 - *left, base = y + rh - 6;
	auto X = [&] (int col) { return x0 + (int) (code->cells (n, col) * cw + 0.5); };
	if (diff)
	{
		char k = s.empty () ? ' ' : s[0];
		bool head = begins (s, "diff ") || begins (s, "index ") || begins (s, "--- ") || begins (s, "+++ ") || begins (s, "new file") || begins (s, "deleted ") || begins (s, "old mode") || begins (s, "new mode") || begins (s, "similarity") || begins (s, "rename ");
		unsigned bg = head ? jet (TJ_SURFACE) : k == '+' ? ui_mix (jet (TJ_SURFACE), jet (TJ_SUCCESS), 40) : k == '-' ? ui_mix (jet (TJ_SURFACE), jet (TJ_DANGER), 40) : k == '@' ? jet (TJ_SUNKEN) : jet (TJ_SURFACE);
		if (bg != jet (TJ_SURFACE)) ui_fill (0, y, W, rh, bg);
		Str t = replaced (s, "\t", "    ");
		text (t, x0, base, head ? jet (TJ_TEXT3) : k == '@' ? jet (TJ_TEXT2) : jet (TJ_TEXT1), g.size, F_MONO ());
		return;
	}
	Pos a = code->from (), b = code->to ();
	if (!code->selected () && n == code->caret.line && ui_w_get_focus () == view) ui_fill (gutter, y, W - gutter, rh, ui_mix (jet (TJ_SURFACE), jet (TJ_ACCENT), 10));
	if (code->selected () && n >= a.line && n <= b.line)
	{
		int xa = n == a.line ? X (a.col) : x0, xb = n == b.line ? X (b.col) : X ((int) s.size ()) + 6;
		ui_fill (std::max (xa, gutter), y, std::max (0, xb - std::max (xa, gutter)), rh, ui_mix (jet (TJ_SURFACE), jet (TJ_ACCENT), 64));
	}
	const std::vector<Tok> &T = code->toks (n);
	auto draw = [&] (int at, int len, unsigned c)
	{
		int from = at;
		for (int i = at; i <= at + len; i++)
			if (i == at + len || s[(size_t) i] == '\t')
			{
				if (i > from)
				{
					int px = X (from);
					if (px < W && px + (int) ((i - from) * cw) + 4 > gutter) ui_text ((long) s.substr ((size_t) from, (size_t) (i - from)).c_str (), px, base, c, g.size, F_MONO (), 0);
				}
				from = i + 1;
			}
	};
	int at = 0;
	for (const Tok &t : T) { if (t.at > at) draw (at, t.at - at, code_color (T_TEXT)); draw (t.at, t.len, code_color (t.k)); at = t.at + t.len; }
	if (at < (int) s.size ()) draw (at, (int) s.size () - at, code_color (T_TEXT));
	if (doc) for (const Problem &p : doc->problems)
	{
		if (p.line != n || RULES[p.rule].level == LV_NOTE) continue;
		int xa = std::max (X (std::min (p.col, (int) s.size ())), gutter), xb = X (std::min (p.col + std::max (p.len, 1), (int) s.size ()));
		wave (xa, base + 2, std::max (xb - xa, 8), jet (RULES[p.rule].level == LV_ERROR ? TJ_DANGER : TJ_WARNING));
	}
}
static bool line_color (const Str &s, const std::vector<Tok> &T, int *at, int *len, unsigned *c)	// la premiere couleur de la ligne
{
	for (const Tok &t : T)
	{
		if (t.k != T_NUMBER && t.k != T_KEYWORD && t.k != T_STRING && t.k != T_FUNC) continue;
		Str w = s.substr ((size_t) t.at, (size_t) t.len);
		int n = t.len;
		if (begins (w, "rgb") || begins (w, "hsl")) { size_t e = s.find (')', (size_t) t.at); if (e == Str::npos) continue; n = (int) e + 1 - t.at; w = s.substr ((size_t) t.at, (size_t) n); }
		else if (w[0] != '#' && t.k != T_KEYWORD) continue;
		if (css_color (w, c)) { *at = t.at; *len = n; return true; }
	}
	return false;
}
void CodeView::paint (int w, int h_)
{
	W = w; H = h_;
	ui_fill (0, 0, w, h_, jet (TJ_SURFACE));
	if (!code) return;
	metrics ();
	int wide = 0, rows = H / rh + 1, n = (int) code->lines.size ();
	v.pos = *top;
	v.set (n + std::max (0, H / rh - 3), std::max (1, H / rh));
	*top = v.pos;
	for (int i = *top; i < std::min (n, *top + rows); i++) wide = std::max (wide, (int) code->cells (i, (int) code->lines[(size_t) i].size ()));
	h.pos = *left;
	h.set ((int) (wide * cw) + 80 > w - gutter || *left ? std::max ((int) (wide * cw) + 80, *left + w - gutter) : 0, w - gutter);
	if (!h.shown ()) *left = 0;
	ui_clip (0, 0, w, h_);
	for (int i = 0; i < rows && *top + i < n; i++) paint_line (*top + i, i * rh);
	// la marge : les numeros, les problemes, les couleurs
	if (!diff)
	{
		ui_fill (0, 0, gutter, h_, jet (TJ_SURFACE));
		ui_fill (gutter - 1, 0, 1, h_, jet (TJ_LINE));
		for (int i = 0; i < rows && *top + i < n; i++)
		{
			int l = *top + i, y = i * rh, level = 9, a, k;
			unsigned c;
			if (doc) for (const Problem &p : doc->problems) if (p.line == l) level = std::min (level, RULES[p.rule].level);
			if (level < LV_NOTE) ui_vp_disc (9 * 16, (y + rh / 2) * 16, 52, jet (level == LV_ERROR ? TJ_DANGER : TJ_WARNING));
			else if (code->lang_at_line (l) == L_CSS && line_color (code->lines[(size_t) l], code->toks (l), &a, &k, &c)) box (4, y + rh / 2 - 5, 11, 11, 2, c, jet (TJ_LINE_STRONG));
			if (g.numbers) { Str t = num (l + 1); text (t, gutter - 10 - text_w (t, g.size - 1, F_MONO ()), y + rh - 6, jet (l == code->caret.line ? TJ_TEXT1 : TJ_TEXT3), g.size - 1, F_MONO ()); }
		}
	}
	m_caretX = gutter + 6 - *left + (int) (code->cells (code->caret.line, code->caret.col) * cw + 0.5);
	m_caretY = (code->caret.line - *top) * rh;
	bool focus = ui_w_get_focus () == view;
	if (!diff && focus && on && m_caretX >= gutter) ui_fill (m_caretX, m_caretY + 1, 2, rh - 2, jet (TJ_TEXT1));
	v.paint (w - 12, 0, 12, h_);
	h.paint (gutter, h_ - 10, w - gutter - 14, 10, true);
	m_ow = 0;
	if (!focus) open = false;
	if (open) paint_offer ();
	ui_clip (0, 0, 0, 0);
}

// ---- la completion --------------------------------------------------------------------------------------------------------------------------------
static std::map<Str, long> s_thumbs;
static long thumb (const Str &rel)
{
	auto k = s_thumbs.find (rel);
	if (k != s_thumbs.end ()) return k->second;
	if (s_thumbs.size () > 60) { for (auto &t : s_thumbs) if (t.second) ui_image_free (t.second); s_thumbs.clear (); }
	Str p = g.site.path (rel);
	long im = file_size (p) < 1500000 && ext_of (rel) != "svg" ? ui_image_load ((long) p.c_str ()) : 0;
	return s_thumbs[rel] = im;
}
static void draw_image (long im, int x, int y, int w, int h)			// entiere, au milieu
{
	long ih = 0, iw = uikit_image_size (im, &ih, 0);
	if (iw < 1 || ih < 1) return;
	double k = std::min ((double) w / iw, (double) h / ih);
	int a = std::max (1, (int) (iw * k)), b = std::max (1, (int) (ih * k));
	ui_image_draw (im, x + (w - a) / 2, y + (h - b) / 2, a, b);
}
void CodeView::paint_offer ()
{
	const int R = 26, room = std::max (H - m_caretY - rh - 12, m_caretY - 12) / R, most = std::max (2, std::min (9, room)), n = (int) offer.items.size (), rows = std::min (n, most);
	if (pick < first) first = pick;
	if (pick >= first + rows) first = pick - rows + 1;
	int w = 280;
	for (int i = first; i < first + rows; i++) w = std::max (w, 60 + text_w (offer.items[(size_t) i].text, 13, F_MONO ()) + text_w (TR (offer.items[(size_t) i].info.c_str ()), 12));
	w = std::min (w, std::min (560, W - 20));
	int hgt = rows * R + 8, x = std::max (4, std::min (m_caretX - (int) (offer.typed.size () * cw) - 32, W - w - 16)), y = m_caretY + rh + 2;
	if (y + hgt > H && m_caretY - hgt - 2 > 0) y = m_caretY - hgt - 2;
	m_ox = x; m_oy = y; m_ow = w; m_oh = hgt;
	ui_rbox (x + 2, y + 3, w, hgt, 8, ui_mix (jet (TJ_SURFACE), jet (TJ_TEXT1), 40), ui_mix (jet (TJ_SURFACE), jet (TJ_TEXT1), 40));
	box (x, y, w, hgt, 8, jet (TJ_MENU), jet (TJ_LINE_STRONG));
	static const char *const G[] = { "glyph-tb-code", "glyph-tb-tag", "glyph-tb-textbox", "glyph-tb-textbox", "glyph-tb-textbox", "glyph-tb-code", "glyph-tb-braces", "glyph-tb-tag", "glyph-tb-file", "glyph-tb-image", "glyph-tb-open", "glyph-tb-bucket", "glyph-tb-code" };
	for (int i = 0; i < rows; i++)
	{
		const Item &it = offer.items[(size_t) (first + i)];
		int ry = y + 4 + i * R;
		bool sel = first + i == pick;
		if (sel) ui_rbox (x + 4, ry, w - 8, R, 5, ui_mix (jet (TJ_MENU), jet (TJ_ACCENT), 48), ui_mix (jet (TJ_MENU), jet (TJ_ACCENT), 48));
		long im = it.kind == IT_IMAGE ? thumb (it.rel) : 0;
		if (im) draw_image (im, x + 9, ry + 3, 20, 20);
		else if (it.kind == IT_COLOR && it.color != 0xFFFFFFFF) box (x + 11, ry + 6, 14, 14, 3, it.color & 0xFFFFFF, jet (TJ_LINE_STRONG));
		else glyph (G[it.kind], x + 10, ry + 5, 16, jet (TJ_TEXT3));
		const Str info = it.info.empty () ? Str () : Str (TR (it.info.c_str ()));
		int iw = text_w (info, 12), tr = w - 48 - (it.info.empty () ? 0 : std::min (iw, w / 2) + 16);
		text (it.text, x + 36, ry + 18, jet (TJ_TEXT1), 13, F_MONO (), tr);
		if (!it.info.empty ()) { int m = std::min (iw, w / 2); text (info, x + w - 12 - m, ry + 18, jet (TJ_TEXT3), 12, 0, m); }
	}
	if (n > rows) { int th = std::max (14, (hgt - 8) * rows / n), ty = y + 4 + (hgt - 8 - th) * first / std::max (1, n - rows); unsigned c = jet (TJ_LINE_STRONG); ui_rbox (x + w - 6, ty, 3, th, 1, c, c); }
}
void CodeView::suggest (bool asked)
{
	open = false;
	if (!code || diff || code->selected ()) { dirty (); return; }
	Offer o;
	if (ws::offer (g.site, doc ? doc->rel : Str ("query.sql"), code->lang, code->plain (), code->offset (code->caret), asked, o) && !o.items.empty ())
	{
		if (!asked && o.items.size () == 1 && o.items[0].insert == o.typed) { dirty (); return; }
		offer = o;
		open = true;
		pick = first = 0;
	}
	else if (asked) status (TR ("Rien à proposer ici."));
	dirty ();
}
void CodeView::accept ()
{
	if (!open || pick >= (int) offer.items.size ()) return;
	Item it = offer.items[(size_t) pick];
	open = false;
	code->replace (code->place (offer.from), code->caret, it.insert);
	for (int i = 0; i < it.back; i++) code->left (false, false);
	edited ();
	if (it.again) suggest (true);
}
void CodeView::edited (bool typed)
{
	if (doc) doc->typed = secs ();
	if (changed) changed ();
	reveal ();
	if (typed) suggest (false);
	else open = false;
}
void CodeView::edit (int what)
{
	if (!code) return;
	if (what == UTE_ALL) { code->go ({ 0, 0 }, false); code->go ({ (int) code->lines.size () - 1, (int) code->lines.back ().size () }, true); dirty (); return; }
	if (what == UTE_CUT || what == UTE_COPY)
	{
		bool line = !code->selected ();
		Str s = line ? code->lines[(size_t) code->caret.line] + "\n" : code->selection ();
		ui_clip_set ((long) s.data (), (long) s.size ());
		if (what == UTE_COPY || diff) return;
		if (line) code->drop_lines (); else code->insert ("");
		edited ();
		return;
	}
	if (diff) return;
	if (what == UTE_PASTE)
	{
		std::vector<char> b (8 << 20);
		long n = ui_clip_get ((long) b.data (), (long) b.size () - 1);
		if (n <= 0) return;
		Str s;
		for (long i = 0; i < n && b[(size_t) i]; i++) if (b[(size_t) i] != '\r') s += b[(size_t) i];
		code->insert (s);
	}
	else if (what == UTE_UNDO ? !code->undo () : what == UTE_REDO ? !code->redo () : true) return;
	edited ();
}
long CodeView::press (long hid, long ch, long mods)
{
	if (!code) return -1;
	bool ctrl = (mods & UI_MOD_CTRL) != 0, shift = (mods & UI_MOD_SHIFT) != 0, alt = (mods & UI_MOD_ALT) != 0;
	if (key && key (hid, mods)) return 0;
	if (open)
	{
		int n = (int) offer.items.size ();
		switch (hid)
		{
		case KEY_UP: pick = (pick + n - 1) % n; dirty (); return 0;
		case KEY_DOWN: pick = (pick + 1) % n; dirty (); return 0;
		case KEY_PGUP: pick = std::max (0, pick - 8); dirty (); return 0;
		case KEY_PGDN: pick = std::min (n - 1, pick + 8); dirty (); return 0;
		case KEY_ENTER: case KEY_TAB: if (!ctrl && !shift) { accept (); return 0; } break;
		case KEY_ESC: open = false; dirty (); return 0;
		}
	}
	const int page = std::max (1, H / rh - 2);
	bool moved = true;
	if (alt && !ctrl && (hid == KEY_UP || hid == KEY_DOWN)) { if (!diff) { if (shift) code->copy_lines (); else code->move_lines (hid == KEY_UP ? -1 : 1); edited (); } return 0; }
	switch (hid)
	{
	case KEY_LEFT: code->left (ctrl, shift); break;
	case KEY_RIGHT: code->right (ctrl, shift); break;
	case KEY_UP: if (ctrl) { *top = std::max (0, *top - 1); dirty (); return 0; } code->vertical (-1, shift); break;
	case KEY_DOWN: if (ctrl) { (*top)++; dirty (); return 0; } code->vertical (1, shift); break;
	case KEY_PGUP: code->vertical (-page, shift); break;
	case KEY_PGDN: code->vertical (page, shift); break;
	case KEY_HOME: if (ctrl) code->go ({ 0, 0 }, shift); else code->home (shift); break;
	case KEY_END: if (ctrl) code->go ({ (int) code->lines.size () - 1, (int) code->lines.back ().size () }, shift); else code->end (shift); break;
	default: moved = false;
	}
	if (moved) { open = false; reveal (); return 0; }
	if (diff) return -1;
	switch (hid)
	{
	case KEY_ENTER: if (ctrl || alt) return -1; code->enter (); edited (); return 0;
	case KEY_BACKSPACE: case KEY_DELETE:
	{
		if (hid == KEY_DELETE && shift) return -1;
		bool was = open;
		code->erase (hid == KEY_DELETE, ctrl);
		edited ();
		if (was && hid == KEY_BACKSPACE) suggest (false);
		return 0;
	}
	case KEY_TAB: if (ctrl || alt) return -1; code->indent (shift ? -1 : 1); edited (); return 0;
	case KEY_ESC: if (code->selected ()) { code->go (code->caret, false); dirty (); return 0; } return -1;
	case 0x2C: if (ctrl) { suggest (true); return 0; } break;		// Ctrl+Espace
	}
	if (ctrl && !alt) return -1;
	if (alt && !ctrl && (mods & 0x44) == 0x04) return -1;			// (Alt de gauche : un raccourci ; AltGr ecrit)
	if (ch < 32 || ch == 127) return -1;
	Str s;
	unsigned c = (unsigned) ch;
	if (c < 0x80) s += (char) c;
	else if (c < 0x800) { s += (char) (0xC0 | c >> 6); s += (char) (0x80 | (c & 63)); }
	else if (c < 0x10000) { s += (char) (0xE0 | c >> 12); s += (char) (0x80 | (c >> 6 & 63)); s += (char) (0x80 | (c & 63)); }
	else { s += (char) (0xF0 | c >> 18); s += (char) (0x80 | (c >> 12 & 63)); s += (char) (0x80 | (c >> 6 & 63)); s += (char) (0x80 | (c & 63)); }
	code->type (s);
	edited (true);
	return 0;
}
static void follow_at (Doc *d, Pos p)					// Ctrl+clic : le fichier, l'adresse, la regle d'une classe
{
	const Str &l = d->code.lines[(size_t) p.line];
	size_t c = (size_t) p.col, a = c, b = c;
	auto in = [&] (char x) { return x != '"' && x != '\'' && x != '(' && x != ')' && x != ' ' && x != '\t' && x != '<' && x != '>' && x != ',' && x != ';'; };
	while (a > 0 && in (l[a - 1])) a--;
	while (b < l.size () && in (l[b])) b++;
	Str w = l.substr (a, b - a);
	if (w.empty ()) return;
	size_t e = l.rfind ('=', a);
	Str attr;
	if (e != Str::npos) { size_t s = e; while (s > 0 && (ident_char ((unsigned char) l[s - 1]) || l[s - 1] == ':')) s--; attr = lower (l.substr (s, e - s)); }
	Spot sp;
	if (attr == "class" && g.site.style_of ("." + w, sp)) { open_file (sp.rel, sp.line); return; }
	if (attr == "id" && g.site.style_of ("#" + w, sp)) { open_file (sp.rel, sp.line); return; }
	Link k = follow (d->rel, w);
	if (k.kind == LK_OUT) { open_url (begins (w, "//") ? "https:" + w : w); return; }
	Str t = k.kind == LK_FILE ? target_of (g.site, k) : Str ();
	if (!t.empty ()) open_file (t);
	else if ((w[0] == '.' || w[0] == '#') && g.site.style_of (w, sp)) open_file (sp.rel, sp.line);
	else if (k.kind == LK_FILE && has (base_name (k.rel), ".")) missing_file (k.rel);
}
long CodeView::mouse (long kind, long x, long y, long info)
{
	if (!code) return 0;
	int b = (int) (info >> 8) & 0xFF, clicks = (int) info & 0xFF, mods = (int) (info >> 16);
	if (v.mouse (kind, (int) x, (int) y, b)) { *top = v.pos; dirty (); return 0; }
	if (h.mouse (kind, (int) x, (int) y, b, true)) { *left = h.pos; dirty (); return 0; }
	bool inside = m_ow && x >= m_ox && x < m_ox + m_ow && y >= m_oy && y < m_oy + m_oh;
	if (open && inside)
	{
		int i = first + ((int) y - m_oy - 4) / 26;
		if (kind == 1 && i >= 0 && i < (int) offer.items.size ()) { pick = i; later ([this] { accept (); }); }
		return 0;
	}
	if (kind == 1) open = false;
	if (kind == 1 && (b & 1) && !diff && x < 20 && doc)				// la pastille : choisir une couleur
	{
		int l = *top + (int) y / rh, a, k;
		unsigned c;
		if (l < (int) code->lines.size () && code->lang_at_line (l) == L_CSS && line_color (code->lines[(size_t) l], code->toks (l), &a, &k, &c))
		{
			later ([this, l, a, k, c] {
				long n = ui_color_dialog ((long) TR ("Couleur"), c);
				if (n < 0) return;
				code->replace ({ l, a }, { l, a + k }, fmt ("#%06X", (unsigned) n & 0xFFFFFF));
				edited ();
			});
			return 0;
		}
	}
	if (kind == 1 && (b & 1))
	{
		Pos p = at_point ((int) x, (int) y);
		if (clicks == 1 && (mods & UI_MOD_CTRL) && doc && !diff) { code->go (p, false); Doc *d = doc; later ([d, p] { follow_at (d, p); }); return 0; }
		if (x < gutter && !diff) { code->go ({ p.line, 0 }, false); code->go (code->clamp ({ p.line + 1, 0 }), true); }
		else if (clicks == 2) code->word_at (p);
		else if (clicks >= 3) { code->go ({ p.line, 0 }, false); code->go ({ p.line, (int) code->lines[(size_t) p.line].size () }, true); }
		else { code->go (p, (mods & UI_MOD_SHIFT) != 0); drag = true; }
		on = true; blink = secs ();
		dirty ();
	}
	else if (kind == 1 && (b & 2))
	{
		Pos p = at_point ((int) x, (int) y);
		if (!code->selected () || p < code->from () || code->to () < p) code->go (p, false);
		dirty ();
		int px = (int) x, py = (int) y;
		if (this == &g_code) later ([px, py] { code_menu (px, py); });
	}
	else if (kind == 0 && drag && (b & 1)) { code->go (at_point ((int) x, (int) y), true); reveal (); }
	else if (kind == 2) drag = false;
	else if (kind == 0 && doc)						// un probleme sous la souris : ce qu'il est
	{
		int hit = -1, l = *top + (int) y / rh;
		if (l < (int) code->lines.size ()) for (size_t i = 0; i < doc->problems.size (); i++)
		{
			const Problem &p = doc->problems[i];
			if (p.line != l || RULES[p.rule].level == LV_NOTE) continue;
			int xa = gutter + 6 - *left + (int) (code->cells (l, p.col) * cw), xb = gutter + 6 - *left + (int) (code->cells (l, p.col + p.len) * cw);
			if ((x >= xa - 2 && x <= std::max (xb, xa + 8)) || x < 18) hit = (int) i;
		}
		if (hit != m_tip)
		{
			m_tip = hit;
			int vx, vy;
			view_xy (view, &vx, &vy);
			if (hit >= 0) ui_tip_at (vx + x, vy + (l - *top + 1) * rh + 4, (long) rule_text (doc->problems[(size_t) hit]).c_str ());
			else ui_tip_at (0, 0, 0);
		}
	}
	if (kind == 3 && m_tip >= 0) { m_tip = -1; ui_tip_at (0, 0, 0); }
	return 0;
}
long CodeView::wheel (long n)
{
	if (!code) return 0;
	if (open) { pick = std::max (0, std::min (pick - (int) n, (int) offer.items.size () - 1)); dirty (); return 0; }
	if (ui_ev_field (&ui, EV_MODS) & UI_MOD_CTRL) { command (n > 0 ? M_BIGGER : M_SMALLER); return 0; }
	*top = std::max (0, *top - (int) n * 3);
	dirty ();
	return 0;
}
void CodeView::tick ()
{
	if (open && ui_w_get_focus () != view) { open = false; dirty (); }
	if (!code || diff || ui_w_get_focus () != view || secs () - blink < 0.55) return;
	blink = secs ();
	on = !on;
	dirty ();
}

// ---- l'editeur du fichier ouvert -------------------------------------------------------------------------------------------------------------------
static long s_find, s_tFind, s_tRepl, s_case;
static bool s_shown, s_repl, s_on;
static Str s_what;
static Hots s_hots;
static void find_paint (long, long w, long h)
{
	s_hots.clear ();
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	ui_fill (0, h - 1, w, 1, jet (TJ_LINE));
	Doc *d = g.code ();
	int x = 12 + 226 + 8, n = d && !s_what.empty () ? d->code.count (s_what, ui_w_get_value (s_case) != 0) : 0;
	x += s_hots.button (x, 6, TR ("Suivant"), [] { find_next (false); }) + 6;
	x += s_hots.button (x, 6, TR ("Précédent"), [] { find_next (true); }) + 14;
	int cx = x;
	x += 86;
	if (s_repl)
	{
		int y = 42, bx = 12 + 226 + 8;
		bx += s_hots.button (bx, y, TR ("Remplacer"), [] {
			Doc *d = g.code ();
			if (!d) return;
			bool same = ui_w_get_value (s_case) != 0;
			Str sel = d->code.selection ();
			if (same ? sel == s_what : fold (sel) == fold (s_what)) { d->code.insert ((const char *) ui_w_get_text (s_tRepl)); g_code.edited (); }
			find_next (false);
		}) + 6;
		s_hots.button (bx, y, TR ("Tout remplacer"), [] {
			Doc *d = g.code ();
			if (!d || s_what.empty ()) return;
			int n = d->code.replace_all (s_what, (const char *) ui_w_get_text (s_tRepl), ui_w_get_value (s_case) != 0);
			if (n) g_code.edited ();
			status (fmt (TR ("Remplacements : %d"), n));
		});
	}
	(void) cx;
	if (!s_what.empty ()) text (fmt (TR ("%d trouvé(s)"), n), x + 8, 25, jet (n ? TJ_TEXT2 : TJ_DANGER), 12);
	if (s_hots.hover ((int) w - 34, 6, 26, 26)) ui_rbox (w - 34, 6, 26, 26, 6, jet (TJ_HOVER), jet (TJ_HOVER));
	glyph ("glyph-tb-cross", (int) w - 29, 11, 16, jet (TJ_TEXT2));
	s_hots.add ((int) w - 34, 6, 26, 26, [] { find_show (false); });
}
static long find_mouse (long v, long k, long x, long y, long i) { s_hots.mouse (v, k, x, y, i); return 0; }
void editor_init ()
{
	g_code.init ();
	g_edit = g_code.view;
	g_code.changed = [] { tabs_dirty (); pane_dirty (); ribbon_state (); };
	s_find = ui_view (0, 0, 10, 10, 0);
	ui_view_on (s_find, (long) find_paint, (long) find_mouse, 0, 0);
	s_tFind = ui_textbox (0, 0, 10, 28, 0);
	ui_textbox_hint (s_tFind, (long) TR ("Chercher"));
	s_tRepl = ui_textbox (0, 0, 10, 28, 0);
	ui_textbox_hint (s_tRepl, (long) TR ("Remplacer par"));
	s_case = ui_checkbox (0, 0, 80, 26, (long) "Aa", 0);
	ui_w_tip (s_case, (long) TR ("Majuscules et minuscules comptent"));
	for (long w : { s_tFind, s_tRepl, s_case }) ui_w_set_parent (w, s_find);
}
static int s_x, s_y, s_w, s_h;
void editor_place (int x, int y, int w, int h)
{
	s_x = x; s_y = y; s_w = w; s_h = h;
	int fh = s_shown ? s_repl ? 78 : 42 : 0;
	if (fh)
	{
		view_place (s_find, x, y, w, fh);
		put_on (s_tFind, s_find, 12, 6, 226, 28);
		put_on (s_tRepl, s_find, 12, 42, 226, 28);
		put_on (s_case, s_find, 12 + 226 + 8 + text_w (TR ("Suivant")) + 24 + 6 + text_w (TR ("Précédent")) + 24 + 14, 7, 76, 26);
	}
	view_place (g_code.view, x, y + fh, w, h - fh);
	g_code.W = w; g_code.H = h - fh;
}
void editor_show (bool on)
{
	s_on = on;
	Doc *d = g.doc ();
	bool code = on && d && (d->kind == DK_CODE || d->kind == DK_DIFF), find = code && s_shown && d->kind == DK_CODE;
	ui_w_show (g_code.view, code);
	ui_w_show (s_find, find);
	ui_w_show (s_tFind, find);
	ui_w_show (s_case, find);
	ui_w_show (s_tRepl, find && s_repl);
	if (code) { g_code.diff = d->kind == DK_DIFF; g_code.attach (&d->code, d, &d->top, &d->left); }
	else g_code.attach (0, 0, 0, 0);
}
bool find_shown () { return s_shown; }
void find_show (bool on, bool repl)
{
	Doc *d = g.code ();
	if (on && !d) return;
	s_shown = on; s_repl = repl;
	if (on)
	{
		Str sel = d->code.selection ();
		if (!sel.empty () && !has (sel, "\n") && sel.size () < 200) { s_what = sel; ui_w_set_text (s_tFind, (long) sel.c_str ()); }
	}
	editor_place (s_x, s_y, s_w, s_h);
	editor_show (s_on);
	if (on) { ui_w_focus (s_tFind); ui_textbox_select (s_tFind, 0, 10000); }
	else ui_w_focus (g_code.view);
	redraw_all ();
}
void find_next (bool back)
{
	Doc *d = g.code ();
	if (!d) return;
	if (s_what.empty ()) { find_show (true, s_repl); return; }
	int r = d->code.find (s_what, ui_w_get_value (s_case) != 0, back);
	if (!r) status (TR ("Introuvable."));
	else { if (r == 2) status (back ? TR ("La recherche a repris à la fin.") : TR ("La recherche a repris au début.")); g_code.reveal (true); }
	ui_view_dirty (s_find);
}
bool editor_event (long w, long code)
{
	if (w == s_tFind)
	{
		s_what = (const char *) ui_w_get_text (s_tFind);
		if (code == UN_ACTIVATE) find_next (false);
		else if (Doc *d = g.code ()) { d->code.go (d->code.from (), false); if (!s_what.empty () && d->code.find (s_what, ui_w_get_value (s_case) != 0, false)) g_code.reveal (true); }
		ui_view_dirty (s_find);
		return true;
	}
	if (w == s_tRepl) { if (code == UN_ACTIVATE) find_next (false); return true; }
	if (w == s_case) { ui_view_dirty (s_find); return true; }
	return false;
}
bool editor_key (int hid, int)
{
	long f = ui_w_get_focus ();
	if (s_shown && hid == KEY_ESC && (f == s_tFind || f == s_tRepl || f == s_case || f == g_code.view)) { find_show (false); return true; }
	return false;
}
void go_line ()
{
	Doc *d = g.code ();
	if (!d) return;
	Str s = num (d->code.caret.line + 1);
	if (!ask ("Aller à la ligne", fmt (TR ("Numéro, de 1 à %d :"), (int) d->code.lines.size ()), s)) return;
	d->code.go (d->code.clamp ({ atoi (s.c_str ()) - 1, 0 }), false);
	g_code.reveal (true);
	ui_w_focus (g_code.view);
}
void code_menu (int x, int y)
{
	Doc *d = g.code ();
	if (!d) return;
	std::vector<int> ids;
	Strs items;
	auto add = [&] (const char *t, int id) { items.push_back (t); ids.push_back (id); };
	Problem here;
	bool fix = false;
	for (const Problem &p : d->problems) if (p.line == d->code.caret.line && RULES[p.rule].fix != FX_NONE && !fix && (p.col <= d->code.caret.col + 1) && p.col + p.len + 1 >= d->code.caret.col) { here = p; fix = true; }
	static const char *const FIX[] = { "", "Créer le fichier", "Ajouter un texte alternatif", "Fermer la balise", "Indiquer la langue", "Ajouter le réglage pour les téléphones", "Retirer", "Ajouter rel=\"noopener\"" };
	if (fix) { add (FIX[RULES[here.rule].fix], -2); add ("-", 0); }
	bool sel = d->code.selected ();
	add (sel ? "Couper" : "Couper la ligne", M_CUT); add (sel ? "Copier" : "Copier la ligne", M_COPY); add ("Coller", M_PASTE); add ("-", 0);
	add ("Commenter", M_COMMENT); add ("Mettre en forme", M_FORMAT); add ("-", 0); add ("Voir dans Jet", M_VIEW);
	int r = popup (g_code.view, x, y, items);
	if (r < 0 || r >= (int) ids.size ()) return;
	if (ids[(size_t) r] == -2) fix_problem (d, here);
	else if (ids[(size_t) r]) command (ids[(size_t) r]);
}

// ---- Ctrl+P : aller a un fichier --------------------------------------------------------------------------------------------------------------------
static long s_goBox, s_goList;
static Strs s_goFound;
static void go_fill ()
{
	Str q = fold (trim ((const char *) ui_w_get_text (s_goBox)));
	std::vector<std::pair<int, Str> > v;
	for (const Entry &e : g.site.files)
	{
		if (e.dir) continue;
		Str l = fold (e.rel), b = fold (base_name (e.rel));
		int score = q.empty () ? 5 : begins (b, q.c_str ()) ? 0 : has (b, q.c_str ()) ? 1 : has (l, q.c_str ()) ? 2 : -1;
		if (score < 0) { size_t k = 0; for (char c : l) if (k < q.size () && c == q[k]) k++; if (k == q.size ()) score = 3; }
		if (score >= 0) v.push_back ({ score, e.rel });
	}
	std::stable_sort (v.begin (), v.end (), [] (auto &a, auto &b) { return a.first < b.first; });
	ui_list_clear (s_goList);
	s_goFound.clear ();
	for (auto &x : v) { if (s_goFound.size () >= 200) break; ui_list_add (s_goList, (long) x.second.c_str (), (long) s_goFound.size ()); s_goFound.push_back (x.second); }
	ui_w_set_value (s_goList, s_goFound.empty () ? -1 : 0);
	ui_w_draw (s_goList);
}
static long go_event (long d, long w, long code)
{
	if (w == s_goBox && code == UN_CHANGE) go_fill ();
	if ((w == s_goBox || w == s_goList) && code == UN_ACTIVATE) ui_dialog_close (d, 1);
	return 0;
}
void go_file ()
{
	if (!g.site.open ()) return;
	long d = ui_dialog_begin (520, 420, (long) TR ("Aller à un fichier"));
	s_goBox = ui_textbox (16, 16, 488, 30, 0);
	ui_textbox_hint (s_goBox, (long) TR ("Une partie de son nom"));
	s_goList = ui_list (16, 54, 488, 300, UL_NOSORT);
	go_fill ();
	long e = ui_dialog_button (d, 0, (long) TR ("Ouvrir"), 1, UB_DEFAULT, 506);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	ui_w_focus (s_goBox);
	long r = ui_dialog_run (d, (long) go_event, 0), k = ui_w_get_value (s_goList);
	ui_dialog_end (d);
	redraw_all ();
	if (r == 1 && k >= 0 && k < (long) s_goFound.size ()) { go_space (SP_FILES); open_file (s_goFound[(size_t) k]); }
}
