//
// data.h -- une base SQLite du site : ses tables, leurs lignes a modifier, des requetes, du CSV. Sans UIKit.
//
#ifndef _webstudio_data_h
#define _webstudio_data_h

#include "base.h"

struct db_conn;

namespace ws {

struct Cell { Str v; bool null = false, blob = false, number = false; };
struct Column { Str name, type, def; bool must = false; int key = 0; };	// key : son rang dans la cle
struct TableInfo { Str name; bool view = false; long long rows = 0; };
struct Grid
{
	Strs cols;
	std::vector<std::vector<Cell> > rows;
	std::vector<long long> ids;			// leur rowid ; vide : pas modifiables
	long long total = 0;				// toutes les lignes, au-dela de celles-ci
};
class Base
{
public:
	Str path, error;
	~Base () { close (); }
	bool open (const Str &path, bool create = false);
	void close ();
	bool is_open () const { return m_db != 0; }
	std::vector<TableInfo> tables ();
	std::vector<Column> columns (const Str &table);
	Str create_sql (const Str &table);
	bool page (const Str &table, const Str &sort, bool desc, const Str &filter, long long at, int most, Grid &g);
	bool set (const Str &table, long long id, const Str &col, const Cell &v);
	bool add (const Str &table, const std::vector<std::pair<Str, Cell> > &v, long long *id = 0);
	bool drop_rows (const Str &table, const std::vector<long long> &ids);
	bool query (const Str &sql, Grid &g, long long *changed, int most = 1000);	// plusieurs instructions ; g : la derniere qui rend des lignes
	bool exec (const Str &sql);
	bool import_csv (const Str &csv, const Str &table, long long *rows);		// une table neuve, ou ses colonnes de meme nom ; tout, ou rien
	bool export_csv (const Str &sql, Str &out);
private:
	db_conn *m_db = 0;
	bool fail ();
};
Str ident (const Str &name);				// "nom" pour du SQL
Str html_table (const Grid &g);				// un resultat, a coller dans une page
Str csv_line (const Strs &v);
std::vector<Strs> csv_read (const Str &s);		// « , » ou « ; » ou tabulations, d'apres la premiere ligne

} // namespace ws

#endif
