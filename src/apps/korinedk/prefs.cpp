//
// prefs.cpp -- les Préférences (une liste de rubriques, leurs champs à droite) et le dialogue du premier départ.
//
#include "ui.h"
using namespace edk;

enum { F_TEXT, F_NUM, F_CHECK, F_FOLDER, F_CHOICE, F_NOTE };
struct Field
{
	int section, kind;
	const char *label;
	std::string Prefs::*text = nullptr;
	int Prefs::*num = nullptr;
	bool Prefs::*flag = nullptr;
	int lo = 0, hi = 0;
	const char *choices = nullptr;
};
static const char *const SECTIONS[] = { "Général", "Connexion", "Dossiers", "Serveurs et Kad", "Fichiers", "Sécurité", "Catégories" };
enum { S_COUNT = 7, S_FOLDERS = 2, S_LISTS = 3, S_SAFETY = 5, S_CATS = 6 };
static const Field FIELDS[] = {
	{ 0, F_TEXT, "Pseudo, vu par les autres", &Prefs::nick },
	{ 0, F_CHECK, "Se connecter au lancement", nullptr, nullptr, &Prefs::autoConnect },
	{ 0, F_CHECK, "Se reconnecter après une coupure", nullptr, nullptr, &Prefs::reconnect },
	{ 0, F_CHECK, "Réseau eD2k (serveurs)", nullptr, nullptr, &Prefs::ed2k },
	{ 0, F_CHECK, "Réseau Kad (sans serveur)", nullptr, nullptr, &Prefs::kad },
	{ 1, F_NUM, "Réception au plus (Ko/s, 0 : sans limite)", nullptr, &Prefs::maxDown, nullptr, 0, 1000000 },
	{ 1, F_NUM, "Envoi au plus (Ko/s, 0 : sans limite)", nullptr, &Prefs::maxUp, nullptr, 0, 1000000 },
	{ 1, F_NUM, "Port TCP", nullptr, &Prefs::tcpPort, nullptr, 1, 65535 },
	{ 1, F_NUM, "Port UDP", nullptr, &Prefs::udpPort, nullptr, 1, 65535 },
	{ 1, F_CHECK, "Demander à la box d'ouvrir ces ports (UPnP, NAT-PMP)", nullptr, nullptr, &Prefs::upnp },
	{ 1, F_NUM, "Connexions au plus", nullptr, &Prefs::maxConns, nullptr, 5, 50 },
	{ 1, F_NUM, "Sources par fichier au plus", nullptr, &Prefs::maxSources, nullptr, 10, 2000 },
	{ 1, F_NUM, "Envois à la fois (0 : automatique)", nullptr, &Prefs::slots, nullptr, 0, 30 },
	{ 2, F_FOLDER, "Fichiers reçus (partagés)", &Prefs::incoming },
	{ 2, F_FOLDER, "Téléchargements en cours", &Prefs::temp },
	{ 3, F_CHECK, "Mettre à jour la liste des serveurs au lancement", nullptr, nullptr, &Prefs::updateServers },
	{ 3, F_CHECK, "Accepter les serveurs que donne le serveur connecté", nullptr, nullptr, &Prefs::serversFromServer },
	{ 3, F_CHECK, "Retirer les serveurs qui ne répondent plus", nullptr, nullptr, &Prefs::removeDead },
	{ 3, F_NUM, "… après ce nombre d'essais", nullptr, &Prefs::deadTries, nullptr, 1, 50 },
	{ 3, F_TEXT, "Adresse de la liste des serveurs (server.met)", &Prefs::serverUrl },
	{ 3, F_TEXT, "Adresse des contacts Kad (nodes.dat)", &Prefs::nodesUrl },
	{ 4, F_CHECK, "Ajouter les nouveaux fichiers en pause", nullptr, nullptr, &Prefs::addPaused },
	{ 4, F_CHECK, "Un fichier fini lance le suivant en pause", nullptr, nullptr, &Prefs::nextPaused },
	{ 4, F_CHECK, "Prendre d'abord le début et la fin (aperçu)", nullptr, nullptr, &Prefs::previewFirst },
	{ 4, F_CHECK, "Retirer de la liste les fichiers terminés", nullptr, nullptr, &Prefs::autoClear },
	{ 4, F_NUM, "Clients dans la file d'attente au plus", nullptr, &Prefs::queueSize, nullptr, 50, 5000 },
	{ 5, F_CHOICE, "Qui peut voir ma liste de fichiers", nullptr, &Prefs::seeShares, nullptr, 0, 0, "Tout le monde|Mes amis|Personne" },
	{ 5, F_CHECK, "Messages : seulement de mes amis", nullptr, nullptr, &Prefs::messagesFriendsOnly },
	{ 5, F_CHECK, "Brouiller le protocole quand l'autre client le permet", nullptr, nullptr, &Prefs::obfuscate },
	{ 5, F_CHECK, "Ignorer les adresses de réseaux locaux", nullptr, nullptr, &Prefs::filterLan },
	{ 5, F_CHECK, "Filtre d'adresses (ipfilter)", nullptr, nullptr, &Prefs::ipFilter },
	{ 5, F_TEXT, "Adresse du filtre", &Prefs::filterUrl },
};
static const int NFIELDS = (int) (sizeof FIELDS / sizeof *FIELDS);

static const int DW = 760, DH = 520, LX = 216;
static long s_dialog, s_sect, s_list, s_add, s_edit, s_del, s_note, s_update, s_wid[NFIELDS], s_lab[NFIELDS], s_browse[NFIELDS];
static int s_cur;
static Prefs *s_p;

static void fill_list ()
{
	ui_list_clear (s_list);
	if (s_cur == S_FOLDERS) for (auto &f : s_p->shared) ui_list_add (s_list, (long) f.c_str (), 0);
	else for (auto &c : s_p->cats) ui_list_add (s_list, (long) (c.name + (c.folder.empty () ? "" : "  →  " + c.folder)).c_str (), 0);
	ui_w_draw (s_list);
}
static void pick_section (int s)
{
	s_cur = s;
	for (int i = 0; i < NFIELDS; i++)
	{
		bool on = FIELDS[i].section == s;
		ui_w_show (s_wid[i], on);
		if (s_lab[i]) ui_w_show (s_lab[i], on);
		if (s_browse[i]) ui_w_show (s_browse[i], on);
	}
	bool l = s == S_FOLDERS || s == S_CATS;
	for (long w : { s_list, s_add, s_del }) ui_w_show (w, l);
	ui_w_show (s_edit, s == S_CATS);
	ui_w_show (s_update, s == S_SAFETY);
	static const char *const notes[S_COUNT] = { "", "Un port joignable d'Internet donne un High ID : plus de sources, des files plus courtes. La machine n'a que 64 connexions en tout.",
		"Partagés en plus, avec leurs sous-dossiers : tout ce qu'ils contiennent est offert aux autres.", "", "", "", "Une catégorie range les téléchargements ; son dossier, s'il est donné, reçoit les fichiers finis." };
	ui_w_set_text (s_note, (long) (*notes[s] ? TR (notes[s]) : ""));
	if (l)
	{
		int top = s == S_FOLDERS ? 226 : 62;
		ui_w_move (s_list, LX, top, DW - LX - 16, DH - top - 146);
		fill_list ();
	}
	ui_fill (LX - 4, 44, DW - LX - 4, DH - 44 - 58, jet (TJ_FACE));	// (ce que la rubrique d'avant avait dessiné)
	ui_w_draw (0);
	ui_update_all ();
}
static bool edit_category (Category &c)
{
	std::string n = c.name;
	if (!ask (TR ("Catégorie"), TR ("Son nom :"), n) || n.empty ()) return false;
	for (char &ch : n) if (ch == '|' || (unsigned char) ch < 32) ch = ' ';
	c.name = n;
	if (confirm (TR ("Catégorie"), TR ("Donner un dossier à part aux fichiers finis de cette catégorie ?")))
	{
		char p[1024] = "";
		if (ui_folder_choose ((long) "HOME:/", (long) p, sizeof p) == 1) c.folder = p;
	}
	else c.folder.clear ();
	return true;
}
static long on_field (long, long wd, long code)
{
	if (wd == s_sect && code == UN_CHANGE) pick_section ((int) std::max (0L, ui_w_get_value (s_sect)));
	int at = (int) ui_w_get_value (s_list);
	if (wd == s_add && code == UN_ACTIVATE)
	{
		if (s_cur == S_FOLDERS)
		{
			char p[1024] = "";
			if (ui_folder_choose ((long) "HOME:/", (long) p, sizeof p) == 1)
			{
				std::string f = p;
				while (f.size () > 1 && f.back () == '/') f.pop_back ();
				bool wide = f == "/" || f == "HOME:" || f == "/home";
				if ((!wide || confirm (TR ("Dossiers partagés"), TR ("Ce dossier contient tous vos fichiers personnels. Le partager vraiment avec tout le réseau ?")))
					&& std::find (s_p->shared.begin (), s_p->shared.end (), f) == s_p->shared.end ()) s_p->shared.push_back (f);
			}
		}
		else { Category c; if (edit_category (c)) s_p->cats.push_back (c); }
		fill_list ();
	}
	if ((wd == s_edit || (wd == s_list && s_cur == S_CATS)) && code == UN_ACTIVATE && at >= 0 && at < (int) s_p->cats.size ()) { edit_category (s_p->cats[(size_t) at]); fill_list (); }
	if (wd == s_del && code == UN_ACTIVATE && at >= 0)
	{
		if (s_cur == S_FOLDERS && at < (int) s_p->shared.size ()) s_p->shared.erase (s_p->shared.begin () + at);
		if (s_cur == S_CATS && at < (int) s_p->cats.size ()) s_p->cats.erase (s_p->cats.begin () + at);
		fill_list ();
	}
	if (wd == s_update && code == UN_ACTIVATE)
	{
		for (int i = 0; i < NFIELDS; i++) if (FIELDS[i].text == &Prefs::filterUrl) g_engine.downloadList (2, (const char *) ui_w_get_text (s_wid[i]));
		ui_w_set_text (s_note, (long) TR ("Filtre demandé : le résultat est dans le journal (page Réseaux)."));
	}
	for (int i = 0; i < NFIELDS; i++)
		if (s_browse[i] && wd == s_browse[i] && code == UN_ACTIVATE)
		{
			char p[1024] = "";
			if (ui_folder_choose (ui_w_get_text (s_wid[i]), (long) p, sizeof p) == 1) ui_w_set_text (s_wid[i], (long) p);
		}
	return 0;
}

bool preferences (int section)
{
	Prefs p = g_engine.prefs ();
	std::vector<Category> before = p.cats;
	s_p = &p;
	long d = s_dialog = ui_dialog_begin (DW, DH, (long) TR ("Préférences"));
	dialogTitle (TR ("Préférences"));
	s_sect = ui_list (12, 44, 190, DH - 44 - 62, UL_NOSORT);
	for (const char *s : SECTIONS) ui_list_add (s_sect, (long) TR (s), 0);
	int row[S_COUNT];
	for (int &r : row) r = 54;
	for (int i = 0; i < NFIELDS; i++)
	{
		const Field &f = FIELDS[i];
		int &y = row[f.section];
		s_lab[i] = s_browse[i] = 0;
		const char *label = TR (f.label);
		if (f.kind == F_CHECK) { s_wid[i] = ui_checkbox (LX, y, DW - LX - 16, 26, (long) label, p.*f.flag); y += 36; }
		else if (f.kind == F_NUM || f.kind == F_CHOICE)
		{
			s_lab[i] = ui_label (LX, y + 5, 350, 22, (long) label, 0);
			if (f.kind == F_NUM) s_wid[i] = ui_numeric (DW - 16 - 150, y, 150, 30, f.lo, f.hi, p.*f.num);
			else { s_wid[i] = ui_dropdown (DW - 16 - 170, y, 170, 30, (long) TR (f.choices)); ui_w_set_value (s_wid[i], p.*f.num); }
			y += 40;
		}
		else
		{
			s_lab[i] = ui_label (LX, y, DW - LX - 16, 20, (long) label, ULB_DIM);
			int bw = f.kind == F_FOLDER ? 110 : 0;
			s_wid[i] = ui_textbox (LX, y + 22, DW - LX - 16 - (bw ? bw + 8 : 0), 30, 0);
			ui_w_set_text (s_wid[i], (long) (p.*f.text).c_str ());
			if (bw) s_browse[i] = ui_pushbutton (DW - 16 - bw, y + 22, bw, 30, (long) TR ("Choisir…"), 0);
			y += 64;
		}
	}
	s_update = ui_pushbutton (LX, row[S_SAFETY], 240, 30, (long) TR ("Télécharger le filtre maintenant"), 0);
	s_list = ui_list (LX, 200, 100, 100, UL_NOSORT);
	s_add = ui_pushbutton (LX, DH - 138, 110, 30, (long) TR ("Ajouter…"), 0);
	s_edit = ui_pushbutton (LX + 118, DH - 138, 110, 30, (long) TR ("Modifier…"), 0);
	s_del = ui_pushbutton (DW - 16 - 110, DH - 138, 110, 30, (long) TR ("Retirer"), 0);
	s_note = ui_label (LX, DH - 100, DW - LX - 16, 44, (long) "", ULB_DIM | ULB_WRAP);
	long e = ui_dialog_button (d, 0, (long) TR ("Enregistrer"), 1, UB_DEFAULT, DW - 12);
	ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	ui_w_set_value (s_sect, section);
	pick_section (section);
	long r = ui_dialog_run (d, (long) on_field, 0);
	for (int i = 0; i < NFIELDS; i++)
	{
		const Field &f = FIELDS[i];
		long v = ui_w_get_value (s_wid[i]);
		if (f.kind == F_CHECK) p.*f.flag = v != 0;
		else if (f.kind == F_NUM) p.*f.num = (int) std::max ((long) f.lo, std::min ((long) f.hi, v));
		else if (f.kind == F_CHOICE) p.*f.num = (int) std::max (0L, v);
		else { std::string t = (const char *) ui_w_get_text (s_wid[i]); if (!t.empty ()) p.*f.text = t; }
	}
	ui_dialog_end (d);
	s_p = nullptr;
	if (r != 1) return false;
	// une catégorie retirée : ses fichiers n'en ont plus, les suivantes changent de rang
	std::map<int, int> moved;
	for (size_t i = 0; i < before.size (); i++)
	{
		int to = 0;
		for (size_t k = 0; k < p.cats.size () && !to; k++) if (p.cats[k].name == before[i].name) to = (int) k + 1;
		if (!to && p.cats.size () == before.size ()) to = (int) i + 1;	// (renommée)
		moved[(int) i + 1] = to;
	}
	auto files = g_engine.files ();
	g_engine.setPrefs (p);
	for (auto &f : files) if (moved.count (f.cat) && moved[f.cat] != f.cat) g_engine.setCat (f.id, moved[f.cat]);
	g_engine.rescan ();
	return true;
}

// le premier départ : rien ne part sur le réseau avant la réponse
bool firstRun (const std::string &dir)
{
	Prefs p;
	std::string home = dir.substr (0, dir.rfind ('/'));
	p.incoming = home + "/downloads/korinedk";
	p.temp = dir + "/temp";
	const int W = 580, H = 400;
	long d = ui_dialog_begin (W, H, (long) TR ("Bienvenue dans Korin EDK"));
	dialogTitle (TR ("Bienvenue dans Korin EDK"));
	ui_label (20, 44, W - 40, 62, (long) TR ("Korin EDK échange des fichiers avec d'autres personnes, par les réseaux eD2k et Kad. Ce que vous recevez, et le dossier ci-dessous, sont offerts aux autres : n'échangez que ce que vous avez le droit de partager."), ULB_WRAP | ULB_DIM);
	ui_label (20, 124, 200, 20, (long) TR ("Pseudo"), 0);
	long nick = ui_textbox (230, 118, W - 250, 30, 0);
	ui_w_set_text (nick, (long) p.nick.c_str ());
	ui_label (20, 164, 200, 20, (long) TR ("Fichiers reçus (partagés)"), 0);
	long inc = ui_textbox (230, 158, W - 250, 30, 0);
	ui_w_set_text (inc, (long) p.incoming.c_str ());
	long lists = ui_checkbox (20, 206, W - 40, 26, (long) TR ("Télécharger une liste de serveurs et de contacts Kad"), 1);
	long conn = ui_checkbox (20, 238, W - 40, 26, (long) TR ("Se connecter maintenant, et à chaque lancement"), 1);
	long upnp = ui_checkbox (20, 270, W - 40, 26, (long) TR ("Demander à la box d'ouvrir les ports (UPnP, NAT-PMP)"), 1);
	ui_label (20, 308, W - 40, 22, (long) TR ("Tout cela se change ensuite dans les Préférences."), ULB_DIM);
	long e = ui_dialog_button (d, 0, (long) TR ("Commencer"), 1, UB_DEFAULT, W - 12);
	ui_dialog_button (d, 1, (long) TR ("Rester hors ligne"), 0, 0, e);
	ui_dialog_cancel (d, 0);
	long r = ui_dialog_run (d, 0, 0);
	std::string n = (const char *) ui_w_get_text (nick), f = (const char *) ui_w_get_text (inc);
	bool wantLists = ui_w_get_value (lists) != 0;
	p.autoConnect = ui_w_get_value (conn) != 0;
	p.upnp = ui_w_get_value (upnp) != 0;
	ui_dialog_end (d);
	if (!n.empty ()) p.nick = n;
	if (!f.empty ()) p.incoming = f;
	if (r != 1) p.autoConnect = wantLists = false;
	makeDirs (dir);
	std::string t = prefsText (p);
	writeFile (dir + "/settings.ini", t.data (), t.size ());
	return wantLists;
}
