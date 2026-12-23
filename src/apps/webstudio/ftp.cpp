//
// ftp.cpp -- FTP (ftp.h)
//
#include "ftp.h"
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

namespace ws {

int Ftp::reply ()
{
	Str l;
	detail.clear ();
	if (!m_c.line (l)) { why = FE_NET; return 0; }
	int code = atoi (l.c_str ());
	detail = l.size () > 4 ? l.substr (4) : Str ();
	if (l.size () > 3 && l[3] == '-')
	{
		Str end = l.substr (0, 3) + " ";
		for (;;) { if (!m_c.line (l)) { why = FE_NET; return 0; } detail += "\n" + (begins (l, end.c_str ()) ? l.substr (4) : l); if (begins (l, end.c_str ())) break; }
	}
	return code;
}
int Ftp::ask (const Str &cmd)
{
	if (!m_c.is_open ()) { why = FE_NET; return 0; }
	if (cmd.find ('\n') != Str::npos || cmd.find ('\r') != Str::npos) { why = FE_REFUSED; detail = "\\n"; return 599; }
	if (!m_c.send (cmd + "\r\n")) { why = FE_NET; return 0; }
	return reply ();
}
bool Ftp::refuse (int code) { if (code) why = FE_REFUSED; return false; }
Str Ftp::at (const Str &rel) const { return rel.empty () ? m_home : join (m_home, rel); }

bool Ftp::open (const Remote &r)
{
	close ();
	m_r = r;
	why = FE_OK; detail.clear ();
	m_c.stop = stop;
	m_made.clear ();
	m_mlst = false; m_epsv = true;
	if (!m_c.open (r.host, r.port)) { why = FE_NET; return false; }
	int c = reply ();
	if (c != 220) { close (); return refuse (c); }
	if (r.tls)
	{
		c = ask ("AUTH TLS");
		if (c != 234) { if (c) why = FE_TLS_NONE; close (); return false; }
		if (!m_c.tls (r.host, r.pin)) { why = FE_NET; return false; }
	}
	c = ask ("USER " + r.user);
	if (c == 331) c = ask ("PASS " + r.pass);
	if (c != 230 && c != 202) { Str d = detail; close (); detail = d; if (c) why = FE_LOGIN; return false; }
	if (r.tls && (ask ("PBSZ 0") / 100 != 2 || ask ("PROT P") / 100 != 2)) { close (); return refuse (1); }
	if (ask ("FEAT") == 211) { Str f = lower (detail); m_mlst = has (f, "mlst") || has (f, "mlsd"); if (has (f, "utf8")) ask ("OPTS UTF8 ON"); }
	if (ask ("TYPE I") / 100 != 2) { close (); return refuse (1); }
	Str dir = trim (r.dir);
	if (!dir.empty () && ask ("CWD " + dir) / 100 != 2) { Str d = detail; if (why != FE_NET) why = FE_DIR; close (); detail = d; return false; }
	c = ask ("PWD");
	size_t a = detail.find ('"'), b = detail.rfind ('"');
	if (c != 257 || a == Str::npos || b <= a) { close (); return refuse (c); }
	m_home = replaced (detail.substr (a + 1, b - a - 1), "\"\"", "\"");
	why = FE_OK;
	detail.clear ();
	return true;
}
void Ftp::close () { if (m_c.is_open () && m_c.error == NE_OK) { m_c.timeout = 1500; m_c.send (Str ("QUIT\r\n")); m_c.timeout = 20000; } Conn &c = m_c; int e = c.error; Str d = c.detail, p = c.print; c.close (); c.error = e; c.detail = d; c.print = p; }
bool Ftp::data (Conn &d, const Str &cmd)
{
	int port = 0, c = 0;
	Str host = m_c.peer ();
	if (m_epsv)
	{
		c = ask ("EPSV");
		size_t k = detail.find ("|||");
		if (c == 229 && k != Str::npos) port = atoi (detail.c_str () + k + 3);
		else if (!c) return false;
		else m_epsv = false;
	}
	if (!port)
	{
		c = ask ("PASV");
		int v[6];
		size_t k = detail.find_first_of ("0123456789");
		if (c != 227 || k == Str::npos || sscanf (detail.c_str () + k, "%d,%d,%d,%d,%d,%d", v, v + 1, v + 2, v + 3, v + 4, v + 5) != 6) return refuse (c);
		port = v[4] * 256 + v[5];				// (l'adresse annoncee est souvent celle d'un reseau interne : on garde celle du serveur)
	}
	d.stop = stop;
	if (!d.open (host, port)) { why = FE_NET; m_c.error = d.error; m_c.detail = d.detail; return false; }
	c = ask (cmd);
	if (c != 125 && c != 150) return refuse (c);
	if (m_r.tls && !d.tls (m_r.host, m_c.print, &m_c)) { why = FE_NET; m_c.error = d.error; m_c.detail = d.detail; return false; }
	return true;
}
static long long stamp (const char *s)					// 20261223181200(.123) -> secondes
{
	int y, mo, d, h, mi, se;
	if (sscanf (s, "%4d%2d%2d%2d%2d%2d", &y, &mo, &d, &h, &mi, &se) != 6) return 0;
	struct tm t;
	memset (&t, 0, sizeof t);
	t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = d; t.tm_hour = h; t.tm_min = mi; t.tm_sec = se;
	return (long long) timegm (&t);
}
bool Ftp::list (const Str &rel, std::vector<Far> &out)
{
	out.clear ();
	Str all;
	{
		Conn d;
		if (!data (d, (m_mlst ? "MLSD " : "LIST -a ") + at (rel)))
		{
			if (why != FE_REFUSED) return false;
			why = FE_OK;						// (pas de tel dossier)
			return true;
		}
		if (!d.rest (all, 32 << 20)) { why = FE_NET; m_c.error = d.error; m_c.detail = d.detail; return false; }
	}
	int c = reply ();
	if (c / 100 != 2) { if (c == 550) return true; return refuse (c); }
	for (Str l : split (all, '\n'))
	{
		if (!l.empty () && l.back () == '\r') l.pop_back ();
		Far f;
		if (m_mlst)
		{
			size_t k = l.find (' ');
			if (k == Str::npos) continue;
			f.name = l.substr (k + 1);
			bool other = false;
			for (const Str &p : split (l.substr (0, k), ';'))
			{
				Str q = lower (p);
				if (begins (q, "type=")) { f.dir = q == "type=dir"; other = q != "type=dir" && q != "type=file"; }
				else if (begins (q, "size=")) f.size = atoll (q.c_str () + 5);
				else if (begins (q, "modify=")) f.time = stamp (q.c_str () + 7);
			}
			if (other) continue;
		}
		else
		{
			// « drwxr-xr-x 2 u g 4096 Dec 23 18:12 nom », ou « 12-23-26  06:12PM  <DIR>  nom »
			std::vector<size_t> at;
			for (size_t i = 0; i < l.size (); i++) if (l[i] != ' ' && (!i || l[i - 1] == ' ')) at.push_back (i);
			if (!l.empty () && l[0] >= '0' && l[0] <= '9' && at.size () >= 4) { f.dir = l.compare (at[2], 5, "<DIR>") == 0; f.size = atoll (l.c_str () + at[2]); f.name = l.substr (at[3]); }
			else if (at.size () >= 9 && (l[0] == 'd' || l[0] == '-')) { f.dir = l[0] == 'd'; f.size = atoll (l.c_str () + at[4]); f.name = l.substr (at[8]); }
			else continue;
		}
		if (f.name.empty () || f.name == "." || f.name == ".." || f.name.find ('/') != Str::npos) continue;
		if (f.dir) f.size = 0;
		out.push_back (f);
	}
	std::sort (out.begin (), out.end (), [] (const Far &a, const Far &b) { return a.name < b.name; });
	return true;
}
bool Ftp::get (const Str &rel, Str &out)
{
	out.clear ();
	{
		Conn d;
		if (!data (d, "RETR " + at (rel))) return false;
		if (!d.rest (out, (size_t) 1 << 30)) { why = FE_NET; m_c.error = d.error; m_c.detail = d.detail; return false; }
	}
	int c = reply ();
	return c / 100 == 2 || refuse (c);
}
bool Ftp::put (const Str &rel, const Str &bytes)
{
	const Str dst = at (rel), tmp = dst + ".ws-new";
	bool direct = false;
	for (;;)
	{
		Conn d;
		if (!data (d, "STOR " + (direct ? dst : tmp))) { if (why != FE_REFUSED || direct) return false; why = FE_OK; direct = true; continue; }
		if (!d.send (bytes)) { why = FE_NET; m_c.error = d.error; m_c.detail = d.detail; return false; }
		d.finish ();
		int c = reply ();
		if (c / 100 != 2) { if (!direct) { Str w = detail; ask ("DELE " + tmp); detail = w; } return refuse (c); }
		break;
	}
	if (direct) return true;
	if (ask ("RNFR " + tmp) / 100 == 3 && ask ("RNTO " + dst) / 100 == 2) return true;
	if (why == FE_NET) return false;
	// un serveur qui ne renomme pas par-dessus : retirer l'ancien d'abord
	ask ("DELE " + dst);
	int c = ask ("RNFR " + tmp);
	if (c / 100 == 3) c = ask ("RNTO " + dst);
	return c / 100 == 2 || refuse (c);
}
bool Ftp::make_dir (const Str &rel)
{
	if (rel.empty () || std::find (m_made.begin (), m_made.end (), rel) != m_made.end ()) return true;
	if (!make_dir (dir_name (rel))) return false;
	int c = ask ("MKD " + at (rel));
	if (!c) return false;
	if (c / 100 != 2)							// (deja la ?)
	{
		Str d = detail;
		int e = ask ("CWD " + at (rel));
		if (e / 100 != 2) { detail = d; return refuse (c); }
	}
	m_made.push_back (rel);
	return true;
}
bool Ftp::drop (const Str &rel) { int c = ask ("DELE " + at (rel)); return c / 100 == 2 || refuse (c); }
bool Ftp::drop_dir (const Str &rel) { int c = ask ("RMD " + at (rel)); m_made.clear (); return c / 100 == 2 || refuse (c); }
bool Ftp::stat (const Str &rel, long long *size, long long *time)
{
	int c = ask ("SIZE " + at (rel));
	if (c != 213) return refuse (c);
	*size = atoll (detail.c_str ());
	c = ask ("MDTM " + at (rel));
	if (!c) return false;
	*time = c == 213 ? stamp (detail.c_str ()) : 0;
	return true;
}

} // namespace ws
