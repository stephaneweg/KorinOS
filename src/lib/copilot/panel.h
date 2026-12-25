//
// panel.h -- le volet du copilote, pour toute app UIKit : la conversation (claude.h), les reponses a cliquer quand Claude pose
// une question, ce qu'on joint au message (des choses de l'app, des images, des PDF), le modele, nouvelle conversation.
//
// L'app donne un PanelHost (ses textes, ce qu'elle joint, ce qui part avec chaque message) et appelle place (), key (),
// event () et tick (). Sorti du copilote de Manuscrit (src/apps/manuscript/side.cpp), qui garde le sien : il a l'entretien.
//
#ifndef _copilot_panel_h
#define _copilot_panel_h

#include "claude.h"
#include <functional>
#include <uikit.h>

namespace copilot {

struct Starter { const char *label, *text; };			// un bouton du volet vide : ce qu'il ecrit dans le message

struct PanelHost
{
	virtual ~PanelHost () {}
	virtual const char *intro (int line) = 0;		// 0, 1 : les deux phrases du volet vide (deja traduites)
	virtual const std::vector<Starter> &starters () = 0;	// (traduits par le volet)
	virtual const char *add_label () = 0;			// le bouton qui joint ce qui est choisi dans l'app
	virtual const char *add_tip () = 0;
	virtual void add () = 0;
	virtual std::vector<std::string> refs () = 0;		// ce que l'app a joint : les etiquettes
	virtual void ref_drop (int i) = 0;
	virtual void ref_show (int i) = 0;
	virtual std::string prompt (const std::string &text) = 0;	// le message qui part vraiment ; ce qui etait joint est consomme
	virtual std::string words (const std::string &tool) = 0;	// ce qu'un outil a fait, en mots
	virtual std::string changed () = 0;			// a la fin d'un message : « 3 changements... », "" si rien
	virtual bool shortcut (int id) = 0;			// un raccourci du menu, le message etant vide (annuler...) ; faux : pas pour l'app
	virtual void leave () = 0;				// Echap : le clavier revient a l'app
};

class Panel
{
public:
	Session &talk;
	Panel (Session &s, PanelHost &h) : talk (s), m_host (h) {}
	void init (ui_vars *ui);				// apres la fenetre
	void place (int x, int y, int w, int h, bool on);
	bool key ();						// une touche, avant UIKit -> prise
	bool event (long w, long code);				// un controle -> a lui
	void tick ();						// a chaque tour de boucle, HORS d'un evenement
	void focus ();						// le curseur dans le message
	bool idle ();						// rien d'ecrit ni de joint
	void asked (const std::string &q, const std::vector<std::string> &choices);
	void reset ();						// une nouvelle conversation
	void dirty () { if (m_view) ui_view_dirty (m_view); }
	void write (const std::string &t);			// remplit le message
	bool attach (const std::string &path);			// une image, un PDF
private:
	struct Hot { int x, y, w, h; std::function<void ()> run; };
	PanelHost &m_host;
	ui_vars *m_ui = 0;
	long m_view = 0, m_model = 0, m_new = 0, m_ask = 0, m_add = 0, m_file = 0, m_send = 0;
	int m_x = 0, m_y = 0, m_w = 10, m_h = 10, m_up = 0, m_mx = -1, m_my = -1, m_over = -1, m_viewH = 0;
	bool m_on = false, m_busy = false;
	unsigned m_rev = 0;
	double m_anim = 0;
	std::vector<Hot> m_hots;
	std::vector<std::function<void ()> > m_later;
	std::vector<std::string> m_choices;
	std::vector<File> m_files;

	static long s_paint (long v, long w, long h);
	static long s_mouse (long v, long k, long x, long y, long i);
	static long s_wheel (long v, long n);
	void paint (int w, int h);
	int message (const Msg &m, int y, int w, bool measure);
	int row (const std::string &t, int y, int w, bool measure, std::function<void ()> f);
	std::vector<std::string> chips ();
	int chips_h ();
	int ask_top () { int c = chips_h (); return m_h - 128 - (c ? c + 4 : 0); }
	bool hover (int x, int y, int w, int h) const { return m_mx >= x && m_mx < x + w && m_my >= y && m_my < y + h; }
	void send (const std::string &text);
	void send_or_stop ();
	void pick_file ();
};

} // namespace copilot

#endif
