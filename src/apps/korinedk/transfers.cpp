//
// transfers.cpp -- la page Transferts : les téléchargements (barre de parties, catégories, priorités) en haut ; en bas, les
// sources du fichier choisi, les envois, la file d'attente, ou les détails du fichier.
//
#include "ui.h"
using namespace edk;

static const char *stateText (const FileRow &f)
{
	switch (f.state)
	{
	case FS_RUNNING: return TR ("Téléchargement");
	case FS_PAUSED: return TR ("En pause");
	case FS_STOPPED: return TR ("Arrêté");
	case FS_COMPLETING: return TR ("Finition");
	case FS_DONE: return TR ("Terminé");
	case FS_ERROR: return TR ("Erreur");
	}
	return f.sources ? TR ("En attente") : f.elsewhere ? TR ("Sources occupées") : TR ("Recherche de sources");
}
static std::string sourceState (const SourceRow &s)
{
	switch (s.state)
	{
	case DS_CONNECTING: return TR ("Connexion");
	case DS_ASKING: return TR ("Demande");
	case DS_HASHSET: return TR ("Empreintes");
	case DS_QUEUED: return s.rank > 0 ? fmt (TR ("En file : %d"), s.rank) : TR ("File pleine");
	case DS_LOADING: return TR ("Envoie");
	case DS_NONEEDED: return TR ("Rien d'utile");
	case DS_CALLBACK: return TR ("Rappel demandé");
	case DS_LOWID: return TR ("Low ID injoignable");
	case DS_UNREACHABLE: return TR ("Injoignable");
	}
	return TR ("Connu");
}

struct Transfers : Page
{
	List files, sources, ups;
	long cats = 0, clear = 0, split = 0, tabs = 0, link = 0, go = 0, details = 0;
	std::vector<FileRow> rows;
	std::vector<SourceRow> srcs;
	std::vector<UploadRow> upRows;
	int cat = -1, tab = 0, topH = 0;		// cat -1 : tous, 0 : sans catégorie, n
	std::string catText, detailText;

	FileRow *current ()
	{
		for (auto &f : rows) if (f.id == files.selected) return &f;
		return nullptr;
	}
	void build () override
	{
		cats = add (ui_tabstrip (0, 0, 10, 30, 0));
		clear = add (ui_pushbutton (0, 0, 10, 28, (long) TR ("Retirer les terminés"), UB_GHOST));
		files.create ({ { "Nom", 240 }, { "Taille", 74, true }, { "Reçu", 84, true }, { "Vitesse", 80, true }, { "Progression", 180 }, { "Sources", 84, true },
			{ "Priorité", 104 }, { "État", 150 }, { "Reste", 80, true }, { "Vu complet", 90 }, { "Dernière réception", 110 } });
		add (files.w);
		files.id = [this] (int r) { return (u64) rows[(size_t) r].id; };
		files.text = [this] (int r, int c) -> std::string {
			const FileRow &f = rows[(size_t) r];
			switch (c)
			{
			case 0: return f.name;
			case 1: return sizeOf ((double) f.size);
			case 2: return sizeOf ((double) f.done);
			case 3: return speedOf (f.speed);
			case 5: return f.state == FS_DONE ? "" : fmt ("%d/%d", f.usable, f.sources) + (f.elsewhere ? fmt ("+%d", f.elsewhere) : "") + (f.active ? fmt (" (%d)", f.active) : "");
			case 6: return prioName (f.prio, f.autoPrio);
			case 7: return stateText (f);
			case 8: return f.state == FS_DONE ? "" : f.speed > 1 ? timeOf ((double) (f.size - f.done) / f.speed) : "∞";
			case 9: return whenOf (f.lastComplete);
			case 10: return whenOf (f.lastRecv);
			}
			return "";
		};
		files.cell = [this] (int r, int c, int x, int y, int w, int h, bool sel) {
			const FileRow &f = rows[(size_t) r];
			if (c != 4) return false;
			partsBar (f, x + 4, y + 4, w - 54, h - 8);
			std::string t = percentOf (f.state == FS_DONE ? 1 : f.size ? (double) f.done / (double) f.size : 0);
			ui_text ((long) t.c_str (), x + w - 46, y + h / 2 + 4, jet (sel ? TJ_ACCENT_INK : TJ_TEXT1), 11, ui_font_get (UFN_SANS), 46);
			return true;
		};
		split = add (ui_splitter (0, 0, 10, 6, 100, 1000));
		tabs = add (ui_segmented (0, 0, 460, 28, (long) fmt ("%s|%s|%s|%s", TR ("Sources"), TR ("Envois"), TR ("File d'attente"), TR ("Détails")).c_str ()));
		sources.create ({ { "Client", 160 }, { "Logiciel", 130 }, { "Reçu", 84, true }, { "Vitesse", 80, true }, { "Parties", 170 }, { "État", 140 }, { "Origine", 110 }, { "Adresse", 150 }, { "Son nom du fichier", 240 } });
		add (sources.w);
		sources.id = [this] (int r) { return srcs[(size_t) r].id; };
		sources.text = [this] (int r, int c) -> std::string {
			const SourceRow &s = srcs[(size_t) r];
			switch (c)
			{
			case 0: return (s.friend_ ? "★ " : "") + (s.nick.empty () ? std::string ("?") : s.nick);
			case 1: return s.soft;
			case 2: return s.got ? sizeOf ((double) s.got) : "";
			case 3: return speedOf (s.speed);
			case 5: return sourceState (s);
			case 6: return s.origin;
			case 7: return s.ip + (s.lowId ? " (Low)" : "") + (s.obfuscated ? " ·" : "");
			case 8: return s.file;
			}
			return "";
		};
		sources.cell = [this] (int r, int c, int x, int y, int w, int h, bool sel) {
			const SourceRow &s = srcs[(size_t) r];
			if (c != 4) return false;
			if (s.partCount) haveBar (s.have, x + 4, y + 5, w - 60, h - 10, sel);
			std::string t = s.partCount ? fmt ("%d/%d", s.parts, s.partCount) : "";
			ui_text ((long) t.c_str (), x + w - 52, y + h / 2 + 4, jet (sel ? TJ_ACCENT_INK : TJ_TEXT2), 11, ui_font_get (UFN_SANS), 50);
			return true;
		};
		ups.create ({ { "Client", 160 }, { "Logiciel", 130 }, { "Fichier", 260 }, { "Vitesse", 80, true }, { "Envoyé", 80, true }, { "Attente", 90, true }, { "Durée ou rang", 100, true },
			{ "Crédit", 60, true }, { "Ses parties", 150 }, { "Adresse", 150 } });
		add (ups.w);
		ups.id = [this] (int r) { return upRows[(size_t) r].id; };
		ups.text = [this] (int r, int c) -> std::string {
			const UploadRow &u = upRows[(size_t) r];
			switch (c)
			{
			case 0: return (u.friend_ ? "★ " : "") + (u.nick.empty () ? std::string ("?") : u.nick);
			case 1: return u.soft;
			case 2: return u.file;
			case 3: return speedOf (u.speed);
			case 4: return u.sent ? sizeOf ((double) u.sent) : "";
			case 5: return timeOf ((double) u.wait / 1000);
			case 6: return tab == 2 ? std::to_string (u.rank) : timeOf ((double) u.since / 1000);
			case 7: return "× " + comma (u.ratio, 1);
			case 9: return u.ip + (u.lowId ? " (Low)" : "");
			}
			return "";
		};
		ups.cell = [this] (int r, int c, int x, int y, int w, int h, bool sel) {
			const UploadRow &u = upRows[(size_t) r];
			if (c != 8) return false;
			if (!u.have.empty ()) haveBar (u.have, x + 4, y + 5, w - 8, h - 10, sel);
			return true;
		};
		details = add (ui_textarea (0, 0, 10, 10, UTF_READONLY | UTA_VSCROLL));
		link = add (ui_textbox (0, 0, 10, 30, 0));
		ui_textbox_hint (link, (long) TR ("Un lien ed2k://… à télécharger"));
		go = add (ui_pushbutton (0, 0, 10, 30, (long) TR ("Télécharger"), 0));
		pick (0);
	}
	void pick (int t)
	{
		tab = t;
		vis (sources.w, t == 0);
		vis (ups.w, t == 1 || t == 2);
		vis (details, t == 3);
	}
	void layout () override
	{
		int low = 170, bw = (int) ui_text_width ((long) TR ("Retirer les terminés"), 14, ui_font_get (UFN_SANS)) + 28;
		if (!topH) topH = h * 56 / 100;
		topH = std::max (130, std::min (topH, h - low));
		ui_w_move (cats, x, y, w - bw - 10, 30);
		ui_w_move (clear, x + w - bw, y, bw, 28);
		ui_w_move (files.w, x, y + 36, w, topH - 40);
		ui_w_set_range (split, y + 130, y + h - low, 0, 0);
		ui_w_move (split, x, y + topH - 2, w, 6);
		int b = y + topH + 8, end = y + h - 38;
		ui_w_move (tabs, x, b, segmentsWidth (tabs), 28);
		for (long l : { sources.w, ups.w, details }) ui_w_move (l, x, b + 34, w, end - b - 34);
		ui_w_move (link, x, y + h - 30, w - 130, 30);
		ui_w_move (go, x + w - 120, y + h - 30, 120, 30);
	}
	void refreshCats ()
	{
		Prefs p = g_engine.prefs ();
		std::string t = TR ("Tous");
		for (auto &c : p.cats) t += "|" + c.name;
		if (t == catText) return;
		catText = t;
		ui_list_clear (cats);
		ui_tabstrip_add (cats, (long) TR ("Tous"), 0);
		for (auto &c : p.cats) ui_tabstrip_add (cats, (long) c.name.c_str (), 0);
		if (cat > (int) p.cats.size ()) cat = -1;
		ui_w_set_value (cats, cat < 1 ? 0 : cat);
	}
	void refresh () override
	{
		refreshCats ();
		rows = g_engine.files ();
		if (cat > 0) rows.erase (std::remove_if (rows.begin (), rows.end (), [this] (const FileRow &f) { return f.cat != cat; }), rows.end ());
		sortRows (files, rows, [] (const FileRow &f, int c) -> Key {
			switch (c)
			{
			case 0: return f.name;
			case 1: return (double) f.size;
			case 2: return (double) f.done;
			case 3: return f.speed;
			case 4: return f.size ? (double) f.done / (double) f.size : 0;
			case 5: return f.sources;
			case 6: return f.prio;
			case 7: return f.state;
			case 8: return f.state == FS_DONE ? -1 : f.speed > 1 ? (double) (f.size - f.done) / f.speed : 1e18;
			case 9: return (double) f.lastComplete;
			}
			return (double) f.lastRecv;
		});
		files.update ((int) rows.size ());
		refreshLow ();
	}
	void refreshLow ()
	{
		if (tab == 0)
		{
			srcs = files.selected ? g_engine.sources ((u32) files.selected) : std::vector<SourceRow> ();
			sortRows (sources, srcs, [] (const SourceRow &s, int c) -> Key {
				switch (c)
				{
				case 0: return s.nick;
				case 1: return s.soft;
				case 2: return (double) s.got;
				case 3: return s.speed;
				case 4: return s.parts;
				case 5: return s.state == DS_LOADING ? -2 : s.state == DS_QUEUED ? s.rank ? s.rank : 1e8 : 1e9 + s.state;
				case 6: return s.origin;
				case 7: return s.ip;
				}
				return s.file;
			});
			sources.update ((int) srcs.size ());
		}
		else if (tab < 3)
		{
			upRows = g_engine.uploads (tab == 2);
			sortRows (ups, upRows, [this] (const UploadRow &u, int c) -> Key {
				switch (c)
				{
				case 0: return u.nick;
				case 1: return u.soft;
				case 2: return u.file;
				case 3: return u.speed;
				case 4: return (double) u.sent;
				case 5: return (double) u.wait;
				case 6: return tab == 2 ? (double) u.rank : (double) u.since;
				case 7: return u.ratio;
				}
				return u.ip;
			});
			ups.update ((int) upRows.size ());
		}
		else
		{
			std::string t = describe ();
			if (t != detailText) { detailText = t; ui_w_set_text (details, (long) t.c_str ()); }
		}
	}
	std::string describe ()
	{
		FileRow *f = current ();
		if (!f) return TR ("Choisissez un fichier pour voir ses détails.");
		std::string t = f->name + "\n\n";
		auto line = [&] (const char *k, const std::string &v) { t += std::string (TR (k)) + " : " + v + "\n"; };
		line ("Taille", fmt (TR ("%s (%s octets)"), sizeOf ((double) f->size).c_str (), countOf (f->size).c_str ()));
		line ("Empreinte", toHex (f->hash));
		line ("Fichier", f->path);
		if (!f->error.empty ()) line ("Erreur", f->error);
		line ("État", stateText (*f));
		line ("Reçu", fmt (TR ("%s ; transféré : %s"), sizeOf ((double) f->done).c_str (), sizeOf ((double) f->transferred).c_str ()));
		line ("Parties vérifiées", fmt ("%u / %u", f->partsOk, f->partsTotal));
		line ("Perdu (parties abîmées)", sizeOf ((double) f->corrupt));
		line ("Gagné par la compression", sizeOf ((double) f->gained));
		line ("Envoyé aux autres", sizeOf ((double) f->up));
		line ("Sources", fmt (TR ("%d, dont %d utiles, %d qui envoient, %d où l'on attend"), f->sources, f->usable, f->active, f->queued));
		line ("Ajouté", whenOf (f->added));
		line ("Vu complet", whenOf (f->lastComplete));
		line ("Lien", fileLink (f->name, f->size, f->hash));
		auto v = g_engine.comments (f->id);
		t += std::string ("\n") + TR ("Commentaires") + (v.empty () ? std::string (" : ") + TR ("aucun (menu Transferts, Commentaires : les chercher dans Kad)") : "") + "\n";
		for (auto &c : v) t += "  " + std::string (ratingName (c.rating)) + (c.text.empty () ? "" : " — " + clean (c.text)) + "  (" + (c.who.empty () ? c.name : c.who) + ")\n";
		return t;
	}
	void event (long wd, long code) override
	{
		if (wd == files.w)
		{
			if (code == UN_SORT) refresh ();
			else if (code == UN_ACTIVATE) { FileRow *f = current (); if (f) command (f->state == FS_DONE ? C_OPEN : playable (f->name) ? C_PREVIEW : C_DETAILS); }
			else { refreshLow (); if (code == UN_CONTEXT) menu (); }
		}
		else if (wd == sources.w || wd == ups.w)
		{
			if (code == UN_SORT) refreshLow ();
			else if (code == UN_CONTEXT) peerMenu (wd == sources.w ? sources.selected : ups.selected);
		}
		else if (wd == tabs) { pick ((int) ui_w_get_value (tabs)); refreshLow (); }
		else if (wd == cats && code != UN_CONTEXT) { int v = (int) ui_w_get_value (cats); cat = v < 1 ? -1 : v; refresh (); }
		else if (wd == clear) command (C_CLEAR);
		else if (wd == split) { topH = (int) ui_w_get_value (split) - y + 2; ui_fill (x, y, w, h, jet (TJ_FACE)); layout (); ui_w_draw (0); ui_update_all (); }
		else if ((wd == go || wd == link) && code == UN_ACTIVATE)
		{
			std::string s = (const char *) ui_w_get_text (link);
			if (openInput (s)) { ui_w_set_text (link, (long) ""); refresh (); }
		}
	}
	void peerMenu (u64 id)
	{
		if (!id) return;
		switch (popup ({ TR ("Ajouter aux amis"), TR ("Envoyer un message"), TR ("Voir ses fichiers partagés") }))
		{
		case 0: g_engine.addFriend (id); say (TR ("Ajouté aux amis.")); break;
		case 1: openChat (id); break;
		case 2: g_engine.askShared (id); say (TR ("Demande envoyée : sa liste arrivera dans Recherches.")); break;
		}
	}
	void menu ()
	{
		FileRow *f = current ();
		if (!f) return;
		bool run = f->state == FS_WAITING || f->state == FS_RUNNING, done = f->state == FS_DONE;
		auto item = [] (const char *s, bool on) { return (on ? "" : "\1") + std::string (TR (s)); };
		static const int ids[] = { C_RESUME, C_PAUSE, C_STOP, C_DROP, 0, C_PRIO, C_CAT, C_RENAME, C_SOURCES, 0, C_OPEN, C_PREVIEW, C_DETAILS, C_COMMENTS, C_COPY, 0, C_CLEAR };
		int r = popup ({ item ("Reprendre", !run && !done), item ("Pause", run), item ("Arrêter", !done && f->state != FS_STOPPED), item ("Annuler…", !done), "-", item ("Priorité…", !done),
			item ("Catégorie…", true), item ("Renommer…", !done), item ("Chercher des sources", run), "-", item ("Ouvrir", done), item ("Aperçu", playable (f->name)), item ("Détails", true),
			item ("Commentaires", true), item ("Copier le lien ed2k", true), "-", item ("Retirer les terminés", true) });
		if (r >= 0 && r < 17 && ids[r]) command (ids[r]);
		refresh ();
	}
	void command (int id) override
	{
		if (id == C_CLEAR) { int n = g_engine.clearDone (cat); say (fmt (TR ("%d fichiers terminés retirés de la liste."), n)); refresh (); return; }
		FileRow *p = current ();
		if (!p) { say (TR ("Choisissez d'abord un fichier.")); return; }
		FileRow f = *p;
		switch (id)
		{
		case C_PAUSE: g_engine.pause (f.id); break;
		case C_RESUME: g_engine.resume (f.id); break;
		case C_STOP: g_engine.stopFile (f.id); break;
		case C_DROP:
			if (f.state != FS_DONE && confirm (TR ("Annuler le téléchargement"), fmt (TR ("« %s » et ce qui en est déjà reçu seront supprimés. Annuler ce téléchargement ?"), f.name.c_str ()))) g_engine.cancel (f.id);
			break;
		case C_PRIO:
		{
			static const int prios[] = { PR_LOW, PR_NORMAL, PR_HIGH, PR_AUTO };
			int r = popup ({ TR ("Basse"), TR ("Normale"), TR ("Haute"), TR ("Auto") }, 180);
			if (r >= 0) g_engine.setPrio (f.id, prios[r]);
			break;
		}
		case C_CAT: { int c = chooseCategory (); if (c >= 0) g_engine.setCat (f.id, c); break; }
		case C_RENAME: { std::string n = f.name; if (ask (TR ("Renommer"), TR ("Le nom du fichier une fois terminé :"), n) && !n.empty ()) g_engine.rename (f.id, n); break; }
		case C_SOURCES: g_engine.findSources (f.id); say (TR ("Recherche de sources…")); break;
		case C_OPEN: if (f.state == FS_DONE) ui_assoc_open ((long) f.path.c_str ()); break;
		case C_PREVIEW:
			if (!playable (f.name)) { say (TR ("Pas d'aperçu pour ce genre de fichier.")); break; }
			g_engine.setPreview (f.id, true);
			playFile (f.path, f.name);
			break;
		case C_COMMENTS: g_engine.askNotes (f.id); say (TR ("Recherche des commentaires dans Kad…"));	/* fallthrough */
		case C_DETAILS: ui_w_set_value (tabs, 3); pick (3); break;
		case C_COPY: copyText (fileLink (f.name, f.size, f.hash)); break;
		}
		refresh ();
	}
};
Page *makeTransfer () { return new Transfers; }
