//
// side.cpp -- le volet de droite : ce qu'il faut savoir de la scene, ou le copilote
//
#include "ui.h"
#include <algorithm>

long g_sideView;
static Hots s_hots;
static int s_x, s_y, s_w = 10, s_h = 10;

// ---- la scene ---------------------------------------------------------------------------------------------------------------------
static long w_title, w_sum, w_people, w_place, w_when, w_note, w_state;
static long s_field;							// le champ en cours : une seule annulation
static double s_fieldAt;
static Str joined (const std::vector<Str> &v) { Str o; for (const Str &x : v) o += (o.empty () ? "" : ", ") + x; return o; }
void side_dirty () { ui_view_dirty (g_sideView); }
void side_sync ()
{
	const Scene *s = scene_at (g.novel, g.scene);
	if (!s) return;
	auto put = [] (long w, const Str &t) { const char *is = (const char *) ui_w_get_text (w); if (!is || t != is) ui_w_set_text (w, (long) t.c_str ()); };
	put (w_title, s->title); put (w_sum, s->summary); put (w_place, s->place); put (w_when, s->when); put (w_note, s->note);
	// (« Anne, » en train d'etre tape reste comme il est)
	if (ui_w_get_focus () != w_people) put (w_people, joined (s->people));
	ui_w_set_value (w_state, s->state);
	side_dirty ();
}
static void apply (long w)
{
	Scene *s = scene_at (g.novel, g.scene);
	if (!s) return;
	if (w != s_field || now_s () - s_fieldAt > 2) mark ();
	s_field = w;
	s_fieldAt = now_s ();
	s = scene_at (g.novel, g.scene);
	Str t = w == w_state ? Str () : Str ((const char *) ui_w_get_text (w));
	if (w == w_title) { s->title = t; page_dirty (); }
	else if (w == w_sum) s->summary = t;
	else if (w == w_place) s->place = trim (t);
	else if (w == w_when) s->when = trim (t);
	else if (w == w_note) s->note = t;
	else if (w == w_state) s->state = (int) ui_w_get_value (w);
	else if (w == w_people) { s->people.clear (); for (const Str &x : split (t, ',')) if (!trim (x).empty ()) s->people.push_back (trim (x)); }
	touch ();
}
static void go_remark (int i)
{
	const Scene *s = scene_at (g.novel, g.scene);
	if (!s || i >= (int) s->remarks.size ()) return;
	size_t a, n;
	if (find_bare (*s->text, s->remarks[i].quote, &a, &n)) { open_scene (g.scene, a, n); page_focus (); }
}
static void drop_remark (int i)
{
	mark ();
	Scene *s = scene_at (g.novel, g.scene);
	if (s && i < (int) s->remarks.size ()) s->remarks.erase (s->remarks.begin () + i);
	touch ();
}
static void ask_with (const Str &text);
static void remark_menu (int i, int x, int y)
{
	switch (popup (g_sideView, x, y, { "Aller au passage", "Donner au copilote", "-", "Retirer la remarque" }))
	{
	case 0: go_remark (i); break;
	case 1:
	{
		const Remark m = scene_at (g.novel, g.scene)->remarks[i];
		Ref r;
		r.scene = g.scene;
		r.text = m.quote;
		if (m.quote.empty ()) r.kind = RF_SCENE; else r.at = scene_at (g.novel, g.scene)->text->find (m.quote);
		add_ref (r);
		ask_with (m.text);
		break;
	}
	case 3: drop_remark (i); break;
	}
}
void add_remark ()
{
	Str q = g.page.selection_md ();
	if (q.find ('\n') != Str::npos) q = q.substr (0, q.find ('\n'));
	char b[600] = "";
	if (ui_ask ((long) TR ("Remarque"), (long) TR (q.empty () ? "Une remarque sur toute la scène :" : "Une remarque sur ce passage :"), (long) b, sizeof b) != 1 || trim (b).empty ()) return;
	mark ();
	scene_at (g.novel, g.scene)->remarks.push_back ({ q, trim (b) });
	g.page.go (g.page.caret, false);			// (une touche de plus ne doit pas remplacer le passage)
	touch ();
	g.side = SD_SCENE;
	layout_all ();
}
static void scene_paint (int w, int h)
{
	auto lab = [&] (const char *t, int y) { ui_text ((long) TR (t), 16, y, jet (TJ_TEXT2), 12, F_UI (), 0); };
	lab ("Titre", 24); lab ("Résumé", 78); lab ("Personnages", 178); lab ("Lieu", 232);
	ui_text ((long) TR ("Moment"), w / 2 + 4, 232, jet (TJ_TEXT2), 12, F_UI (), 0);
	lab ("Notes", 286); lab ("État", 386);
	int y = 446;
	const Scene *s = scene_at (g.novel, g.scene);
	if (!s) return;
	ui_text ((long) TR ("Remarques"), 16, y + 4, jet (TJ_TEXT1), 13, F_BOLD (), 0);
	y += 16;
	if (s->remarks.empty ()) { ui_text_wrap ((long) TR ("Sélectionnez un passage, puis Ctrl+M : la remarque reste accrochée au texte. Le copilote en laisse aussi quand il relit."), 16, y, w - 32, jet (TJ_TEXT3), F_UI (), 12, 0); return; }
	for (size_t i = 0; i < s->remarks.size () && y < h; i++)
	{
		const Remark &r = s->remarks[i];
		int k = (int) i, hh = (int) ui_text_wrap ((long) r.text.c_str (), 0, 0, w - 60, 0, F_UI (), 13, 1) + (r.quote.empty () ? 0 : 20) + 12;
		if (s_hots.hover (8, y, w - 16, hh)) ui_rbox (8, y, w - 16, hh, 6, jet (TJ_HOVER), jet (TJ_HOVER));
		ui_fill (12, y + 6, 2, hh - 12, jet (TJ_WARNING));
		int ry = y + 6, my = s_y + y + 20;
		if (!r.quote.empty ()) { ui_text_fit ((long) bare (r.quote).c_str (), 22, ry + 12, jet (TJ_TEXT2), 13, serif (PS_ITALIC), w - 66); ry += 20; }
		ui_text_wrap ((long) r.text.c_str (), 22, ry, w - 60, jet (TJ_TEXT1), F_UI (), 13, 0);
		s_hots.add (8, y, w - 16, hh, [k] { go_remark (k); }, [k, my] { remark_menu (k, s_x + 30, my); });
		int cx = w - 24, cy = y + 15;
		unsigned c = jet (s_hots.hover (cx - 9, cy - 9, 18, 18) ? TJ_DANGER : TJ_TEXT3);
		ui_vp_line ((cx - 4) * 16, (cy - 4) * 16, (cx + 4) * 16, (cy + 4) * 16, 24, c);
		ui_vp_line ((cx - 4) * 16, (cy + 4) * 16, (cx + 4) * 16, (cy - 4) * 16, 24, c);
		s_hots.add (cx - 9, cy - 9, 18, 18, [k] { drop_remark (k); });
		y += hh + 2;
	}
}

// ---- le copilote --------------------------------------------------------------------------------------------------------------------------
static long w_model, w_newTalk, w_ask, w_send, w_addScene;
static int s_up;							// remonte dans la conversation, en pixels
static unsigned s_rev;
static bool s_busy;
static double s_anim;
static int s_talkH, s_viewH;
static const char *const MODELS[] = { "sonnet", "opus", "haiku", "fable" };

static int ref_rows (int w)						// les etiquettes jointes ; leur hauteur
{
	int x = 12, rows = g.refs.empty () ? 0 : 1;
	for (const Ref &r : g.refs) { int cw = std::min (w - 24, (int) ui_text_width ((long) ref_label (g.novel, r).c_str (), 12, F_UI ()) + 36); if (x + cw > w - 12 && x > 12) { x = 12; rows++; } x += cw + 6; }
	return std::min (rows, 4) * 26;
}
static int ask_top () { return s_h - 128 - (g.refs.empty () ? 0 : ref_rows (s_w) + 4); }
static Str plain (const Str &s) { Str o; for (size_t i = 0; i < s.size (); i++) { if (s[i] == '*' && i + 1 < s.size () && s[i + 1] == '*') { i++; continue; } o += s[i]; } while (!o.empty () && o.back () == '\n') o.pop_back (); return o; }

// ce qu'un outil a fait, en mots
static Str tool_words (const Str &t)
{
	static const struct { const char *k, *v; } N[] = { { "get_outline", "a lu le plan" }, { "get_scene", "a lu une scène" }, { "search", "a cherché dans le roman" }, { "get_people", "a lu les personnages" },
		{ "get_places", "a lu les lieux" }, { "get_selection", "a regardé l'écran" }, { "show", "a montré un passage" }, { "replace_text", "a changé un passage" }, { "insert_text", "a ajouté du texte" },
		{ "update_scene", "a complété une fiche de scène" }, { "add_scene", "a ajouté une scène" }, { "move_scene", "a déplacé une scène" }, { "delete_scene", "a supprimé une scène" },
		{ "add_chapter", "a ajouté un chapitre" }, { "rename_chapter", "a renommé un chapitre" }, { "set_person", "a complété un personnage" }, { "set_place", "a complété un lieu" },
		{ "add_remark", "a laissé une remarque" }, { "remove_remark", "a retiré une remarque" }, { "ask_question", "a posé une question" }, { "get_interviews", "a relu les entretiens" } };
	Str n = t.substr (1, t.find (' ') == Str::npos ? Str::npos : t.find (' ') - 1);
	for (auto &x : N) if (n == x.k) return Str (TR (x.v)) + (t[0] == '!' ? " : " + Str (TR ("refusé, il recommence")) : Str ());
	return n;
}
static int draw_msg (const copilot::Msg &m, int y, int w, bool measure)	// -> sa hauteur
{
	int cw = w - 32;
	if (m.role == copilot::USER)
	{
		int bw = cw - 28, h = (int) ui_text_wrap ((long) m.text.c_str (), 0, 0, bw - 20, 0, F_UI (), 13, 1) + 16 + (int) m.refs.size () * 18;
		if (measure) return h;
		unsigned c = ui_mix (jet (TJ_FACE), jet (TJ_ACCENT), 36);
		ui_rbox (16 + 28, y, bw, h, 9, c, c);
		int ty = y + 8;
		for (const Str &r : m.refs) { ui_text_fit ((long) r.c_str (), 54, ty + 12, accent (), 12, serif (PS_ITALIC), bw - 20); ty += 18; }
		ui_text_wrap ((long) m.text.c_str (), 54, ty, bw - 20, jet (TJ_TEXT1), F_UI (), 13, 0);
		return h;
	}
	if (m.role == copilot::TOOL)
	{
		if (m.text == "+ask_question") return 0;	// (la question se voit)
		if (!measure) { Str t = tool_words (m.text); ui_vp_disc (22 * 16, (y + 8) * 16, 40, jet (m.text[0] == '!' ? TJ_WARNING : TJ_SUCCESS)); ui_text_fit ((long) t.c_str (), 32, y + 12, jet (TJ_TEXT2), 12, F_UI (), cw - 16); }
		return 16;
	}
	Str t = plain (m.text);
	bool err = m.role == copilot::ERROR;
	int pad = err ? 8 : 0, size = m.role == copilot::INFO ? 12 : 14, tw = cw - pad * 2;
	int h = (int) ui_text_wrap ((long) t.c_str (), 0, 0, tw, 0, F_UI (), size, 1) + pad * 2;
	if (measure) return h;
	if (err) { unsigned c = ui_mix (jet (TJ_FACE), jet (TJ_DANGER), 40); ui_rbox (16, y, cw, h, 8, c, c); }
	ui_text_wrap ((long) t.c_str (), 16 + pad, y + pad, tw, jet (m.role == copilot::INFO ? TJ_TEXT2 : TJ_TEXT1), F_UI (), size, 0);
	return h;
}
static void ask_with (const Str &text) { ui_w_set_text (w_ask, (long) text.c_str ()); copilot_focus (); }
static void copilot_paint (int w, int)
{
	int top = 48, bottom = ask_top () - 6;
	ui_fill (0, top - 1, w, 1, jet (TJ_LINE));
	const int band = asking_band (top, w, true, s_hots);
	top += band;
	std::vector<int> hs;
	int all = 12;
	for (const copilot::Msg &m : g.talk.msgs) { hs.push_back (draw_msg (m, 0, w, true)); if (hs.back ()) all += hs.back () + 10; }
	if (!g.talk.msgs.empty ()) all += asking_rows (0, w, true, s_hots);
	if (g.talk.busy) all += 22;
	s_talkH = all; s_viewH = bottom - top;
	s_up = std::max (0, std::min (s_up, all - s_viewH));
	ui_clip (0, top, w, s_viewH);
	if (g.talk.msgs.empty ())
	{
		int y = top + 16;
		y += (int) ui_text_wrap ((long) TR ("Le copilote a votre manuscrit sous les yeux. Sélectionnez un passage et référencez-le (Ctrl+L), puis demandez : une correction, une reprise, un avis."), 16, y, w - 32, jet (TJ_TEXT1), F_UI (), 14, 0) + 10;
		y += (int) ui_text_wrap ((long) TR ("Il ne change le texte que si vous le lui demandez, et Ctrl+Z annule tout ce qu'un message a fait."), 16, y, w - 32, jet (TJ_TEXT2), F_UI (), 13, 0) + 18;
		y += asking_start (y, w, s_x, s_y, s_hots);
		static const char *const S[][2] = {
			{ "Relire cette scène", "Relis cette scène comme un premier lecteur. Laisse des remarques sur les passages qui accrochent, sans changer le texte, puis dis-moi l'essentiel." },
			{ "Chercher les incohérences", "Cherche les incohérences du roman : noms, âges, dates, lieux, détails physiques. Cite les deux passages." },
			{ "Proposer une suite", "Propose trois directions pour la suite de cette scène, en deux phrases chacune, sans écrire dans le texte." },
			{ "Résumer les scènes sans résumé", "Écris le résumé des scènes qui n'en ont pas, en une ou deux phrases chacune." } };
		for (auto &s : S)
		{
			bool hot = s_hots.hover (16, y, w - 32, 32);
			ui_rbox (16, y, w - 32, 32, 8, jet (TJ_LINE), jet (TJ_LINE));
			unsigned c = hot ? jet (TJ_HOVER) : jet (TJ_SURFACE);
			ui_rbox (17, y + 1, w - 34, 30, 7, c, c);
			ui_text_fit ((long) TR (s[0]), 28, y + 21, jet (TJ_TEXT1), 13, F_UI (), w - 56);
			const char *q = s[1];
			s_hots.add (16, y, w - 32, 32, [q] { ask_with (TR (q)); });
			y += 38;
		}
	}
	else
	{
		int y = top + 12 + std::min (0, s_viewH - all) + s_up;
		for (size_t i = 0; i < hs.size (); i++) { if (y + hs[i] >= top && y < bottom) draw_msg (g.talk.msgs[i], y, w, false); if (hs[i]) y += hs[i] + 10; }
		asking_rows (y, w, false, s_hots);
		if (g.talk.busy)
			for (int i = 0; i < 3; i++) { int k = (int) (now_s () * 3) % 3; ui_vp_disc ((22 + i * 12) * 16, (y + 8) * 16, 52, jet (i == k ? TJ_ACCENT : TJ_LINE_STRONG)); }
	}
	ui_clip (0, 0, 0, 0);
	if (band) asking_band (top - band, w, false, s_hots);
	ui_fill (0, bottom, w, 1, jet (TJ_LINE));
	int x = 12, y = ask_top () + 2;
	for (size_t i = 0; i < g.refs.size (); i++)
	{
		Str l = ref_label (g.novel, g.refs[i]);
		int cw = std::min (w - 24, (int) ui_text_width ((long) l.c_str (), 12, F_UI ()) + 36), k = (int) i;
		if (x + cw > w - 12 && x > 12) { x = 12; y += 26; }
		if (y > s_h - 128 - 22) break;
		unsigned c = ui_mix (jet (TJ_FACE), jet (TJ_ACCENT), s_hots.hover (x, y, cw, 22) ? 64 : 36);
		ui_rbox (x, y, cw, 22, 6, c, c);
		ui_text_fit ((long) l.c_str (), x + 8, y + 15, accent (), 12, F_UI (), cw - 30);
		s_hots.add (x, y, cw - 20, 22, [k] { if (k >= (int) g.refs.size ()) return; Ref r = g.refs[k]; size_t a = 0, n = 0; if (r.kind == RF_PASSAGE) { if (ref_place (g.novel, r, &a, &n)) open_scene (r.scene, a, n); } else if (r.kind == RF_SCENE) open_scene (r.scene); });
		int qx = x + cw - 12, qy = y + 11;
		ui_vp_line ((qx - 3) * 16, (qy - 3) * 16, (qx + 3) * 16, (qy + 3) * 16, 22, accent ());
		ui_vp_line ((qx - 3) * 16, (qy + 3) * 16, (qx + 3) * 16, (qy - 3) * 16, 22, accent ());
		s_hots.add (x + cw - 20, y, 20, 22, [k] { if (k < (int) g.refs.size ()) g.refs.erase (g.refs.begin () + k); layout_all (); });
		x += cw + 6;
	}
}
void copilot_focus () { if (g.side != SD_COPILOT || g.focus) { g.side = SD_COPILOT; g.focus = false; layout_all (); } ui_w_focus (w_ask); }
void add_ref (const Ref &r, bool ask)
{
	bool there = false;
	for (const Ref &x : g.refs) if (x.kind == r.kind && x.scene == r.scene && x.text == r.text && (r.kind != RF_PASSAGE || x.at == r.at)) there = true;
	if (!there && g.refs.size () < 12) g.refs.push_back (r);
	g.side = SD_COPILOT;
	g.focus = false;
	layout_all ();
	if (ask) ui_w_focus (w_ask);
}
void ref_selection ()
{
	Ref r;
	r.scene = g.scene;
	size_t a = g.page.from (), b = g.page.to ();
	while (a < b && (g.page.text[a] == ' ' || g.page.text[a] == '\n')) a++;
	while (b > a && (g.page.text[b - 1] == ' ' || g.page.text[b - 1] == '\n')) b--;
	if (a == b) r.kind = RF_SCENE;
	else { g.page.go (a, false); g.page.go (b, true); r.at = g.page.md_at (a); r.text = g.page.selection_md (); }
	g.page.go (g.page.caret, false);
	add_ref (r);
}
void talk_send (const Str &shown, const Str &prompt, const std::vector<Str> &tags)
{
	save_now ();
	g.touched.clear ();
	s_up = 0;
	s_hots.mx = s_hots.my = -1;				// (ce qui viendra sous la souris n'est pas ce qu'on vient de cliquer)
	g.talk.send (shown, prompt, tags);
	layout_all ();
}
void new_talk () { asking_pause (); g.talk.reset (); s_up = 0; side_dirty (); }
void side_menu () { copilot_focus (); asking_menu (s_x + 16, s_y + 56); }
static void send ()
{
	if (g.talk.busy) { g.talk.interrupt (); return; }
	Str t = trim ((const char *) ui_w_get_text (w_ask));
	if (t.empty ()) return;
	std::vector<Str> tags;
	for (const Ref &r : g.refs) tags.push_back (ref_label (g.novel, r));
	Str p = asking_prompt (t, build_prompt (g.novel, g.refs, t, g.scene, g.page.selection_md ()));
	ui_w_set_text (w_ask, (long) "");
	g.refs.clear ();
	talk_send (t, p, tags);
	if (!g.talk.busy) ui_w_set_text (w_ask, (long) t.c_str ());	// (pas parti : le message revient)
}
bool side_key ()
{
	if (ui_w_get_focus () != w_ask || g.side != SD_COPILOT) return false;
	int code = (int) ui_ev_field (&ui, EV_CODE), mods = (int) ui_ev_field (&ui, EV_MODS);
	if (code == KEY_ENTER && !(mods & (UI_MOD_SHIFT | UI_MOD_CTRL | UI_MOD_ALT))) { if (!g.talk.busy) send (); return true; }
	if (code == 0x1D && (mods & UI_MOD_CTRL) && !*(const char *) ui_w_get_text (w_ask)) { later (undo); return true; }	// (Ctrl+Z, rien d'ecrit : le roman)
	if (code == KEY_ESC) { if (g.talk.busy) g.talk.interrupt (); else page_focus (); page_dirty (); return true; }
	return false;
}
void side_tick ()
{
	g.talk.tick ();
	bool busy = g.talk.busy;
	if (busy != s_busy)
	{
		s_busy = busy;
		ui_w_set_text (w_send, (long) TR (busy ? "Arrêter" : "Envoyer"));
		if (!busy) asking_turn_end ();
		if (!busy && g.tools.edits)
			g.talk.msgs.push_back ({ copilot::INFO, fmt (TR (g.tools.edits > 1 ? "%d changements. Ctrl+Z les annule d'un coup." : "%d changement. Ctrl+Z l'annule."), g.tools.edits), {} });
		side_dirty ();
	}
	if (g.talk.rev != s_rev || (busy && now_s () - s_anim > 0.33)) { s_rev = g.talk.rev; s_anim = now_s (); side_dirty (); }
}
static Str screen_words ()
{
	const Scene *s = scene_at (g.novel, g.scene);
	Str o = fmt ("scene ouverte : %d", g.scene) + (s ? " (" + s->title + ")" : "");
	o += g.page.selected () ? " ; texte selectionne : " + g.page.selection_md () : Str (" ; rien de selectionne");
	return o;
}

// ---- le volet ------------------------------------------------------------------------------------------------------------------------------
static void side_paint (long, long w, long h)
{
	s_hots.v.clear ();
	ui_fill (0, 0, w, h, jet (TJ_FACE));
	if (g.side == SD_COPILOT) copilot_paint ((int) w, (int) h); else scene_paint ((int) w, (int) h);
	ui_fill (0, 0, 1, h, jet (TJ_LINE));
}
static long side_mouse (long v, long k, long x, long y, long i) { return s_hots.mouse (v, k, x, y, i); }
static long side_wheel (long, long n) { if (g.side == SD_COPILOT) { s_up += (int) n * 54; side_dirty (); } return 0; }

void side_place (int x, int y, int w, int h)
{
	s_x = x; s_y = y; s_w = w; s_h = h;
	view_place (g_sideView, x, y, w, h);
	bool on = g.screen == SC_WRITE && !g.focus, sc = on && g.side == SD_SCENE, co = on && g.side == SD_COPILOT;
	for (long c : { w_title, w_sum, w_people, w_place, w_when, w_note, w_state }) ui_w_show (c, sc);
	for (long c : { w_model, w_newTalk, w_ask, w_send, w_addScene }) ui_w_show (c, co);
	int iw = w - 32, half = (iw - 8) / 2;
	ui_w_move (w_title, x + 16, y + 30, iw, 30);
	ui_w_move (w_sum, x + 16, y + 84, iw, 76);
	ui_w_move (w_people, x + 16, y + 184, iw, 30);
	ui_w_move (w_place, x + 16, y + 238, half, 30);
	ui_w_move (w_when, x + 16 + half + 8, y + 238, half, 30);
	ui_w_move (w_note, x + 16, y + 292, iw, 76);
	ui_w_move (w_state, x + 16, y + 392, iw, 30);
	ui_w_move (w_model, x + 12, y + 9, 120, 30);
	ui_w_move (w_newTalk, x + w - 12 - 110, y + 9, 110, 30);
	ui_w_move (w_ask, x + 12, y + h - 122, w - 24, 72);
	ui_w_move (w_addScene, x + 12, y + h - 42, 130, 30);
	ui_w_move (w_send, x + w - 12 - 100, y + h - 42, 100, 30);
}
bool side_event (long w, long code)
{
	if (code == UN_CHANGE)
		for (long c : { w_title, w_sum, w_people, w_place, w_when, w_note, w_state }) if (w == c) { apply (w); return true; }
	if (w == w_send && code == UN_ACTIVATE) { send (); return true; }
	if (w == w_newTalk && code == UN_ACTIVATE) { new_talk (); redraw_all (); return true; }
	if (w == w_addScene && code == UN_ACTIVATE) { Ref r; r.kind = RF_SCENE; r.scene = g.scene; add_ref (r); return true; }
	if (w == w_model && code == UN_CHANGE)
	{
		int k = (int) ui_w_get_value (w_model);
		if (k >= 0 && k < 4 && g.talk.model != MODELS[k]) { g.talk.model = MODELS[k]; new_talk (); redraw_all (); }
		return true;
	}
	return false;
}
void side_init ()
{
	g_sideView = ui_view (0, 0, 10, 10, 0);
	ui_view_on (g_sideView, (long) side_paint, (long) side_mouse, 0, (long) side_wheel);
	w_title = ui_textbox (0, 0, 10, 30, 0); ui_textbox_hint (w_title, (long) TR ("Scène sans titre"));
	w_sum = ui_textarea (0, 0, 10, 10, UTA_VSCROLL | UTA_FORMTAB);
	w_people = ui_textbox (0, 0, 10, 30, 0); ui_textbox_hint (w_people, (long) TR ("Séparés par des virgules"));
	w_place = ui_textbox (0, 0, 10, 30, 0);
	w_when = ui_textbox (0, 0, 10, 30, 0);
	w_note = ui_textarea (0, 0, 10, 10, UTA_VSCROLL | UTA_FORMTAB);
	w_state = ui_segmented (0, 0, 10, 30, (long) TR ("À écrire|Brouillon|Relue"));
	w_model = ui_dropdown (0, 0, 10, 30, (long) "Sonnet|Opus|Haiku|Fable");
	ui_w_set_value (w_model, 0);
	ui_w_tip (w_model, (long) TR ("Le modèle de Claude ; en changer commence une nouvelle conversation"));
	w_newTalk = ui_pushbutton (0, 0, 10, 30, (long) TR ("Nouvelle"), 0);
	ui_w_tip (w_newTalk, (long) TR ("Une nouvelle conversation"));
	w_ask = ui_textarea (0, 0, 10, 10, UTA_VSCROLL);
	w_addScene = ui_pushbutton (0, 0, 10, 30, (long) TR ("+ Cette scène"), 0);
	ui_w_tip (w_addScene, (long) TR ("Joindre toute la scène au message"));
	w_send = ui_pushbutton (0, 0, 10, 30, (long) TR ("Envoyer"), UB_DEFAULT);
	for (long c : { w_title, w_sum, w_people, w_place, w_when, w_note, w_state, w_model, w_newTalk, w_ask, w_addScene, w_send }) ui_w_set_parent (c, g_sideView);
	g.tools.novel = &g.novel;
	g.tools.before = [] { mark (); };
	g.tools.changed = [] { refresh (); };
	g.tools.asked = asking_asked;
	g.tools.selection = screen_words;
	g.tools.translate = [] (const char *s) { return TR (s); };
	g.tools.show = [] (int id, size_t at, size_t len)
	{
		const Scene *s = scene_at (g.novel, id);
		if (!s) return;
		if (len) { Ref r; r.scene = id; r.at = at; r.text = s->text->substr (at, len); g.touched.push_back (r); }
		// on montre l'endroit, sauf a quelqu'un qui est en train d'ecrire
		if (ui_w_get_focus () != g_pageView) open_scene (id, at);
	};
}
