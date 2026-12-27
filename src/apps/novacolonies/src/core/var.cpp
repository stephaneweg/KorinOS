// var.cpp -- le Var (voir var.h), son JSON et le formatage « % » de GDScript.
#include "var.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static const Var s_nil;
static const std::string s_empty;

Var Var::array (std::initializer_list<Var> l)
{
	Var v;
	v.t = ARR;
	v.a_ = std::make_shared<Array> (l);
	return v;
}

Var Var::array_of (Array &&a)
{
	Var v;
	v.t = ARR;
	v.a_ = std::make_shared<Array> (std::move (a));
	return v;
}

Var Var::dict ()
{
	Var v;
	v.t = DICT;
	v.d_ = std::make_shared<Dict> ();
	return v;
}

Var Var::dict (std::initializer_list<std::pair<const char *, Var>> l)
{
	Var v = dict ();
	for (auto &p : l)
		v.d_->slot (Var (p.first)) = p.second;
	return v;
}

double Var::f () const
{
	switch (t)
	{
	case BOOL:
	case INT: return (double) i_;
	case FLOAT: return f_;
	case STR: return s_ ? atof (s_->c_str ()) : 0.0;
	default: return 0.0;
	}
}

int64_t Var::i () const
{
	switch (t)
	{
	case BOOL:
	case INT: return i_;
	case FLOAT: return std::isfinite (f_) ? (int64_t) f_ : 0;
	case STR: return s_ ? atoll (s_->c_str ()) : 0;
	default: return 0;
	}
}

static std::string float_str (double v)
{
	// comme str() de Godot 4 : « 1.0 », « 0.25 », « 1e+20 »
	if (std::isnan (v)) return "nan";
	if (std::isinf (v)) return v < 0 ? "-inf" : "inf";
	char b[64];
	snprintf (b, sizeof b, "%.14g", v);
	if (!strpbrk (b, ".eEn")) strcat (b, ".0");
	return b;
}

std::string Var::s () const
{
	switch (t)
	{
	case NIL: return "<null>";
	case BOOL: return i_ ? "true" : "false";
	case INT: return std::to_string (i_);
	case FLOAT: return float_str (f_);
	case STR: return s_ ? *s_ : s_empty;
	default: return json_stringify (*this);
	}
}

const std::string &Var::sref () const
{
	return t == STR && s_ ? *s_ : s_empty;
}

bool Var::b () const
{
	switch (t)
	{
	case BOOL:
	case INT: return i_ != 0;
	case FLOAT: return f_ != 0.0;
	case STR: return s_ && !s_->empty ();
	case ARR: return a_ && !a_->empty ();
	case DICT: return d_ && !d_->items.empty ();
	default: return false;
	}
}

int Var::size () const
{
	if (t == ARR) return (int) a_->size ();
	if (t == DICT) return (int) d_->items.size ();
	if (t == STR) return (int) s_->size ();
	return 0;
}

Array &Var::arr () &
{
	if (t != ARR)
	{
		t = ARR;
		a_ = std::make_shared<Array> ();
	}
	return *a_;
}

Array Var::arr () && { return t == ARR ? *a_ : Array (); }

const Array &Var::arr () const &
{
	static const Array empty;
	return t == ARR ? *a_ : empty;
}

Dict &Var::dct () &
{
	if (t != DICT)
	{
		t = DICT;
		d_ = std::make_shared<Dict> ();
	}
	return *d_;
}

Dict Var::dct () && { return t == DICT ? *d_ : Dict (); }

const Dict &Var::dct () const &
{
	static const Dict empty;
	return t == DICT ? *d_ : empty;
}

Var &Var::operator[] (const Var &k)
{
	if (t == ARR) return (*this)[(int) k.i ()];
	return dct ().slot (k);
}

Var &Var::operator[] (int idx)
{
	if (t == DICT) return d_->slot (Var (idx));
	Array &a = arr ();
	if (idx < 0) idx += (int) a.size ();
	if (idx < 0 || idx >= (int) a.size ())
	{
		static Var junk;
		junk = Var ();
		fprintf (stderr, "Var : indice %d hors du tableau (%d)\n", idx, (int) a.size ());
		return junk;
	}
	return a[idx];
}

const Var &Var::at (const Var &k) const
{
	if (t == ARR) return at ((int) k.i ());
	if (t != DICT) return s_nil;
	int n = d_->find (k);
	return n < 0 ? s_nil : d_->items[n].second;
}

const Var &Var::at (int idx) const
{
	if (t == DICT) return at (Var (idx));
	if (t != ARR) return s_nil;
	if (idx < 0) idx += (int) a_->size ();
	if (idx < 0 || idx >= (int) a_->size ()) return s_nil;
	return (*a_)[idx];
}

const Var &Var::at (const char *k) const
{
	if (t != DICT) return s_nil;
	std::string key = "s";
	key += k;
	auto it = d_->index.find (key);
	return it == d_->index.end () ? s_nil : d_->items[it->second].second;
}

bool Var::has (const char *k) const
{
	if (t != DICT) return t == ARR ? find (Var (k)) >= 0 : false;
	std::string key = "s";
	key += k;
	return d_->index.count (key) != 0;
}

Var Var::get (const Var &k, const Var &def) const
{
	if (t != DICT) return def;
	int n = d_->find (k);
	return n < 0 ? def : d_->items[n].second;
}

bool Var::has (const Var &k) const
{
	if (t == DICT) return d_->find (k) >= 0;
	if (t == ARR) return find (k) >= 0;
	if (t == STR && k.t == STR) return s_->find (*k.s_) != std::string::npos;
	return false;
}

bool Var::erase (const Var &k)
{
	if (t == DICT) return d_->erase (k);
	if (t == ARR)
	{
		int n = find (k);
		if (n >= 0) a_->erase (a_->begin () + n);
		return n >= 0;
	}
	return false;
}

bool Var::erase_ref (const Var &v)
{
	if (t != ARR) return false;
	for (size_t n = 0; n < a_->size (); n++)
		if ((*a_)[n].same_ref (v))
		{
			a_->erase (a_->begin () + n);
			return true;
		}
	return false;
}

void Var::append (const Var &v) { arr ().push_back (v); }
void Var::push_front (const Var &v) { Array &a = arr (); a.insert (a.begin (), v); }

Var Var::pop_back ()
{
	Array &a = arr ();
	if (a.empty ()) return Var ();
	Var v = a.back ();
	a.pop_back ();
	return v;
}

Var Var::pop_front ()
{
	Array &a = arr ();
	if (a.empty ()) return Var ();
	Var v = a.front ();
	a.erase (a.begin ());
	return v;
}

void Var::remove_at (int idx)
{
	Array &a = arr ();
	if (idx >= 0 && idx < (int) a.size ()) a.erase (a.begin () + idx);
}

void Var::insert (int idx, const Var &v)
{
	Array &a = arr ();
	if (idx < 0) idx = 0;
	if (idx > (int) a.size ()) idx = (int) a.size ();
	a.insert (a.begin () + idx, v);
}

void Var::clear ()
{
	if (t == ARR) a_->clear ();
	else if (t == DICT) { d_->items.clear (); d_->index.clear (); }
}

int Var::find (const Var &v) const
{
	if (t != ARR) return -1;
	for (size_t n = 0; n < a_->size (); n++)
		if ((*a_)[n] == v) return (int) n;
	return -1;
}

Array Var::keys () const
{
	Array out;
	if (t == DICT)
		for (auto &p : d_->items) out.push_back (p.first);
	return out;
}

Array Var::values () const
{
	if (t == ARR) return *a_;
	Array out;
	if (t == DICT)
		for (auto &p : d_->items) out.push_back (p.second);
	return out;
}

Var Var::duplicate (bool deep) const
{
	if (t == ARR)
	{
		Array a;
		a.reserve (a_->size ());
		for (auto &v : *a_) a.push_back (deep ? v.duplicate (true) : v);
		return array_of (std::move (a));
	}
	if (t == DICT)
	{
		Var out = dict ();
		for (auto &p : d_->items) out.d_->slot (p.first) = deep ? p.second.duplicate (true) : p.second;
		return out;
	}
	return *this;
}

void Var::merge (const Var &o, bool overwrite)
{
	if (o.t != DICT) return;
	for (auto &p : o.d_->items)
		if (overwrite || !has (p.first)) (*this)[p.first] = p.second;
}

bool Var::same_ref (const Var &o) const
{
	if (t != o.t) return false;
	if (t == ARR) return a_ == o.a_;
	if (t == DICT) return d_ == o.d_;
	return *this == o;
}

bool Var::operator== (const Var &o) const
{
	if (is_num () && o.is_num ())
	{
		if ((t == FLOAT) || (o.t == FLOAT)) return f () == o.f ();
		return i_ == o.i_;
	}
	if (t != o.t) return false;
	switch (t)
	{
	case NIL: return true;
	case STR: return *s_ == *o.s_;
	case ARR:
		if (a_ == o.a_) return true;
		if (a_->size () != o.a_->size ()) return false;
		for (size_t n = 0; n < a_->size (); n++)
			if (!((*a_)[n] == (*o.a_)[n])) return false;
		return true;
	case DICT:
		if (d_ == o.d_) return true;
		if (d_->items.size () != o.d_->items.size ()) return false;
		for (auto &p : d_->items)
			if (!o.has (p.first) || !(o.at (p.first) == p.second)) return false;
		return true;
	default: return false;
	}
}

bool Var::operator< (const Var &o) const
{
	if (is_num () && o.is_num ()) return f () < o.f ();
	if (t == STR && o.t == STR) return *s_ < *o.s_;
	return t < o.t;
}

Var &Var::operator+= (double v)
{
	*this = Var (f () + v);
	return *this;
}

Var &Var::operator-= (double v)
{
	*this = Var (f () - v);
	return *this;
}

Var &Var::operator+= (int v)
{
	if (t == FLOAT) f_ += v;
	else *this = Var ((int64_t) (i () + v));
	return *this;
}

Var &Var::operator+= (const Var &v)
{
	*this = *this + v;
	return *this;
}

Var operator+ (const Var &a, const Var &b)
{
	if (a.t == Var::STR || b.t == Var::STR) return Var (a.s () + b.s ());
	if (a.t == Var::ARR && b.t == Var::ARR)
	{
		Array out = a.arr ();
		out.insert (out.end (), b.arr ().begin (), b.arr ().end ());
		return Var::array_of (std::move (out));
	}
	if (a.t == Var::FLOAT || b.t == Var::FLOAT) return Var (a.f () + b.f ());
	return Var ((int64_t) (a.i () + b.i ()));
}

// ---------------------------------------------------------------- Dict

std::string Dict::key_of (const Var &k)
{
	switch (k.t)
	{
	case Var::STR: return "s" + *k.s_;
	case Var::INT:
	case Var::BOOL: return "i" + std::to_string (k.i_);
	case Var::FLOAT:
		if (k.f_ == std::floor (k.f_) && std::fabs (k.f_) < 1e15) return "i" + std::to_string ((int64_t) k.f_);
		return "f" + float_str (k.f_);
	default: return "x" + json_stringify (k);
	}
}

int Dict::find (const Var &k) const
{
	auto it = index.find (key_of (k));
	return it == index.end () ? -1 : it->second;
}

Var &Dict::slot (const Var &k)
{
	std::string key = key_of (k);
	auto it = index.find (key);
	if (it != index.end ()) return items[it->second].second;
	index[key] = (int) items.size ();
	items.emplace_back (k, Var ());
	return items.back ().second;
}

bool Dict::erase (const Var &k)
{
	int n = find (k);
	if (n < 0) return false;
	items.erase (items.begin () + n);
	rebuild ();
	return true;
}

void Dict::rebuild ()
{
	index.clear ();
	for (size_t n = 0; n < items.size (); n++) index[key_of (items[n].first)] = (int) n;
}

// ---------------------------------------------------------------- JSON

static void json_str (std::string &o, const std::string &s)
{
	o += '"';
	for (unsigned char c : s)
	{
		switch (c)
		{
		case '"': o += "\\\""; break;
		case '\\': o += "\\\\"; break;
		case '\n': o += "\\n"; break;
		case '\r': o += "\\r"; break;
		case '\t': o += "\\t"; break;
		default:
			if (c < 0x20)
			{
				char b[8];
				snprintf (b, sizeof b, "\\u%04x", c);
				o += b;
			}
			else o += (char) c;
		}
	}
	o += '"';
}

static void json_out (std::string &o, const Var &v, const std::string &ind, int depth)
{
	auto nl = [&] (int d) {
		if (ind.empty ()) return;
		o += '\n';
		for (int n = 0; n < d; n++) o += ind;
	};
	switch (v.t)
	{
	case Var::NIL: o += "null"; break;
	case Var::BOOL: o += v.i_ ? "true" : "false"; break;
	case Var::INT: o += std::to_string (v.i_); break;
	case Var::FLOAT:
	{
		if (!std::isfinite (v.f_)) { o += "0"; break; }
		char b[64];
		snprintf (b, sizeof b, "%.17g", v.f_);
		// un réel entier s'écrit « 60.0 » ; sinon le plus court qui relit la même valeur
		if (v.f_ == std::floor (v.f_) && std::fabs (v.f_) < 1e15)
		{
			snprintf (b, sizeof b, "%.1f", v.f_);
			o += b;
			break;
		}
		for (int p = 1; p <= 17; p++)
		{
			char t[64];
			snprintf (t, sizeof t, "%.*g", p, v.f_);
			if (strtod (t, nullptr) == v.f_) { strcpy (b, t); break; }
		}
		if (!strpbrk (b, ".eE")) strcat (b, ".0");
		o += b;
		break;
	}
	case Var::STR: json_str (o, *v.s_); break;
	case Var::ARR:
		o += '[';
		for (size_t n = 0; n < v.a_->size (); n++)
		{
			if (n) o += ',';
			nl (depth + 1);
			json_out (o, (*v.a_)[n], ind, depth + 1);
		}
		if (!v.a_->empty ()) nl (depth);
		o += ']';
		break;
	case Var::DICT:
		o += '{';
		for (size_t n = 0; n < v.d_->items.size (); n++)
		{
			if (n) o += ',';
			nl (depth + 1);
			json_str (o, v.d_->items[n].first.s ());
			o += ind.empty () ? ":" : ": ";
			json_out (o, v.d_->items[n].second, ind, depth + 1);
		}
		if (!v.d_->items.empty ()) nl (depth);
		o += '}';
		break;
	}
}

std::string json_stringify (const Var &v, const std::string &indent)
{
	std::string o;
	json_out (o, v, indent, 0);
	return o;
}

namespace {
struct JP
{
	const char *p, *e;
	bool ok = true;
	void ws () { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }
	static void put_utf8 (std::string &o, unsigned c)
	{
		if (c < 0x80) o += (char) c;
		else if (c < 0x800) { o += (char) (0xC0 | (c >> 6)); o += (char) (0x80 | (c & 63)); }
		else if (c < 0x10000) { o += (char) (0xE0 | (c >> 12)); o += (char) (0x80 | ((c >> 6) & 63)); o += (char) (0x80 | (c & 63)); }
		else { o += (char) (0xF0 | (c >> 18)); o += (char) (0x80 | ((c >> 12) & 63)); o += (char) (0x80 | ((c >> 6) & 63)); o += (char) (0x80 | (c & 63)); }
	}
	std::string str ()
	{
		std::string o;
		p++;
		while (p < e && *p != '"')
		{
			if (*p == '\\' && p + 1 < e)
			{
				p++;
				switch (*p)
				{
				case 'n': o += '\n'; break;
				case 't': o += '\t'; break;
				case 'r': o += '\r'; break;
				case 'b': o += '\b'; break;
				case 'f': o += '\f'; break;
				case 'u':
				{
					unsigned c = (unsigned) strtoul (std::string (p + 1, std::min (p + 5, e)).c_str (), nullptr, 16);
					p += 4;
					if (c >= 0xD800 && c < 0xDC00 && p + 6 < e && p[1] == '\\' && p[2] == 'u')
					{
						unsigned c2 = (unsigned) strtoul (std::string (p + 3, p + 7).c_str (), nullptr, 16);
						c = 0x10000 + ((c - 0xD800) << 10) + (c2 - 0xDC00);
						p += 6;
					}
					put_utf8 (o, c);
					break;
				}
				default: o += *p;
				}
				p++;
			}
			else o += *p++;
		}
		if (p < e) p++;
		else ok = false;
		return o;
	}
	Var val ()
	{
		ws ();
		if (p >= e) { ok = false; return Var (); }
		if (*p == '{')
		{
			Var d = Var::dict ();
			p++;
			ws ();
			if (p < e && *p == '}') { p++; return d; }
			while (ok && p < e)
			{
				ws ();
				if (*p != '"') { ok = false; break; }
				std::string k = str ();
				ws ();
				if (p >= e || *p != ':') { ok = false; break; }
				p++;
				d[Var (k)] = val ();
				ws ();
				if (p < e && *p == ',') { p++; continue; }
				if (p < e && *p == '}') { p++; break; }
				ok = false;
			}
			return d;
		}
		if (*p == '[')
		{
			Var a = Var::array ();
			p++;
			ws ();
			if (p < e && *p == ']') { p++; return a; }
			while (ok && p < e)
			{
				a.append (val ());
				ws ();
				if (p < e && *p == ',') { p++; continue; }
				if (p < e && *p == ']') { p++; break; }
				ok = false;
			}
			return a;
		}
		if (*p == '"') return Var (str ());
		if (!strncmp (p, "true", 4)) { p += 4; return Var (true); }
		if (!strncmp (p, "false", 5)) { p += 5; return Var (false); }
		if (!strncmp (p, "null", 4)) { p += 4; return Var (); }
		const char *s = p;
		bool flt = false;
		if (p < e && (*p == '-' || *p == '+')) p++;
		while (p < e && ((*p >= '0' && *p <= '9') || *p == '.' || *p == 'e' || *p == 'E' || *p == '-' || *p == '+'))
		{
			if (*p == '.' || *p == 'e' || *p == 'E') flt = true;
			p++;
		}
		if (p == s) { ok = false; p++; return Var (); }
		std::string n (s, p);
		if (flt) return Var (strtod (n.c_str (), nullptr));
		return Var ((int64_t) strtoll (n.c_str (), nullptr, 10));
	}
};
}

Var json_parse (const std::string &text, bool *ok)
{
	JP j { text.data (), text.data () + text.size () };
	Var v = j.val ();
	if (ok) *ok = j.ok;
	return v;
}

// ---------------------------------------------------------------- formatage

std::string fmt_arr (const std::string &f, const Array &args)
{
	std::string o;
	size_t ai = 0;
	for (size_t n = 0; n < f.size (); n++)
	{
		char c = f[n];
		if (c != '%' || n + 1 >= f.size ()) { o += c; continue; }
		if (f[n + 1] == '%') { o += '%'; n++; continue; }
		size_t m = n + 1;
		std::string spec = "%";
		while (m < f.size () && strchr ("-+ 0#.123456789", f[m])) spec += f[m++];
		if (m >= f.size ()) { o += f.substr (n); break; }
		char conv = f[m];
		Var a = ai < args.size () ? args[ai++] : Var ();
		char b[512];
		switch (conv)
		{
		case 'd':
		case 'i':
			snprintf (b, sizeof b, (spec + "lld").c_str (), (long long) (a.t == Var::FLOAT ? (int64_t) a.f () : a.i ()));
			break;
		case 'x':
		case 'X':
			snprintf (b, sizeof b, (spec + "ll" + conv).c_str (), (long long) a.i ());
			break;
		case 'f':
		case 'e':
		case 'g':
			if (spec == "%" && conv == 'f') spec = "%.6";
			snprintf (b, sizeof b, (spec + conv).c_str (), a.f ());
			break;
		case 'c':
			snprintf (b, sizeof b, "%c", (char) a.i ());
			break;
		case 's':
		default:
		{
			std::string s = a.s ();
			if (spec == "%") { o += s; n = m; continue; }
			snprintf (b, sizeof b, (spec + "s").c_str (), s.c_str ());
			break;
		}
		}
		o += b;
		n = m;
	}
	return o;
}

std::string fmt (const std::string &f, std::initializer_list<Var> args)
{
	return fmt_arr (f, Array (args));
}

std::string join (const Array &parts, const std::string &sep)
{
	std::string o;
	for (size_t n = 0; n < parts.size (); n++)
	{
		if (n) o += sep;
		o += parts[n].s ();
	}
	return o;
}

std::string join (const std::vector<std::string> &parts, const std::string &sep)
{
	std::string o;
	for (size_t n = 0; n < parts.size (); n++)
	{
		if (n) o += sep;
		o += parts[n];
	}
	return o;
}

std::vector<std::string> split (const std::string &s, const std::string &sep)
{
	std::vector<std::string> out;
	size_t p = 0;
	for (;;)
	{
		size_t q = s.find (sep, p);
		if (q == std::string::npos) { out.push_back (s.substr (p)); break; }
		out.push_back (s.substr (p, q - p));
		p = q + sep.size ();
	}
	return out;
}

std::string replace_all (std::string s, const std::string &from, const std::string &to)
{
	if (from.empty ()) return s;
	size_t p = 0;
	while ((p = s.find (from, p)) != std::string::npos)
	{
		s.replace (p, from.size (), to);
		p += to.size ();
	}
	return s;
}

std::string to_upper (const std::string &s)
{
	// ASCII et les lettres accentuées courantes du français et du néerlandais (UTF-8 sur 2 octets, C3 xx)
	std::string o;
	for (size_t n = 0; n < s.size (); n++)
	{
		unsigned char c = (unsigned char) s[n];
		if (c >= 'a' && c <= 'z') o += (char) (c - 32);
		else if (c == 0xC3 && n + 1 < s.size ())
		{
			unsigned char d = (unsigned char) s[n + 1];
			if (d >= 0xA0 && d <= 0xBE && d != 0xB7) d -= 0x20;
			o += (char) c;
			o += (char) d;
			n++;
		}
		else if (c == 0xC5 && n + 1 < s.size () && (unsigned char) s[n + 1] == 0x93) { o += "\xC5\x92"; n++; }
		else o += (char) c;
	}
	return o;
}

std::string strip (const std::string &s)
{
	size_t a = s.find_first_not_of (" \t\r\n");
	if (a == std::string::npos) return "";
	size_t b = s.find_last_not_of (" \t\r\n");
	return s.substr (a, b - a + 1);
}

bool starts_with (const std::string &s, const std::string &p) { return s.compare (0, p.size (), p) == 0; }
bool ends_with (const std::string &s, const std::string &p)
{
	return s.size () >= p.size () && s.compare (s.size () - p.size (), p.size (), p) == 0;
}

int utf8_len (const std::string &s)
{
	int n = 0;
	for (unsigned char c : s)
		if ((c & 0xC0) != 0x80) n++;
	return n;
}

std::string utf8_substr (const std::string &s, int from, int len)
{
	size_t a = 0;
	int k = 0;
	while (a < s.size () && k < from)
	{
		a++;
		while (a < s.size () && ((unsigned char) s[a] & 0xC0) == 0x80) a++;
		k++;
	}
	if (len < 0) return s.substr (a);
	size_t b = a;
	k = 0;
	while (b < s.size () && k < len)
	{
		b++;
		while (b < s.size () && ((unsigned char) s[b] & 0xC0) == 0x80) b++;
		k++;
	}
	return s.substr (a, b - a);
}
