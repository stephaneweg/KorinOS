//
// shared.cpp -- la page Partage : ce que les autres peuvent prendre chez nous (les fichiers reçus, ceux des dossiers
// partagés, et les parties déjà vérifiées des téléchargements en cours).
//
#include "ui.h"
#include <unistd.h>
using namespace edk;

struct Shared : Page
{
	long reload = 0, folders = 0, filter = 0, info = 0;
	List list;
	std::vector<SharedRow> rows;

	void build () override
	{
		filter = add (ui_textbox (0, 0, 10, 30, 0));
		ui_textbox_hint (filter, (long) TR ("Filtrer"));
		info = add (ui_label (0, 0, 10, 20, (long) "", ULB_DIM));
		folders = add (ui_pushbutton (0, 0, 10, 30, (long) TR ("Dossiers partagés…"), 0));
		reload = add (ui_pushbutton (0, 0, 10, 30, (long) TR ("Relire"), 0));
		list.create ({ { "Nom", 330 }, { "Taille", 80, true }, { "Type", 90 }, { "Priorité", 130 }, { "Demandes", 90, true }, { "Acceptées", 90, true }, { "Envoyé", 130, true }, { "Ratio", 60, true },
			{ "Annoncé", 80 }, { "Sources complètes", 120, true }, { "Commentaire", 160 }, { "Dossier", 260 } });
		add (list.w);
		list.id = [this] (int r) { u64 v; memcpy (&v, &rows[(size_t) r].hash[0], 8); return v | 1; };
		list.text = [this] (int r, int c) -> std::string {
			const SharedRow &s = rows[(size_t) r];
			switch (c)
			{
			case 0: return s.name;
			case 1: return sizeOf ((double) s.size);
			case 2: return typeOf (s);
			case 3: return prioName (s.prio, s.autoPrio);
			case 4: return fmt ("%u (%u)", s.reqs, s.reqsAll);
			case 5: return fmt ("%u (%u)", s.accepts, s.acceptsAll);
			case 6: return fmt ("%s (%s)", sizeOf ((double) s.up).c_str (), sizeOf ((double) s.upAll).c_str ());
			case 7: return comma (s.size ? (double) s.upAll / (double) s.size : 0, 2);
			case 8: return s.ed2k && s.kad ? "eD2k, Kad" : s.ed2k ? "eD2k" : s.kad ? "Kad" : "";
			case 9: return s.complete ? std::to_string (s.complete) : "";
			case 10: return s.rating ? std::string (ratingName (s.rating)) + (s.comment.empty () ? "" : " : " + s.comment) : s.comment;
			}
			return s.part ? TR ("(téléchargement en cours)") : s.path.substr (0, s.path.rfind ('/'));
		};
	}
	static std::string typeOf (const SharedRow &s)
	{
		return TR (kinds ()[kindOf (s.name)].label);
	}
	void layout () override
	{
		int r = x + w;
		ui_w_move (filter, x, y, 220, 30);
		ui_w_move (info, x + 234, y + 6, w - 234 - 290, 20);
		ui_w_move (reload, r - 90, y, 90, 30);
		ui_w_move (folders, r - 90 - 180, y, 170, 30);
		ui_w_move (list.w, x, y + 38, w, h - 38);
	}
	void refresh () override
	{
		if (g_engine.dir ().empty ()) return;
		rows = g_engine.shared ();
		std::string f = lower ((const char *) ui_w_get_text (filter));
		if (!f.empty ()) rows.erase (std::remove_if (rows.begin (), rows.end (), [&] (const SharedRow &s) { return lower (s.name).find (f) == std::string::npos; }), rows.end ());
		sortRows (list, rows, [] (const SharedRow &s, int c) -> Key {
			switch (c)
			{
			case 0: return s.name;
			case 1: return (double) s.size;
			case 2: return typeOf (s);
			case 3: return s.prio;
			case 4: return s.reqsAll;
			case 5: return s.acceptsAll;
			case 6: return (double) s.upAll;
			case 7: return s.size ? (double) s.upAll / (double) s.size : 0;
			case 8: return s.ed2k + 2 * s.kad;
			case 9: return s.complete;
			case 10: return s.comment;
			}
			return s.path;
		});
		list.update ((int) rows.size ());
		Stats k = g_engine.stats ();
		std::string t = fmt (TR ("%d fichiers, %s"), k.sharedCount, sizeOf ((double) k.sharedSize).c_str ());
		if (k.hashing) t += " · " + fmt (TR ("empreinte de %s, encore %d"), k.hashingName.c_str (), k.hashing);
		if (t != (const char *) ui_w_get_text (info)) ui_w_set_text (info, (long) t.c_str ());
	}
	void event (long wd, long code) override
	{
		if (wd == filter && code == UN_CHANGE) refresh ();
		else if (wd == reload) { g_engine.rescan (); say (TR ("Relecture des dossiers partagés…")); }
		else if (wd == folders) { preferences (2); refresh (); }
		else if (wd == list.w)
		{
			int r = list.row ();
			if (code == UN_SORT) refresh ();
			else if (r >= 0 && code == UN_ACTIVATE && !rows[(size_t) r].part) ui_assoc_open ((long) rows[(size_t) r].path.c_str ());
			else if (r >= 0 && code == UN_CONTEXT) menu (rows[(size_t) r]);
		}
	}
	void menu (SharedRow s)
	{
		auto item = [] (const char *t, bool on) { return (on ? "" : "\1") + std::string (TR (t)); };
		switch (popup ({ item ("Ouvrir", !s.part), item ("Ouvrir son dossier", !s.part), "-", TR ("Priorité d'envoi…"), TR ("Note et commentaire…"), "-", TR ("Copier le lien ed2k"), "-", item ("Supprimer du disque…", !s.part) }))
		{
		case 0: ui_assoc_open ((long) s.path.c_str ()); break;
		case 1: ui_assoc_open ((long) s.path.substr (0, s.path.rfind ('/')).c_str ()); break;
		case 3:
		{
			int r = popup ({ prioName (0), prioName (1), prioName (2), prioName (3), prioName (4), prioName (5) }, 180);
			if (r >= 0) g_engine.setSharedPrio (s.hash, r);
			break;
		}
		case 4: comment (s); break;
		case 6: copyText (fileLink (s.name, s.size, s.hash)); break;
		case 8:
			if (!confirm (TR ("Supprimer du disque"), fmt (TR ("Supprimer définitivement « %s » ?"), s.path.c_str ()))) break;
			if (unlink (s.path.c_str ()) == 0) { g_engine.unshare (s.path); say (fmt (TR ("Supprimé : %s"), s.name.c_str ())); }
			else say (TR ("Le fichier n'a pas pu être supprimé."));
			break;
		}
		refresh ();
	}
	void comment (const SharedRow &s)
	{
		long d = ui_dialog_begin (460, 210, (long) TR ("Note et commentaire"));
		dialogTitle (TR ("Note et commentaire"));
		ui_label (16, 44, 428, 20, (long) s.name.c_str (), ULB_DIM);
		std::string t;
		for (int i = 0; i < 6; i++) t += (i ? "|" : "") + std::string (ratingName (i));
		long rate = ui_dropdown (16, 72, 200, 30, (long) t.c_str ());
		ui_w_set_value (rate, s.rating);
		long box = ui_textbox (16, 112, 428, 30, 0);
		ui_w_set_range (box, 0, 50, 0, 0);
		ui_w_set_text (box, (long) s.comment.c_str ());
		ui_textbox_hint (box, (long) TR ("Un commentaire, vu par les autres (50 caractères)"));
		long e = ui_dialog_button (d, 0, (long) "OK", 1, UB_DEFAULT, 448);
		ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
		ui_dialog_cancel (d, 0);
		long r = ui_dialog_run (d, 0, 0);
		std::string text = (const char *) ui_w_get_text (box);
		int rating = (int) ui_w_get_value (rate);
		ui_dialog_end (d);
		if (r == 1) g_engine.setComment (s.hash, text, rating);
	}
};
Page *makeShared () { return new Shared; }
