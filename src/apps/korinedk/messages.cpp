//
// messages.cpp -- la page Messages : les amis à gauche, une conversation par onglet à droite.
//
#include "ui.h"
#include <time.h>
using namespace edk;

struct Messages : Page
{
	long title = 0, addb = 0, tabs = 0, log = 0, line = 0, send = 0;
	List list;
	std::vector<Friend> rows;
	std::vector<ChatRow> chats;
	std::vector<std::pair<u64, std::string>> tabsShown;
	u64 cur = 0;
	std::string shownText;

	void build () override
	{
		title = add (ui_label (0, 0, 10, 24, (long) TR ("Amis"), ULB_BOLD));
		addb = add (ui_pushbutton (0, 0, 10, 28, (long) TR ("Ajouter…"), 0));
		list.create ({ { "Nom", 150 }, { "Vu", 84 } }, UL_NOSORT);
		add (list.w);
		list.id = [this] (int r) { u64 v; memcpy (&v, &rows[(size_t) r].hash[0], 8); return v | 1; };
		list.text = [this] (int r, int c) -> std::string {
			const Friend &f = rows[(size_t) r];
			return c ? f.online ? TR ("en ligne") : whenOf (f.seen) : (f.slot ? "★ " : "") + (f.name.empty () ? ipText (f.ip) : f.name);
		};
		tabs = add (ui_tabstrip (0, 0, 10, 30, UTS_CLOSE));
		log = add (ui_textarea (0, 0, 10, 10, UTF_READONLY | UTA_VSCROLL));
		line = add (ui_textbox (0, 0, 10, 30, 0));
		ui_textbox_hint (line, (long) TR ("Votre message"));
		send = add (ui_pushbutton (0, 0, 10, 30, (long) TR ("Envoyer"), UB_DEFAULT));
	}
	void layout () override
	{
		int lw = 256, rx = x + lw + 12, rw = w - lw - 12;
		ui_w_move (title, x, y + 4, 120, 22);
		ui_w_move (addb, x + lw - 100, y, 100, 28);
		ui_w_move (list.w, x, y + 36, lw, h - 36);
		ui_w_move (tabs, rx, y, rw, 30);
		ui_w_move (log, rx, y + 36, rw, h - 36 - 38);
		ui_w_move (line, rx, y + h - 30, rw - 110, 30);
		ui_w_move (send, x + w - 100, y + h - 30, 100, 30);
	}
	void refresh () override
	{
		if (g_engine.dir ().empty ()) return;
		rows = g_engine.friends ();
		list.update ((int) rows.size ());
		chats = g_engine.chats ();
		std::vector<std::pair<u64, std::string>> now;
		bool found = false;
		for (auto &c : chats) { now.push_back ({ c.peer, (c.unread && c.peer != cur ? "● " : "") + c.name }); found |= c.peer == cur; }
		if (!found) cur = chats.empty () ? 0 : chats.back ().peer;
		if (now != tabsShown)
		{
			tabsShown = now;
			ui_list_clear (tabs);
			int at = -1;
			for (size_t i = 0; i < now.size (); i++) { ui_tabstrip_add (tabs, (long) now[i].second.c_str (), 0); if (now[i].first == cur) at = (int) i; }
			ui_w_set_value (tabs, at);
			ui_w_draw (tabs);
		}
		std::string t;
		for (auto &c : chats)
			if (c.peer == cur)
			{
				if (c.unread && active) g_engine.readChat (cur);
				for (auto &l : c.lines) t += whenOf (l.time).substr (6) + "  " + (l.mine ? TR ("moi") : c.name) + " : " + clean (l.text) + "\n";
			}
		if (!cur) t = TR ("Aucune conversation. Pour en ouvrir une : un ami, ou le menu d'une source dans Transferts.");
		if (t != shownText) { shownText = t; ui_w_set_text (log, (long) t.c_str ()); ui_textarea_goto (log, (long) t.size ()); }
		ui_w_enable (send, cur != 0);
	}
	void open (u64 peer)
	{
		cur = peer;
		bool have = false;
		for (auto &c : g_engine.chats ()) have |= c.peer == peer;
		if (!have) g_engine.sendMessage (peer, "");	// (ouvre l'onglet, n'envoie rien)
		tabsShown.clear ();
		refresh ();
		ui_w_focus (line);
	}
	Friend *current () { int r = list.row (); return r < 0 ? nullptr : &rows[(size_t) r]; }
	void talk ()
	{
		Friend *f = current ();
		u64 p = f ? g_engine.friendPeer (f->hash) : 0;
		if (p) open (p); else say (TR ("L'adresse de cet ami n'est pas connue."));
	}
	void event (long wd, long code) override
	{
		if ((wd == send || wd == line) && code == UN_ACTIVATE)
		{
			std::string t = (const char *) ui_w_get_text (line);
			if (t.empty () || !cur) return;
			g_engine.sendMessage (cur, t);
			ui_w_set_text (line, (long) "");
			refresh ();
		}
		else if (wd == tabs)
		{
			long i = code == UN_CLOSE ? ui_tabstrip_closing (tabs) : ui_w_get_value (tabs);
			if (i < 0 || i >= (long) chats.size ()) return;
			if (code == UN_CLOSE) g_engine.closeChat (chats[(size_t) i].peer); else cur = chats[(size_t) i].peer;
			refresh ();
		}
		else if (wd == addb) addOne ();
		else if (wd == list.w && code == UN_ACTIVATE) talk ();
		else if (wd == list.w && code == UN_CONTEXT && current ())
		{
			Friend f = *current ();
			switch (popup ({ TR ("Envoyer un message"), TR ("Voir ses fichiers partagés"), f.slot ? TR ("Ne plus lui réserver de place") : TR ("Lui réserver une place d'envoi"), "-", TR ("Retirer") }))
			{
			case 0: talk (); break;
			case 1:
			{
				u64 p = g_engine.friendPeer (f.hash);
				if (p) { g_engine.askShared (p); say (TR ("Demande envoyée : sa liste arrivera dans Recherches.")); }
				else say (TR ("L'adresse de cet ami n'est pas connue."));
				break;
			}
			case 2: g_engine.friendSlot (f.hash, !f.slot); break;
			case 4: g_engine.removeFriend (f.hash); break;
			}
			refresh ();
		}
	}
	void addOne ()
	{
		long d = ui_dialog_begin (420, 240, (long) TR ("Ajouter un ami"));
		dialogTitle (TR ("Ajouter un ami"));
		static const char *const labels[4] = { "Nom", "Adresse IP", "Port TCP", "Empreinte (facultatif)" };
		long box[4];
		for (int i = 0; i < 4; i++)
		{
			ui_label (16, 50 + i * 34, 150, 20, (long) TR (labels[i]), 0);
			box[i] = ui_textbox (170, 44 + i * 34, 234, 30, 0);
		}
		ui_w_set_text (box[2], (long) "4662");
		long e = ui_dialog_button (d, 0, (long) TR ("Ajouter"), 1, UB_DEFAULT, 408);
		ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
		ui_dialog_cancel (d, 0);
		ui_w_focus (box[0]);
		long r = ui_dialog_run (d, 0, 0);
		std::string v[4];
		for (int i = 0; i < 4; i++) v[i] = (const char *) ui_w_get_text (box[i]);
		ui_dialog_end (d);
		if (r != 1) return;
		Friend f;
		f.name = v[0];
		f.port = (u16) atoi (v[2].c_str ());
		bool hash = fromHex (v[3], f.hash);
		if ((!ipParse (v[1], f.ip) || !f.port) && !hash) { say (TR ("Il faut une adresse et un port, ou une empreinte.")); return; }
		if (!hash) f.hash = md4Of (v[1].data (), v[1].size ());	// (en attendant la vraie, connue au premier contact)
		g_engine.addFriend (f);
		refresh ();
	}
};
static Messages *s_messages;
Page *makeMessages () { return s_messages = new Messages; }
void openChat (u64 peer) { showPage (P_MESSAGES); s_messages->open (peer); }
