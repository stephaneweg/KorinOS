//
// network.cpp -- la page Réseaux : la liste des serveurs eD2k (ajout à la main, d'un server.met, d'une adresse web), les
// contacts de Kad, et dessous le journal, les messages du serveur et l'état des deux réseaux.
//
#include "ui.h"
using namespace edk;

struct Network : Page
{
	long net = 0, connect_ = 0, host = 0, port = 0, name = 0, addb = 0, url = 0, get = 0, file = 0, split = 0, tabs = 0, logs = 0, clear = 0;
	List servers, contacts;
	std::vector<Server> rows;
	std::vector<KadContact> kad;
	int which = 0, tab = 0, topH = 0;
	u64 version[2] = {};
	std::string shownText;

	void build () override
	{
		net = add (ui_segmented (0, 0, 150, 30, (long) "eD2k|Kad"));
		connect_ = add (ui_pushbutton (0, 0, 10, 30, (long) TR ("Connecter"), 0));
		host = add (ui_textbox (0, 0, 10, 30, 0));
		port = add (ui_textbox (0, 0, 10, 30, 0));
		name = add (ui_textbox (0, 0, 10, 30, 0));
		ui_textbox_hint (host, (long) TR ("Adresse ou nom"));
		ui_textbox_hint (port, (long) "Port");
		ui_textbox_hint (name, (long) TR ("Nom (facultatif)"));
		addb = add (ui_pushbutton (0, 0, 10, 30, (long) TR ("Ajouter"), 0));
		url = add (ui_textbox (0, 0, 10, 30, 0));
		get = add (ui_pushbutton (0, 0, 10, 30, (long) TR ("Mettre à jour"), 0));
		file = add (ui_pushbutton (0, 0, 10, 30, (long) TR ("Ouvrir un fichier .met…"), 0));
		servers.create ({ { "Nom", 190 }, { "Adresse", 160 }, { "Description", 210 }, { "Ping", 60, true }, { "Utilisateurs", 104, true }, { "Fichiers", 100, true }, { "Priorité", 80 },
			{ "Échecs", 74, true }, { "Statique", 80 }, { "Limites", 100, true }, { "Low ID", 80, true }, { "Version", 70 } });
		add (servers.w);
		servers.id = [this] (int r) { return (u64) rows[(size_t) r].ip << 16 | rows[(size_t) r].port; };
		servers.text = [this] (int r, int c) -> std::string {
			const Server &s = rows[(size_t) r];
			switch (c)
			{
			case 0: return (s.connected ? "● " : s.connecting ? "○ " : "") + s.title ();
			case 1: return (s.ip ? ipText (s.ip) : s.host) + ":" + std::to_string (s.port);
			case 2: return s.desc;
			case 3: return s.ping ? fmt ("%u ms", s.ping) : "";
			case 4: return s.users ? countOf (s.users) : "";
			case 5: return s.files ? countOf (s.files) : "";
			case 6: return prioName (s.prio);
			case 7: return s.fails ? std::to_string (s.fails) : "";
			case 8: return s.fixed ? TR ("Oui") : TR ("Non");
			case 9: return s.soft ? fmt ("%u / %u", s.soft, s.hard) : "";
			case 10: return s.lowIds ? countOf (s.lowIds) : "";
			}
			return s.version;
		};
		servers.cell = [this] (int r, int c, int x, int y, int w, int h, bool sel) {
			const Server &s = rows[(size_t) r];
			if (c || sel || !s.connected) return false;
			ui_text_fit ((long) ("● " + clean (s.title ())).c_str (), x + 8, y + h / 2 + 5, jet (TJ_SUCCESS), 13, ui_font_get (UFN_BOLD), w - 12);
			return true;
		};
		contacts.create ({ { "Identifiant", 290 }, { "Adresse", 160 }, { "Version", 70, true }, { "État", 120 }, { "Distance à nous", 260 } });
		add (contacts.w);
		contacts.id = [this] (int r) { return (u64) kad[(size_t) r].ip << 16 | kad[(size_t) r].udp; };
		contacts.text = [this] (int r, int c) -> std::string {
			const KadContact &k = kad[(size_t) r];
			switch (c)
			{
			case 0: return toHex (k.id);
			case 1: return ipText (k.ip) + ":" + std::to_string (k.udp);
			case 2: return std::to_string (k.ver);
			case 3: return k.verified ? TR ("Vérifié") : k.seen ? TR ("A répondu") : TR ("À essayer");
			}
			return "";
		};
		contacts.cell = [] (int, int, int, int, int, int, bool) { return false; };
		split = add (ui_splitter (0, 0, 10, 6, 100, 1000));
		tabs = add (ui_segmented (0, 0, 520, 28, (long) fmt ("%s|%s|eD2k|Kad", TR ("Journal"), TR ("Messages du serveur")).c_str ()));
		clear = add (ui_pushbutton (0, 0, 10, 28, (long) TR ("Effacer"), UB_GHOST));
		logs = add (ui_textarea (0, 0, 10, 10, UTF_READONLY | UTA_VSCROLL));
		pick (0);
	}
	void pick (int n)
	{
		which = n;
		vis (servers.w, n == 0);
		vis (contacts.w, n == 1);
		vis (name, n == 0);
		ui_w_set_text (file, (long) (n ? TR ("Ouvrir un nodes.dat…") : TR ("Ouvrir un fichier .met…")));
		ui_w_set_text (addb, (long) (n ? TR ("Amorcer") : TR ("Ajouter")));
		if (g_engine.dir ().empty ()) return;
		Prefs p = g_engine.prefs ();
		ui_w_set_text (url, (long) (n ? p.nodesUrl : p.serverUrl).c_str ());
	}
	void layout () override
	{
		if (!topH) topH = h * 62 / 100;
		topH = std::max (190, std::min (topH, h - 130));
		int r = x + w;
		ui_w_move (net, x, y, segmentsWidth (net), 30);
		ui_w_move (connect_, x + 160, y, 120, 30);
		int nw = which ? 0 : 160, ax = x + 296;
		int hw = w - 296 - 70 - 10 - 100 - 10 - (nw ? nw + 10 : 0);
		ui_w_move (host, ax, y, hw, 30);
		ui_w_move (port, ax + hw + 10, y, 60, 30);
		if (nw) ui_w_move (name, ax + hw + 80, y, nw, 30);
		ui_w_move (addb, r - 100, y, 100, 30);
		ui_w_move (file, r - 190, y + 38, 190, 30);
		ui_w_move (get, r - 190 - 140, y + 38, 130, 30);
		ui_w_move (url, x, y + 38, w - 340, 30);
		ui_w_move (servers.w, x, y + 76, w, topH - 80);
		ui_w_move (contacts.w, x, y + 76, w, topH - 80);
		ui_w_set_range (split, y + 190, y + h - 130, 0, 0);
		ui_w_move (split, x, y + topH - 2, w, 6);
		ui_w_move (tabs, x, y + topH + 8, segmentsWidth (tabs), 28);
		ui_w_move (clear, r - 90, y + topH + 8, 90, 28);
		ui_w_move (logs, x, y + topH + 42, w, h - topH - 42);
	}
	void refresh () override
	{
		if (g_engine.dir ().empty ()) return;
		if (!*(const char *) ui_w_get_text (url)) pick (which);
		Status s = g_engine.status ();
		bool on = which ? s.kadOn : s.connected || s.connecting || s.wanted;
		const char *t = on ? TR ("Déconnecter") : TR ("Connecter");
		if (strcmp (t, (const char *) ui_w_get_text (connect_))) ui_w_set_text (connect_, (long) t);
		if (which == 0)
		{
			rows = g_engine.servers ();
			sortRows (servers, rows, [] (const Server &v, int c) -> Key {
				switch (c)
				{
				case 0: return v.title ();
				case 1: return (double) bswap (v.ip);
				case 2: return v.desc;
				case 3: return v.ping ? (double) v.ping : 1e9;
				case 4: return v.users;
				case 5: return v.files;
				case 6: return v.prio;
				case 7: return v.fails;
				case 8: return v.fixed;
				case 9: return v.soft;
				case 10: return v.lowIds;
				}
				return v.version;
			});
			servers.update ((int) rows.size ());
		}
		else
		{
			kad = g_engine.kadContacts ();
			sortRows (contacts, kad, [] (const KadContact &k, int c) -> Key {
				switch (c)
				{
				case 1: return (double) bswap (k.ip);
				case 2: return k.ver;
				case 3: return k.verified ? 0 : k.seen ? 1 : 2;
				}
				return toHex (k.id);
			});
			contacts.update ((int) kad.size ());
		}
		refreshLow (s);
	}
	void refreshLow (const Status &s)
	{
		std::string t;
		vis (clear, tab < 2);
		if (tab < 2)
		{
			u64 v = version[tab];
			t = g_engine.log (tab, v);
			if (v == version[tab] && !shownText.empty ()) return;
			version[tab] = v;
			if (t.empty ()) t = tab ? TR ("(aucun message)") : TR ("(rien encore)");
		}
		else
		{
			auto line = [&] (const char *k, const std::string &v) { t += std::string (TR (k)) + " : " + v + "\n"; };
			if (tab == 2)
			{
				line ("État", s.connected ? TR ("connecté") : s.connecting ? TR ("connexion…") : TR ("non connecté"));
				if (s.connected)
				{
					line ("Serveur", s.server + " (" + s.serverIp + ")");
					line ("Identifiant", fmt ("%u (%s)", s.id, s.lowId ? "Low ID" : "High ID"));
					if (s.lowId) t += std::string (TR ("Low ID : votre port TCP n'est pas joignable d'Internet. Ouvrez-le dans la box ou activez UPnP (Préférences, Connexion) ; sans cela, moins de sources et des files plus longues.")) + "\n";
					line ("Utilisateurs", countOf (s.users));
					line ("Fichiers", countOf (s.files));
					line ("Connecté depuis", timeOf (s.since ? (double) (nowMs () - s.since) / 1000 : 0));
				}
				line ("Adresse publique", s.publicIp ? ipText (s.publicIp) : TR ("inconnue"));
				Prefs p = g_engine.prefs ();
				line ("Ports", fmt ("TCP %d, UDP %d", p.tcpPort, p.udpPort));
				line ("Ouverture des ports", s.map.empty () ? TR ("pas faite par la box") : s.map);
				line ("Votre empreinte", s.userHash);
			}
			else
			{
				line ("État", s.kadConnected ? TR ("connecté") : s.kadOn ? TR ("connexion…") : TR ("arrêté"));
				line ("Pare-feu", !s.kadFwKnown ? TR ("pas encore testé") : s.kadFirewalled ? TR ("oui : le port TCP n'est pas joignable") : TR ("non : joignable"));
				line ("Contacts", countOf (s.kadContacts));
				line ("Recherches en cours", countOf (s.kadSearches));
				line ("Gardé pour les autres", fmt (TR ("%s entrées"), countOf (s.kadIndexed).c_str ()));
				line ("Utilisateurs (estimation)", countOf (s.kadUsers));
			}
			if (t == shownText) return;
		}
		if (t == shownText) return;
		shownText = t;
		ui_w_set_text (logs, (long) t.c_str ());
		if (tab < 2) ui_textarea_goto (logs, (long) t.size ());
	}
	void event (long wd, long code) override
	{
		if (wd == net) { pick ((int) ui_w_get_value (net)); ui_fill (x, y, w, h, jet (TJ_FACE)); layout (); ui_w_draw (0); ui_update_all (); refresh (); }
		else if (wd == connect_)
		{
			Status s = g_engine.status ();
			if (which) { if (s.kadOn) g_engine.disconnect (false, true); else g_engine.startKad (); }
			else if (s.connected || s.connecting || s.wanted) g_engine.disconnect (true, false);
			else
			{
				int r = servers.row ();
				if (r >= 0) g_engine.connectTo (rows[(size_t) r].ip, rows[(size_t) r].port); else g_engine.connect ();
			}
			refresh ();
		}
		else if ((wd == addb || wd == host || wd == port || wd == name) && code == UN_ACTIVATE) addOne ();
		else if ((wd == get || wd == url) && code == UN_ACTIVATE)
		{
			std::string u = (const char *) ui_w_get_text (url);
			if (u.find ("://") == std::string::npos) { say (TR ("Donnez une adresse http:// ou https://.")); return; }
			Prefs p = g_engine.prefs ();
			(which ? p.nodesUrl : p.serverUrl) = u;
			g_engine.setPrefs (p);
			g_engine.downloadList (which, u);
			say (fmt (TR ("Téléchargement de %s…"), u.c_str ()));
		}
		else if (wd == file)
		{
			char p[1024] = "";
			ui_file_filter ((long) (which ? TR ("Contacts Kad|nodes*.dat;*.dat|Tous|*") : TR ("Listes de serveurs|*.met|Tous|*")));
			if (ui_file_open ((long) "HOME:/downloads", (long) p, sizeof p) == 1) import (p);
			ui_file_filter (0);
		}
		else if (wd == tabs) { tab = (int) ui_w_get_value (tabs); shownText.clear (); version[0] = version[1] = 0; refreshLow (g_engine.status ()); }
		else if (wd == clear) { g_engine.clearLog (tab); shownText.clear (); refreshLow (g_engine.status ()); }
		else if (wd == split) { topH = (int) ui_w_get_value (split) - y + 2; ui_fill (x, y, w, h, jet (TJ_FACE)); layout (); ui_w_draw (0); ui_update_all (); }
		else if (wd == servers.w || wd == contacts.w)
		{
			if (code == UN_SORT) refresh ();
			else if (wd == servers.w && servers.row () >= 0)
			{
				Server s = rows[(size_t) servers.row ()];
				if (code == UN_ACTIVATE) g_engine.connectTo (s.ip, s.port);
				else if (code == UN_CONTEXT) menu (s);
			}
		}
	}
	void import (const std::string &path)
	{
		std::vector<u8> b;
		int n = -1;
		if (readFile (path, b)) n = which ? g_engine.importNodes (b) : g_engine.importServerMet (b);
		if (n < 0) ui_message ((long) "Korin EDK", (long) (which ? TR ("Ce fichier n'est pas un nodes.dat.") : TR ("Ce fichier n'est pas une liste de serveurs (server.met).")), UM_OK);
		else say (fmt (which ? TR ("%d contacts Kad ajoutés.") : TR ("%d serveurs ajoutés à la liste."), n));
		refresh ();
	}
	void addOne ()
	{
		std::string a = (const char *) ui_w_get_text (host), n = (const char *) ui_w_get_text (name);
		int p = atoi ((const char *) ui_w_get_text (port));
		size_t c = a.find (':');
		if (c != std::string::npos && lower (a.substr (0, 5)) != "ed2k:") { p = atoi (a.c_str () + c + 1); a = a.substr (0, c); }
		if (lower (a.substr (0, 5)) == "ed2k:") { if (openInput (a)) ui_w_set_text (host, (long) ""); refresh (); return; }
		if (a.empty () || p < 1 || p > 65535) { say (TR ("Il faut une adresse et un port (1 à 65535).")); return; }
		if (which)
		{
			u32 ip;
			if (!ipParse (a, ip)) { say (TR ("Pour Kad, donnez une adresse en chiffres (1.2.3.4) et le port UDP.")); return; }
			g_engine.kadBootstrap (ip, (u16) p);
			say (TR ("Amorçage de Kad…"));
		}
		else if (g_engine.addServer (a, (u16) p, n)) say (fmt (TR ("Serveur ajouté : %s"), a.c_str ()));
		else { say (TR ("Ce serveur est déjà dans la liste, ou son adresse n'est pas valable.")); return; }
		for (long b : { host, port, name }) ui_w_set_text (b, (long) "");
		refresh ();
	}
	void menu (const Server &s)
	{
		switch (popup ({ TR ("Se connecter à ce serveur"), "-", TR ("Priorité haute"), TR ("Priorité normale"), TR ("Priorité basse"), s.fixed ? TR ("Ne plus garder toujours") : TR ("Garder toujours (statique)"), "-",
			TR ("Copier le lien ed2k"), TR ("Retirer"), TR ("Retirer tous les serveurs…") }))
		{
		case 0: g_engine.connectTo (s.ip, s.port); break;
		case 2: g_engine.setServer (s.ip, s.port, PR_HIGH, s.fixed); break;
		case 3: g_engine.setServer (s.ip, s.port, PR_NORMAL, s.fixed); break;
		case 4: g_engine.setServer (s.ip, s.port, PR_LOW, s.fixed); break;
		case 5: g_engine.setServer (s.ip, s.port, s.prio, !s.fixed); break;
		case 7: copyText (fmt ("ed2k://|server|%s|%u|/", ipText (s.ip).c_str (), s.port)); break;
		case 8: g_engine.removeServer (s.ip, s.port); break;
		case 9: if (confirm (TR ("Retirer tous les serveurs"), TR ("Vider la liste des serveurs ?"))) g_engine.removeServer (0, 0, true); break;
		}
		refresh ();
	}
};
Page *makeNetwork () { return new Network; }
