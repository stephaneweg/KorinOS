//
// panel.cpp -- le volet du copilote (panel.h)
//
#include "panel.h"
#include <algorithm>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>

namespace copilot {

typedef std::string Str;
static Panel *s_one;						// (un volet par app)
static const char *tr (const char *s) { return (const char *) ui_tr ((long) s); }
static unsigned jet (int off) { return ((const unsigned *) ui_tokens ())[off / 4] & 0xFFFFFF; }
static unsigned accent () { return jet (((const unsigned *) ui_tokens ())[TJ_DARK / 4] ? TJ_ACCENT : TJ_ACCENT_DARK); }
static unsigned mixed (int k) { return (unsigned) ui_mix (jet (TJ_FACE), jet (TJ_ACCENT), k); }
static double now ()
{
	struct timespec t;
	clock_gettime (CLOCK_MONOTONIC, &t);
	return (double) t.tv_sec + (double) t.tv_nsec / 1e9;
}
static Str trim (const Str &s)
{
	size_t a = s.find_first_not_of (" \t\r\n"), b = s.find_last_not_of (" \t\r\n");
	return a == Str::npos ? Str () : s.substr (a, b - a + 1);
}
static Str plain (const Str &s)					// sans les « ** » du Markdown
{
	Str o;
	for (size_t i = 0; i < s.size (); i++) { if (s[i] == '*' && i + 1 < s.size () && s[i + 1] == '*') { i++; continue; } o += s[i]; }
	while (!o.empty () && o.back () == '\n') o.pop_back ();
	return o;
}
static const char *const MODELS[] = { "sonnet", "opus", "haiku", "fable" };

// ---- ce qui est joint ----------------------------------------------------------------------------------------------------------
std::vector<Str> Panel::chips ()
{
	std::vector<Str> v = m_host.refs ();
	for (const File &f : m_files) v.push_back (f.name);
	return v;
}
int Panel::chips_h ()
{
	std::vector<Str> v = chips ();
	int x = 12, rows = v.empty () ? 0 : 1;
	for (const Str &l : v)
	{
		int cw = std::min (m_w - 24, (int) ui_text_width ((long) l.c_str (), 12, (long) m_ui->font) + 36);
		if (x + cw > m_w - 12 && x > 12) { x = 12; rows++; }
		x += cw + 6;
	}
	return std::min (rows, 4) * 26;
}
bool Panel::attach (const Str &path)
{
	Str name = path.substr (path.find_last_of ('/') + 1), why, mime;
	const char *dot = strrchr (name.c_str (), '.'), *e = dot ? dot + 1 : "";
	bool pdf = !strcasecmp (e, "pdf");
	mime = pdf ? "application/pdf" : !strcasecmp (e, "png") ? "image/png" : !strcasecmp (e, "gif") ? "image/gif" : !strcasecmp (e, "webp") ? "image/webp"
		: !strcasecmp (e, "jpg") || !strcasecmp (e, "jpeg") ? "image/jpeg" : "";
	const size_t most = pdf ? 15u << 20 : 3700u << 10;		// (Claude prend 5 Mo de base64 par image)
	Str data;
	FILE *f = mime.empty () ? 0 : fopen (path.c_str (), "rb");
	if (mime.empty ()) why = tr ("ce n'est ni une image (PNG, JPEG, GIF, WebP) ni un PDF.");
	else if (!f) why = tr ("le fichier ne s'ouvre pas.");
	else
	{
		char b[16384];
		size_t n;
		while (data.size () <= most && (n = fread (b, 1, sizeof b, f)) > 0) data.append (b, n);
		fclose (f);
		if (data.empty ()) why = tr ("le fichier est vide.");
		else if (data.size () > most) why = tr (pdf ? "le fichier est trop gros (15 Mo au plus)." : "l'image est trop grosse (3,7 Mo au plus).");
		else if (m_files.size () >= 6) why = tr ("six fichiers au plus par message.");
	}
	if (!why.empty ()) { ui_message ((long) tr ("Joindre un fichier"), (long) (name + " : " + why).c_str (), UM_OK); return false; }
	m_files.push_back ({ name, mime, base64 (data.data (), data.size ()) });
	return true;
}
void Panel::pick_file ()
{
	char path[1024] = "";
	ui_file_filter ((long) "*.png;*.jpg;*.jpeg;*.webp;*.gif;*.pdf");
	long ok = ui_file_open ((long) "HOME:/", (long) path, (long) sizeof path);
	ui_file_filter (0);
	ui_w_draw (0);
	if (ok == 1 && path[0]) attach (path);
	dirty ();
	focus ();
}

// ---- la conversation ------------------------------------------------------------------------------------------------------------
int Panel::message (const Msg &m, int y, int w, bool measure)	// -> sa hauteur
{
	long font = (long) m_ui->font;
	int cw = w - 32;
	if (m.role == USER)
	{
		int bw = cw - 28, h = (int) ui_text_wrap ((long) m.text.c_str (), 0, 0, bw - 20, 0, font, 13, 1) + 16 + (int) m.refs.size () * 18;
		if (measure) return h;
		ui_rbox (16 + 28, y, bw, h, 9, mixed (36), mixed (36));
		int ty = y + 8;
		for (const Str &r : m.refs) { ui_text_fit ((long) r.c_str (), 54, ty + 12, accent (), 12, font, bw - 20); ty += 18; }
		ui_text_wrap ((long) m.text.c_str (), 54, ty, bw - 20, jet (TJ_TEXT1), font, 13, 0);
		return h;
	}
	if (m.role == TOOL)
	{
		bool bad = m.text[0] == '!';
		size_t e = m.text.find (' ');
		Str name = m.text.substr (1, e == Str::npos ? e : e - 1);
		if (name == "ask_question") return 0;		// (la question se voit)
		if (measure) return 16;
		Str t = m_host.words (name) + (bad ? Str (" : ") + tr ("refusé, il recommence") : Str ());
		ui_vp_disc (22 * 16, (y + 8) * 16, 40, jet (bad ? TJ_WARNING : TJ_SUCCESS));
		ui_text_fit ((long) t.c_str (), 32, y + 12, jet (TJ_TEXT2), 12, font, cw - 16);
		return 16;
	}
	Str t = plain (m.text);
	bool err = m.role == ERROR, info = m.role == INFO;
	int pad = err ? 8 : 0, size = info ? 12 : 14, tw = cw - pad * 2, h = (int) ui_text_wrap ((long) t.c_str (), 0, 0, tw, 0, font, size, 1) + pad * 2;
	if (measure) return h;
	if (err) { unsigned c = (unsigned) ui_mix (jet (TJ_FACE), jet (TJ_DANGER), 40); ui_rbox (16, y, cw, h, 8, c, c); }
	ui_text_wrap ((long) t.c_str (), 16 + pad, y + pad, tw, jet (info ? TJ_TEXT2 : TJ_TEXT1), font, size, 0);
	return h;
}
int Panel::row (const Str &t, int y, int w, bool measure, std::function<void ()> f)	// une ligne a cliquer -> sa hauteur
{
	int h = (int) ui_text_wrap ((long) t.c_str (), 0, 0, w - 56, 0, (long) m_ui->font, 13, 1) + 14;
	if (measure) return h;
	bool hot = hover (16, y, w - 32, h);
	unsigned e = hot ? accent () : jet (TJ_LINE_STRONG), c = mixed (hot ? 44 : 0);
	ui_rbox (16, y, w - 32, h, 8, e, e);
	ui_rbox (17, y + 1, w - 34, h - 2, 7, c, c);
	ui_text_wrap ((long) t.c_str (), 28, y + 7, w - 56, jet (TJ_TEXT1), (long) m_ui->font, 13, 0);
	m_hots.push_back ({ 16, y, w - 32, h, f });
	return h;
}
void Panel::paint (int w, int h)
{
	m_hots.clear ();
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	long font = (long) m_ui->font;
	int top = 48, bottom = ask_top () - 6;
	ui_fill (0, top - 1, w, 1, jet (TJ_LINE));
	std::vector<int> hs;
	int all = 12;
	for (const Msg &m : talk.msgs) { hs.push_back (message (m, 0, w, true)); if (hs.back ()) all += hs.back () + 10; }
	bool choices = !talk.busy && !talk.msgs.empty ();
	if (choices) for (const Str &c : m_choices) all += row (c, 0, w, true, nullptr) + 6;
	if (talk.busy) all += 22;
	m_viewH = bottom - top;
	m_up = std::max (0, std::min (m_up, all - m_viewH));
	ui_clip (0, top, w, std::max (1, m_viewH));
	if (talk.msgs.empty ())
	{
		int y = top + 16;
		y += (int) ui_text_wrap ((long) m_host.intro (0), 16, y, w - 32, jet (TJ_TEXT1), font, 14, 0) + 10;
		y += (int) ui_text_wrap ((long) m_host.intro (1), 16, y, w - 32, jet (TJ_TEXT2), font, 13, 0) + 18;
		for (const Starter &s : m_host.starters ())
		{
			const char *q = s.text;
			y += row (tr (s.label), y, w, false, [this, q] { Str t = tr (q); write (t + (strchr (".?!", t.back ()) ? "" : " ")); }) + 6;
		}
	}
	else
	{
		int y = top + 12 + std::min (0, m_viewH - all) + m_up;
		for (size_t i = 0; i < hs.size (); i++) { if (y + hs[i] >= top && y < bottom) message (talk.msgs[i], y, w, false); if (hs[i]) y += hs[i] + 10; }
		if (choices) for (const Str &c : m_choices) { Str t = c; y += row (t, y, w, false, [this, t] { send (t); }) + 6; }
		if (talk.busy)
			for (int i = 0, k = (int) (now () * 3) % 3; i < 3; i++) ui_vp_disc ((22 + i * 12) * 16, (y + 8) * 16, 52, jet (i == k ? TJ_ACCENT : TJ_LINE_STRONG));
	}
	ui_clip (0, 0, 0, 0);
	// (une ligne sortie du cadre ne se clique pas)
	for (Hot &x : m_hots) { int a = std::max (x.y, top), b = std::min (x.y + x.h, bottom); x.y = a; x.h = std::max (0, b - a); }
	ui_fill (0, bottom, w, 1, jet (TJ_LINE));
	std::vector<Str> v = chips ();
	const int own = (int) v.size () - (int) m_files.size ();
	int x = 12, y = ask_top () + 2;
	for (int i = 0; i < (int) v.size (); i++)
	{
		int cw = std::min (w - 24, (int) ui_text_width ((long) v[i].c_str (), 12, font) + 36);
		if (x + cw > w - 12 && x > 12) { x = 12; y += 26; }
		if (y > h - 128 - 22) break;
		unsigned c = mixed (hover (x, y, cw, 22) ? 64 : 36);
		ui_rbox (x, y, cw, 22, 6, c, c);
		ui_text_fit ((long) v[i].c_str (), x + 8, y + 15, accent (), 12, font, cw - 30);
		if (i < own) m_hots.push_back ({ x, y, cw - 20, 22, [this, i] { m_host.ref_show (i); } });
		int qx = x + cw - 12, qy = y + 11;
		ui_vp_line ((qx - 3) * 16, (qy - 3) * 16, (qx + 3) * 16, (qy + 3) * 16, 22, accent ());
		ui_vp_line ((qx - 3) * 16, (qy + 3) * 16, (qx + 3) * 16, (qy - 3) * 16, 22, accent ());
		m_hots.push_back ({ x + cw - 20, y, 20, 22, [this, i, own]
		{
			if (i < own) m_host.ref_drop (i);
			else if (i - own < (int) m_files.size ()) m_files.erase (m_files.begin () + (i - own));
		} });
		x += cw + 6;
	}
	ui_fill (0, 0, 1, h, jet (TJ_LINE));
}
long Panel::s_paint (long, long w, long h) { if (s_one) s_one->paint ((int) w, (int) h); return 0; }
long Panel::s_mouse (long, long k, long x, long y, long info)
{
	Panel *p = s_one;
	if (!p) return 0;
	p->m_mx = k == 3 ? -1 : (int) x; p->m_my = k == 3 ? -1 : (int) y;
	int was = p->m_over;
	p->m_over = -1;
	for (int i = (int) p->m_hots.size () - 1; i >= 0 && p->m_over < 0; i--) { const Hot &h = p->m_hots[i]; if (p->hover (h.x, h.y, h.w, h.h)) p->m_over = i; }
	if (p->m_over != was)
	{
#ifndef __linux__					// (le port Linux n'a pas ui_w_cursor)
		ui_w_cursor (p->m_view, p->m_over >= 0 ? UC_HAND : UC_ARROW);
#endif
		p->dirty ();
	}
	if (k == 1 && (info >> 8 & 1) && p->m_over >= 0) p->m_later.push_back (p->m_hots[p->m_over].run);
	return 0;
}
long Panel::s_wheel (long, long n) { if (s_one) { s_one->m_up += (int) n * 54; s_one->dirty (); } return 0; }

// ---- ce qui part, ce qui revient --------------------------------------------------------------------------------------------------
void Panel::send (const Str &text)
{
	if (talk.busy) return;
	std::vector<Str> tags = chips ();
	std::vector<File> files;
	files.swap (m_files);
	std::vector<Str> choices;
	choices.swap (m_choices);
	Str p = m_host.prompt (text), names;
	for (const File &f : files) names += (names.empty () ? "" : ", ") + f.name;
	if (!names.empty ()) p = "[Fichiers joints : " + names + "]\n" + p;
	m_up = 0;
	m_mx = m_my = m_over = -1;			// (ce qui viendra sous la souris n'est pas ce qu'on vient de cliquer)
	if (!talk.send (text, p, tags, files)) { m_files.swap (files); m_choices.swap (choices); write (text); }
	dirty ();
}
void Panel::send_or_stop ()
{
	if (talk.busy) { talk.interrupt (); return; }
	Str t = trim ((const char *) ui_w_get_text (m_ask));
	if (t.empty ()) return;
	ui_w_set_text (m_ask, (long) "");
	send (t);
}
void Panel::asked (const Str &q, const std::vector<Str> &choices)
{
	talk.msgs.push_back ({ AI, q, {} });
	talk.rev++;
	m_choices = choices;
}
void Panel::reset () { talk.reset (); m_choices.clear (); m_files.clear (); m_up = 0; m_busy = false; if (m_send) ui_w_set_text (m_send, (long) tr ("Envoyer")); dirty (); }
void Panel::tick ()
{
	std::vector<std::function<void ()> > run;
	run.swap (m_later);
	for (auto &f : run) if (f) f ();
	if (!run.empty ()) dirty ();
	talk.tick ();
	if (talk.busy != m_busy)
	{
		m_busy = talk.busy;
		if (m_send) ui_w_set_text (m_send, (long) tr (m_busy ? "Arrêter" : "Envoyer"));
		Str c = m_busy ? Str () : m_host.changed ();
		if (!c.empty ()) { talk.msgs.push_back ({ INFO, c, {} }); talk.rev++; }
		dirty ();
	}
	if (talk.rev != m_rev || (m_busy && now () - m_anim > 0.33)) { m_rev = talk.rev; m_anim = now (); dirty (); }
	if (m_on) ui_view_flush ();
}

// ---- les controles ------------------------------------------------------------------------------------------------------------------
void Panel::init (ui_vars *ui)
{
	s_one = this;
	m_ui = ui;
	m_view = ui_view (0, 0, 10, 10, 0);
	ui_view_on (m_view, (long) s_paint, (long) s_mouse, 0, (long) s_wheel);
	m_model = ui_dropdown (0, 0, 10, 30, (long) "Sonnet|Opus|Haiku|Fable");
	ui_w_set_value (m_model, 0);
	ui_w_tip (m_model, (long) tr ("Le modèle de Claude ; en changer commence une nouvelle conversation"));
	m_new = ui_pushbutton (0, 0, 10, 30, (long) tr ("Nouvelle"), 0);
	ui_w_tip (m_new, (long) tr ("Une nouvelle conversation"));
	m_ask = ui_textarea (0, 0, 10, 10, UTA_VSCROLL);
	m_add = ui_pushbutton (0, 0, 10, 30, (long) m_host.add_label (), 0);
	ui_w_tip (m_add, (long) m_host.add_tip ());
	m_file = ui_pushbutton (0, 0, 10, 30, (long) tr ("Image…"), 0);
	ui_w_tip (m_file, (long) tr ("Joindre une image ou un PDF : un croquis, une photo, un plan"));
	m_send = ui_pushbutton (0, 0, 10, 30, (long) tr ("Envoyer"), UB_DEFAULT);
	for (long c : { m_model, m_new, m_ask, m_add, m_file, m_send }) ui_w_set_parent (c, m_view);
	place (0, 0, 10, 10, false);
}
void Panel::place (int x, int y, int w, int h, bool on)
{
	if (!m_view) return;
	m_on = on;
	m_x = x; m_y = y; m_w = std::max (1, w); m_h = std::max (1, h);
	for (long c : { m_view, m_model, m_new, m_ask, m_add, m_file, m_send }) ui_w_show (c, on);
	if (!on) return;
	ui_w_move (m_view, x, y, m_w, m_h);
	ui_w_move (m_model, x + 12, y + 9, 120, 30);
	ui_w_move (m_new, x + w - 12 - 110, y + 9, 110, 30);
	ui_w_move (m_ask, x + 12, y + h - 122, w - 24, 72);
	int bw = (int) ui_text_width ((long) m_host.add_label (), 14, (long) m_ui->font) + 26;
	ui_w_move (m_add, x + 12, y + h - 42, bw, 30);
	ui_w_move (m_file, x + 12 + bw + 6, y + h - 42, 82, 30);
	ui_w_move (m_send, x + w - 12 - 90, y + h - 42, 90, 30);
	dirty ();
}
void Panel::focus () { if (m_on) ui_w_focus (m_ask); }
void Panel::write (const Str &t) { ui_w_set_text (m_ask, (long) t.c_str ()); ui_textarea_goto (m_ask, (long) t.size ()); focus (); }
bool Panel::idle () { return !*(const char *) ui_w_get_text (m_ask) && chips ().empty (); }
bool Panel::key ()
{
	if (!m_on || ui_w_get_focus () != m_ask) return false;
	int code = (int) ui_ev_field (m_ui, EV_CODE), mods = (int) ui_ev_field (m_ui, EV_MODS);
	if (code == 0x28 && !(mods & (UI_MOD_SHIFT | UI_MOD_CTRL | UI_MOD_ALT))) { if (!talk.busy) send_or_stop (); return true; }
	// (annuler... : par le menu de l'app)
	long id = (mods & UI_MOD_CTRL) && !*(const char *) ui_w_get_text (m_ask) ? ui_menu_key (0) : -1;
	if (id >= 0 && m_host.shortcut ((int) id)) return true;
	if (code == 0x29) { if (talk.busy) talk.interrupt (); else { ui_w_focus (0); m_host.leave (); } return true; }
	return false;
}
bool Panel::event (long w, long code)
{
	if (!w || !m_view) return false;
	if (w == m_send) { if (code == UN_ACTIVATE) send_or_stop (); return true; }
	if (w == m_new) { if (code == UN_ACTIVATE) reset (); return true; }
	if (w == m_add) { if (code == UN_ACTIVATE) { m_host.add (); dirty (); } return true; }
	if (w == m_file) { if (code == UN_ACTIVATE) m_later.push_back ([this] { pick_file (); }); return true; }
	if (w == m_model)
	{
		int k = (int) ui_w_get_value (m_model);
		if (code == UN_CHANGE && k >= 0 && k < 4 && talk.model != MODELS[k]) { talk.model = MODELS[k]; reset (); }
		return true;
	}
	return w == m_ask;
}

} // namespace copilot
