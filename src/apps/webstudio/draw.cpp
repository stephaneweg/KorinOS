//
// draw.cpp -- texte, boites, zones cliquables, barres de defilement, petits dialogues (ui.h)
//
#include "ui.h"
#include <map>
#include <set>
#include <stdio.h>
#include <string.h>

unsigned jet (int tj) { return ((const unsigned *) ui_tokens ())[tj / 4] & 0xFFFFFF; }
static bool dark () { unsigned c = jet (TJ_SURFACE); return ((c >> 16 & 255) + (c >> 8 & 255) + (c & 255)) < 384; }
unsigned accent () { return jet (dark () ? TJ_ACCENT_VIVID : TJ_ACCENT); }
unsigned tone (int tj) { return ui_mix (jet (tj), jet (TJ_TEXT1), dark () ? 70 : tj == TJ_WARNING ? 110 : 60); }
int text_w (const Str &s, int px, long f) { return s.empty () ? 0 : (int) ui_text_width ((long) s.c_str (), px, f ? f : F_UI ()); }
int text (const Str &s, int x, int base, unsigned c, int px, long f, int max)
{
	if (s.empty ()) return 0;
	if (!f) f = F_UI ();
	int w = text_w (s, px, f);
	if (max && w > max) { if (max > 8) ui_text_fit ((long) s.c_str (), x, base, c, px, f, max); return max; }
	ui_text ((long) s.c_str (), x, base, c, px, f, 0);
	return w;
}
int wrapped (const Str &s, int x, int y, int w, unsigned c, int px, bool measure) { return (int) ui_text_wrap ((long) s.c_str (), x, y, w, c, F_UI (), px, measure ? 1 : 0); }
void glyph (const char *n, int x, int y, int side, unsigned c) { ui_glyph ((long) n, x, y, side, c); }
void box (int x, int y, int w, int h, int r, unsigned fill, unsigned edge)
{
	ui_rbox (x, y, w, h, r, edge, edge);
	ui_rbox (x + 1, y + 1, w - 2, h - 2, r > 1 ? r - 1 : r, fill, fill);
}
void chevron (int x, int y, bool open, unsigned c)
{
	int a = 16 * x, b = 16 * y;
	if (open) { ui_vp_line (a - 60, b - 28, a, b + 32, 24, c); ui_vp_line (a, b + 32, a + 60, b - 28, 24, c); }
	else { ui_vp_line (a - 28, b - 60, a + 32, b, 24, c); ui_vp_line (a + 32, b, a - 28, b + 60, 24, c); }
}

// ---- des zones cliquables --------------------------------------------------------------------------------------------------------------------
static std::map<long, std::pair<int, int> > s_at;
void view_place (long v, int x, int y, int w, int h) { s_at[v] = { x, y }; ui_w_move (v, x, y, std::max (w, 1), std::max (h, 1)); ui_view_dirty (v); }
void view_xy (long v, int *x, int *y) { auto k = s_at.find (v); *x = k == s_at.end () ? 0 : k->second.first; *y = k == s_at.end () ? 0 : k->second.second; }
void put_on (long widget, long v, int x, int y, int w, int h) { int a, b; view_xy (v, &a, &b); ui_w_move (widget, a + x, b + y, w, h); }
void Hots::mouse (long view, long kind, long x, long y, long info)
{
	int b = (int) (info >> 8) & 0xFF, was = over;
	mx = kind == 3 ? -1 : (int) x; my = kind == 3 ? -1 : (int) y;
	over = -1;
	for (int i = (int) v.size () - 1; i >= 0 && over < 0; i--) if (hover (v[(size_t) i].x, v[(size_t) i].y, v[(size_t) i].w, v[(size_t) i].h)) over = i;
	if (over != was)
	{
		ui_w_cursor (view, over >= 0 && v[(size_t) over].run ? UC_HAND : UC_ARROW);
		ui_view_dirty (view);
		int vx, vy;
		view_xy (view, &vx, &vy);
		if (over >= 0 && !v[(size_t) over].tip.empty ()) ui_tip_at (vx + v[(size_t) over].x, vy + v[(size_t) over].y + v[(size_t) over].h + 4, (long) v[(size_t) over].tip.c_str ());
		else ui_tip_at (0, 0, 0);
	}
	if (kind != 1 || over < 0) return;
	Hot h = v[(size_t) over];
	if ((b & 2) && h.menu) later (h.menu);
	else if ((b & 1) && h.run) later (h.run);
}
int Hots::button (int x, int y, const Str &label, std::function<void ()> run, int kind, const char *gl, bool off)
{
	int tw = text_w (label, 13), w = tw + 24 + (gl ? 22 : 0), h = 28;
	bool hot = !off && hover (x, y, w, h);
	unsigned face = jet (TJ_FACE), c = off ? jet (TJ_TEXT3) : jet (TJ_TEXT1);
	if (kind == 1 && !off) { unsigned a = hot ? jet (TJ_ACCENT_DARK) : jet (TJ_ACCENT); ui_rbox (x, y, w, h, 7, a, a); c = 0xFFFFFF & ui_ink (a); }
	else if (kind == 2) { if (hot) ui_rbox (x, y, w, h, 7, jet (TJ_HOVER), jet (TJ_HOVER)); }
	else box (x, y, w, h, 7, hot ? jet (TJ_HOVER) : jet (TJ_RAISED), off ? ui_mix (face, jet (TJ_LINE_STRONG), 128) : jet (TJ_LINE_STRONG));
	if (gl) glyph (gl, x + 9, y + 6, 16, c);
	text (label, x + 12 + (gl ? 20 : 0), y + 19, c, 13);
	if (!off) add (x, y, w, h, run);
	return w;
}
int Hots::link (int x, int base, const Str &label, std::function<void ()> run, int px)
{
	int w = text_w (label, px);
	bool hot = hover (x, base - px, w, px + 6);
	text (label, x, base, accent (), px);
	if (hot) ui_fill (x, base + 2, w, 1, accent ());
	add (x, base - px, w, px + 6, run);
	return w;
}

// ---- defiler ----------------------------------------------------------------------------------------------------------------------------------
void Scroll::paint (int x_, int y_, int w_, int h_, bool across)
{
	x = x_; y = y_; w = w_; h = h_;
	if (!shown ()) return;
	int len = across ? w : h, thumb = std::max (28, (int) ((long long) len * page / total)), at = (int) ((long long) (len - thumb) * pos / std::max (1, total - page));
	unsigned c = ui_mix (jet (TJ_SURFACE), jet (TJ_TEXT3), drag ? 190 : 110);
	if (across) ui_rbox (x + at, y + 2, thumb, h - 4, 3, c, c);
	else ui_rbox (x + 2, y + at, w - 4, thumb, 3, c, c);
}
bool Scroll::mouse (long kind, int mx, int my, int b, bool across)
{
	int len = across ? w : h, thumb = shown () ? std::max (28, (int) ((long long) len * page / total)) : 0, room = std::max (1, len - thumb), p = across ? mx - x : my - y;
	if (kind == 1 && (b & 1) && shown () && mx >= x && mx < x + w && my >= y && my < y + h)
	{
		int at = (int) ((long long) room * pos / std::max (1, total - page));
		drag = true;
		grab = p >= at && p < at + thumb ? p - at : thumb / 2;
		pos = (int) ((long long) (p - grab) * (total - page) / room);
		clamp ();
		return true;
	}
	if (!drag) return false;
	if (kind == 2 || !(b & 1)) { drag = false; return true; }
	pos = (int) ((long long) (p - grab) * (total - page) / room);
	clamp ();
	return true;
}

static std::set<long> s_boxes;
// ---- menus, questions -------------------------------------------------------------------------------------------------------------------------
int popup (long view, int x, int y, const Strs &items)
{
	Str b;
	int w = 160, vx = 0, vy = 0;
	if (view) view_xy (view, &vx, &vy);
	for (const Str &i : items)
	{
		bool off = i[0] == '!';
		Str t = i == "-" ? i : Str (TR (i.c_str () + (off ? 1 : 0)));
		w = std::max (w, text_w (t, 14) + 44);
		if (off) b += '\x01';
		b += t;
		b += '\0';
	}
	b += '\0';
	return (int) ui_popup_local (vx + x, vy + y, (long) b.data (), w);
}
void tell (const Str &t, const Str &m) { ui_message ((long) TR (t.c_str ()), (long) m.c_str (), UM_OK); redraw_all (); }
bool sure (const Str &t, const Str &q) { bool r = ui_message ((long) TR (t.c_str ()), (long) replaced (q, " ?", "\xC2\xA0?").c_str (), UM_OKCANCEL) == 1; redraw_all (); return r; }
bool ask (const Str &t, const Str &q, Str &s)
{
	char b[1024];
	snprintf (b, sizeof b, "%s", s.c_str ());
	bool r = ui_ask ((long) TR (t.c_str ()), (long) TR (q.c_str ()), (long) b, sizeof b) == 1;
	s = b;
	redraw_all ();
	return r;
}
static long form_event (long d, long w, long code) { if (code == UN_ACTIVATE && s_boxes.count (w)) ui_dialog_close (d, 1); return 0; }	// (Entree dans une case : le bouton principal)
bool form (const Str &title, std::vector<Field> &f, const Str &ok, int W, int *second, const Str &other)
{
	const int L = 160;
	int H = 16;
	std::vector<int> hs;
	for (Field &x : f) { int h = x.kind == 4 ? wrapped (TR (x.label.c_str ()), 0, 0, W - 40, 0, 13, true) + 12 : x.kind == 2 ? 32 : 40; if (!x.hint.empty () && x.kind == 2) h += 18; hs.push_back (h); H += h; }
	long d = ui_dialog_begin (W, H + 60, (long) TR (title.c_str ()));
	int y = 16;
	long first = 0;
	for (size_t i = 0; i < f.size (); i++)
	{
		Field &x = f[i];
		const char *l = TR (x.label.c_str ());
		if (x.kind == 4) ui_label (20, y, W - 40, hs[i], (long) l, ULB_WRAP | ULB_DIM);
		else if (x.kind == 2) { x.w = ui_checkbox (L, y, W - L - 20, 26, (long) l, x.on ? 1 : 0); if (!x.hint.empty ()) ui_label (L + 26, y + 26, W - L - 46, 18, (long) TR (x.hint.c_str ()), ULB_DIM); }
		else
		{
			ui_label (20, y + 5, L - 26, 20, (long) l, 0);
			if (x.kind == 3)
			{
				Str t;
				for (const Str &q : split (x.items, '|')) t += (t.empty () ? "" : "|") + Str (TR (q.c_str ()));
				x.w = ui_dropdown (L, y, W - L - 20, 30, (long) t.c_str ());
				ui_w_set_value (x.w, atoi (x.value.c_str ()));
			}
			else
			{
				x.w = ui_textbox (L, y, W - L - 20, 30, x.kind == 1 ? UTF_PASSWORD : 0);
				ui_w_set_text (x.w, (long) x.value.c_str ());
				if (!x.hint.empty ()) ui_textbox_hint (x.w, (long) TR (x.hint.c_str ()));
				s_boxes.insert (x.w);
				if (!first) first = x.w;
			}
		}
		y += hs[i];
	}
	long e = ui_dialog_button (d, 0, (long) TR (ok.c_str ()), 1, UB_DEFAULT, W - 14);
	if (!other.empty ()) e = ui_dialog_button (d, 2, (long) TR (other.c_str ()), 2, 0, e);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	if (first) { ui_w_focus (first); ui_textbox_select (first, 0, 10000); }
	long r = ui_dialog_run (d, (long) form_event, 0);
	s_boxes.clear ();
	for (Field &x : f)
	{
		if (x.kind == 2) x.on = ui_w_get_value (x.w) != 0;
		else if (x.kind == 3) x.value = num (ui_w_get_value (x.w));
		else if (x.w) x.value = (const char *) ui_w_get_text (x.w);
	}
	ui_dialog_end (d);
	if (second) *second = r == 2;
	redraw_all ();
	return r > 0;
}
