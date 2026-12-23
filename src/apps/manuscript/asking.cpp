//
// asking.cpp -- l'entretien a l'ecran : ses sujets, les reponses a cliquer, le bilan (interview.h). Dessine dans le volet du
// copilote par side.cpp ; les messages partent par talk_send.
//
#include "ui.h"
#include <algorithm>

static Asked s_ask;						// la question a laquelle on peut repondre d'un clic
static bool s_recall;						// l'entretien vient d'etre repris : Claude n'a pas suivi le debut
static Interview *current () { return g.iv >= 0 && g.iv < (int) g.interviews.size () ? &g.interviews[g.iv] : 0; }
static int open_one () { for (int i = (int) g.interviews.size () - 1; i >= 0; i--) if (!g.interviews[i].done && g.interviews[i].answers ()) return i; return -1; }
static void say (int role, const Str &t) { g.talk.msgs.push_back ({ role, t, {} }); g.talk.rev++; }
static void keep ()
{
	Interview *i = current ();
	if (i && !save_interview (g.store.dir, *i)) say (copilot::ERROR, TR ("L'entretien n'a pas pu être enregistré dans le dossier du roman."));
}
static void leave () { g.tools.phase = IV_OFF; g.iv = -1; s_recall = false; s_ask = Asked (); }

// ---- ce qui part -----------------------------------------------------------------------------------------------------------------------
Str asking_prompt (const Str &answer, const Str &message)
{
	s_ask = Asked ();
	Interview *i = current ();
	if (!i || g.tools.phase == IV_OFF) return message;
	bool all = s_recall || !g.talk.alive ();
	Str m = message;
	if (g.tools.phase == IV_ASK)
	{
		Asked *w = i->waiting ();
		if (all && w && i->answers ()) m = "A ta derniere question (" + w->question + "), l'auteur repond :\n" + m;
		// (ce qu'on ajoute apres coup complete la derniere reponse)
		if (!answer.empty ()) { if (w) w->answer = answer; else if (!i->asked.empty ()) i->asked.back ().answer += "\n" + answer; keep (); }
	}
	g.talk.recalled = all;
	s_recall = false;
	return interview_prompt (g.tools.phase, *i, all, m);
}
static void push (const Str &shown, const Str &order) { if (!g.talk.busy) talk_send (shown, asking_prompt ("", order), {}); }
static void answer (const Str &t) { if (!g.talk.busy) talk_send (t, asking_prompt (t, t), {}); }

static void start (const Str &topic, const Ref *r, const Str &order)
{
	if (g.talk.busy) return;
	asking_pause ();
	Interview i;
	i.topic = topic;
	g.interviews.push_back (i);
	g.iv = (int) g.interviews.size () - 1;
	g.tools.phase = IV_ASK;
	std::vector<Ref> refs;
	std::vector<Str> tags;
	if (r) { refs.push_back (*r); tags.push_back (ref_label (g.novel, *r)); }
	copilot_focus ();
	talk_send (fmt (TR ("Interroge-moi : %s"), topic.c_str ()), asking_prompt ("", build_prompt (g.novel, refs, order + " Lis ce qu'il faut, puis pose ta premiere question.", g.scene, "")), tags);
}
static void resume (int k)
{
	if (g.talk.busy || k < 0) return;
	asking_pause ();
	g.iv = k;
	Interview &i = g.interviews[k];
	g.tools.phase = i.summary.empty () ? IV_ASK : IV_SUM;
	s_recall = true;
	g.talk.msgs.clear ();
	for (const Asked &a : i.asked) { say (copilot::AI, a.question); if (!a.answer.empty ()) say (copilot::USER, a.answer); }
	if (!i.summary.empty ()) say (copilot::AI, i.summary);
	if (Asked *w = i.waiting ()) s_ask = *w;
	copilot_focus ();
	if (g.tools.phase == IV_ASK && !i.waiting ()) push (TR ("Reprenons."), "Reprends l'entretien la ou il en etait : pose la question suivante.");
	layout_all ();
}
static void finish ()						// les questions sont finies : le bilan
{
	Interview *i = current ();
	if (!i || g.talk.busy) return;
	if (!i->answers ()) { remove_interview (g.store.dir, *i); g.interviews.erase (g.interviews.begin () + g.iv); leave (); redraw_all (); return; }
	if (i->waiting ()) i->asked.pop_back ();
	i->summary.clear ();
	keep ();
	g.tools.phase = IV_SUM;
	push (TR ("Terminer : fais le bilan."), "L'auteur a fini de repondre. Fais le bilan, et dis ce que tu rangerais et ou ; n'ecris encore rien dans le roman.");
}
static void more ()
{
	Interview *i = current ();
	if (!i || g.talk.busy) return;
	g.tools.phase = IV_ASK;
	push (TR ("Continuons l'entretien."), "L'auteur veut continuer : creuse ce qui reste ouvert. Pose la question suivante.");
	i->summary.clear ();
	keep ();
}
static void next () { push (TR ("Question suivante."), "Pose la question suivante."); }
static void store ()
{
	if (g.talk.busy || !current ()) return;
	g.tools.phase = IV_STORE;
	push (TR ("D'accord, range tout ça dans le roman."), "L'auteur est d'accord avec ton bilan : range-le maintenant dans les fiches, les resumes et les notes, comme annonce. Puis dis en deux phrases ce que tu as range.");
}
static void close_it () { Interview *i = current (); if (!i || g.talk.busy) return; i->done = true; keep (); leave (); say (copilot::INFO, TR ("L'entretien est gardé dans le dossier du roman ; le copilote peut le relire.")); redraw_all (); }

// ---- ce qui revient ---------------------------------------------------------------------------------------------------------------------
void asking_asked (const Str &q, const std::vector<Str> &choices)
{
	s_ask = { q, choices, "" };
	say (copilot::AI, q);
	Interview *i = current ();
	if (!i || g.tools.phase != IV_ASK) return;
	if (i->waiting ()) i->asked.back () = s_ask; else i->asked.push_back (s_ask);
	keep ();
}
void asking_turn_end ()						// Claude a fini de parler
{
	Interview *i = current ();
	if (!i || g.tools.phase == IV_OFF || g.talk.msgs.empty ()) return;
	Str t;
	bool failed = false;
	for (size_t k = g.talk.msgs.size (); k-- && g.talk.msgs[k].role != copilot::USER; )
	{
		const copilot::Msg &m = g.talk.msgs[k];
		if (m.role == copilot::AI) t = m.text + (t.empty () ? "" : "\n\n") + t;
		if (m.role == copilot::ERROR || m.role == copilot::INFO) failed = true;
	}
	if (g.tools.phase == IV_ASK) { if (!failed && s_ask.question.empty () && t.find ('?') != Str::npos) { s_ask = { t, {}, "" }; i->asked.push_back (s_ask); keep (); } }	// (une question posee sans l'outil)
	else if (g.tools.phase == IV_SUM) { if (!failed && !t.empty ()) { i->summary = t; keep (); } }
	else if (failed) g.tools.phase = IV_SUM;
	else { i->done = true; keep (); leave (); }
}
void asking_pause ()						// la conversation s'en va ; l'entretien, lui, reste a reprendre
{
	Interview *i = current ();
	if (i && !i->answers ()) { remove_interview (g.store.dir, *i); g.interviews.erase (g.interviews.begin () + g.iv); }
	leave ();
}
void asking_open () { leave (); g.interviews = load_interviews (g.store.dir); g.tools.interviews = &g.interviews; }

// ---- l'ecran ------------------------------------------------------------------------------------------------------------------------------
void asking_menu (int x, int y)
{
	if (g.talk.busy) return;
	std::vector<Str> items;
	std::vector<std::function<void ()> > run;
	auto item = [&] (const Str &t, std::function<void ()> f) { items.push_back (t); run.push_back (f); };
	int k = open_one ();
	if (k >= 0 && k != g.iv) { item (fmt (TR ("Reprendre : %s"), g.interviews[k].topic.c_str ()), [k] { resume (k); }); item ("-", nullptr); }
	item (TR ("L'intrigue"), [] { start (TR ("L'intrigue"), 0, "Interroge-moi sur l'intrigue : ce que veut chacun, ce qui s'y oppose, les causes, les enjeux, les trous."); });
	item (TR ("L'univers"), [] { start (TR ("L'univers"), 0, "Interroge-moi sur l'univers du roman : ses regles, ses lieux, son epoque, ce que le lecteur doit en sentir."); });
	item (TR ("La scène ouverte"), [] { Ref r; r.kind = RF_SCENE; r.scene = g.scene; const Scene *s = scene_at (g.novel, g.scene); start (s && !s->title.empty () ? s->title : Str (TR ("La scène ouverte")), &r, "Interroge-moi sur cette scene : a quoi elle sert, ce qui y change, ce que chacun y cache."); });
	item ("-", nullptr);
	for (size_t i = 0; i < g.novel.people.size () && i < 8; i++)
	{
		Str n = g.novel.people[i].name;
		item (n, [n] { Ref r; r.kind = RF_PERSON; r.text = n; start (n, &r, "Interroge-moi sur ce personnage : ce qu'il veut, ce qu'il craint, ce qu'il cache, d'ou il vient, ce qui le change."); });
	}
	item (TR ("Un nouveau personnage"), [] { start (TR ("Un nouveau personnage"), 0, "Interroge-moi pour creer un personnage qui manque au roman."); });
	item ("-", nullptr);
	item (TR ("Un autre sujet..."), [] { Str t; if (ask (TR ("Entretien"), TR ("Sur quoi voulez-vous être interrogé ?"), t) && !trim (t).empty ()) { t = trim (t); start (t, 0, "Interroge-moi sur le sujet dit plus haut."); } });
	int r = popup (g_sideView, x, y, items);
	if (r >= 0 && r < (int) run.size () && run[r]) run[r] ();
}
static int row (const Str &t, int y, int w, bool strong, bool measure, Hots &H, std::function<void ()> f)	// une reponse a cliquer -> sa hauteur
{
	int h = (int) ui_text_wrap ((long) t.c_str (), 0, 0, w - 56, 0, F_UI (), 13, 1) + 14;
	if (measure) return h;
	bool hot = H.hover (16, y, w - 32, h);
	unsigned e = strong || hot ? accent () : jet (TJ_LINE_STRONG), c = ui_mix (jet (TJ_FACE), jet (TJ_ACCENT), hot ? 44 : strong ? 24 : 0);
	ui_rbox (16, y, w - 32, h, 8, e, e);
	ui_rbox (17, y + 1, w - 34, h - 2, 7, c, c);
	ui_text_wrap ((long) t.c_str (), 28, y + 7, w - 56, jet (TJ_TEXT1), F_UI (), 13, 0);
	H.add (16, y, w - 32, h, f);
	return h;
}
int asking_rows (int y, int w, bool measure, Hots &H)		// sous la conversation -> leur hauteur
{
	int at = y;
	if (g.talk.busy) return 0;
	const Interview *i = current ();
	int phase = i ? g.tools.phase : IV_OFF;
	auto add = [&] (const Str &t, bool strong, std::function<void ()> f) { at += row (t, at, w, strong, measure, H, f) + 6; };
	if (phase == IV_SUM)
	{
		if (i->summary.empty ()) add (TR ("Faire le bilan"), true, finish);
		else add (TR ("Ranger dans le roman (fiches, résumés, notes)"), true, store);
		add (TR ("Continuer l'entretien"), false, more);
		if (!i->summary.empty ()) add (TR ("Garder l'entretien sans rien ranger"), false, close_it);
		return at - y;
	}
	for (const Str &c : s_ask.choices) { Str t = c; add (t, false, [t] { answer (t); }); }
	if (phase == IV_ASK)
	{
		bool q = !s_ask.question.empty ();
		const char *t = TR (q ? "Passer cette question" : "Question suivante");
		int bw = (int) ui_text_width ((long) t, 13, F_UI ()) + 24;
		if (!measure)
		{
			pill (16, at, bw, 28, t, false, H.hover (16, at, bw, 28));
			H.add (16, at, bw, 28, [q] { if (q) answer (TR ("Je passe cette question.")); else next (); });
		}
		at += 34;
	}
	return at - y;
}
int asking_band (int y, int w, bool measure, Hots &H)		// en haut de la conversation : le sujet, et de quoi finir
{
	const Interview *i = current ();
	if (!i || g.tools.phase == IV_OFF) return 0;
	if (measure) return 36;
	unsigned c = ui_mix (jet (TJ_FACE), jet (TJ_ACCENT), 24);
	ui_fill (0, y, w, 36, c);
	int n = i->answers (), right = w - 12;
	if (g.tools.phase == IV_ASK && !g.talk.busy)
	{
		const char *t = TR ("Terminer");
		int bw = (int) ui_text_width ((long) t, 13, F_UI ()) + 24;
		right -= bw;
		pill (right, y + 5, bw, 26, t, true, H.hover (right, y + 5, bw, 26));
		H.add (right, y + 5, bw, 26, finish);
		right -= 10;
	}
	Str k = fmt (TR (n > 1 ? "%d réponses" : "%d réponse"), n);
	int kw = (int) ui_text_width ((long) k.c_str (), 12, F_UI ());
	ui_text ((long) k.c_str (), right - kw, y + 23, jet (TJ_TEXT2), 12, F_UI (), 0);
	ui_text_fit ((long) i->topic.c_str (), 16, y + 23, jet (TJ_TEXT1), 13, F_BOLD (), right - kw - 28);
	return 36;
}
int asking_start (int y, int w, int wx, int wy, Hots &H)	// dans le volet vide : commencer, reprendre -> hauteur
{
	int at = y, k = open_one ();
	if (k >= 0) at += row (fmt (TR ("Reprendre l'entretien : %s"), g.interviews[k].topic.c_str ()), at, w, true, false, H, [k] { resume (k); }) + 6;
	int my = wy + at + 34, mx = wx + 16;
	at += row (TR ("Être interrogé sur mon roman..."), at, w, k < 0, false, H, [mx, my] { asking_menu (mx, my); }) + 6;
	return at - y;
}
