//
// page.cpp -- mise en lignes et curseur (page.h)
//
#include "page.h"
#include <algorithm>

namespace ms {

void Page::set (const Str &t, size_t at)
{
	text = t;
	caret = anchor = std::min (at, text.size ());
	while (caret && caret < text.size () && ((unsigned char) text[caret] & 0xC0) == 0x80) caret--;
	anchor = caret;
	m_goalX = -1;
	layout ();
}

// ---- styles d'un paragraphe : un octet de style par octet ----------------------------------------------------------------------
static void styles (const Str &s, std::vector<unsigned char> &st)
{
	st.assign (s.size (), 0);
	std::vector<std::pair<int, int> > marks;		// place, longueur
	for (size_t i = 0; i < s.size (); i++)
	{
		if (s[i] == '\\' && i + 1 < s.size () && (s[i + 1] == '*' || s[i + 1] == '\\')) { st[i] = PS_MARK; i++; continue; }
		if (s[i] != '*') continue;
		int n = i + 1 < s.size () && s[i + 1] == '*' ? 2 : 1;
		marks.push_back ({ (int) i, n });
		i += (size_t) n - 1;
	}
	int bold = -1, ital = -1;				// la marque ouverte
	for (size_t k = 0; k < marks.size (); k++)
	{
		int at = marks[k].first, n = marks[k].second, &open = n == 2 ? bold : ital;
		if (open < 0)
		{
			if (at + n < (int) s.size () && s[at + n] != ' ') open = (int) k;
			continue;
		}
		int a = marks[open].first;
		for (int i = a; i < at + n; i++) st[i] |= n == 2 ? PS_BOLD : PS_ITALIC;
		for (int i = 0; i < n; i++) { st[a + i] |= PS_MARK; st[at + i] |= PS_MARK; }
		open = -1;
	}
}

void Page::break_para (Para &p)
{
	const Str &s = p.s;
	std::vector<unsigned char> st;
	styles (s, st);
	int n = (int) s.size ();
	auto shown = [&] (int i) { return p.marks || !(st[i] & PS_MARK); };
	// la largeur de [a, b[, bout de style par bout de style
	auto wide = [&] (int a, int b)
	{
		int w = 0;
		while (a < b)
		{
			int e = a + 1;
			while (e < b && st[e] == st[a]) e++;
			if (shown (a)) w += measure (s.c_str () + a, e - a, st[a]);
			a = e;
		}
		return w;
	};
	p.rows.clear ();
	int a = 0;
	do
	{
		Row r;
		r.a = a;
		r.x = p.rows.empty () && !p.first ? indent : 0;
		int room = width - r.x, e = a, w = 0;
		while (e < n)
		{
			int k = e;
			while (k < n && s[k] != ' ') k++;		// un mot...
			int q = k;
			while (q < n && s[q] == ' ') q++;		// ... et ses espaces
			int ww = wide (e, k);
			if (w + ww > room)
			{
				if (e > a) break;
				// un mot plus long que la ligne : coupe la ou elle finit
				int c = e;
				while (c < k) { int c2 = (int) utf8_next (s, (size_t) c); if (c > e && wide (e, c2) > room) break; c = c2; }
				if (c < k) { e = c; break; }
			}
			w += ww + wide (k, q);
			e = q;
		}
		r.b = e;
		int x = r.x;
		for (int i = a; i < e; )
		{
			int j = i + 1;
			while (j < e && st[j] == st[i]) j++;
			int sw = shown (i) ? measure (s.c_str () + i, j - i, st[i]) : 0;
			r.spans.push_back ({ i, j, x, sw, st[i] });
			x += sw;
			i = j;
		}
		p.rows.push_back (r);
		a = e;
	}
	while (a < n);
}

void Page::layout ()
{
	caret = std::min (caret, text.size ());
	anchor = std::min (anchor, text.size ());
	std::vector<Para> old;
	old.swap (paras);
	if (m_width != width) { old.clear (); m_width = width; }
	size_t at = 0, i = 0;
	std::vector<Str> v = split (text, '\n');
	size_t shift = old.size () > v.size () ? old.size () - v.size () : 0, grow = v.size () > old.size () ? v.size () - old.size () : 0;
	int row = 0;
	size_t lo = from (), hi = to ();
	for (; i < v.size (); i++)
	{
		size_t e = at + v[i].size ();
		bool marks = lo <= e && hi >= at, first = i == 0;
		Para p;
		bool found = false;
		// le meme paragraphe, a son ancien rang, compte depuis le debut ou depuis la fin
		for (size_t k : { i, i + shift, i >= grow ? i - grow : i })
			if (!found && k < old.size () && !old[k].rows.empty () && old[k].marks == marks && old[k].first == first && old[k].s == v[i]) { p = std::move (old[k]); old[k].rows.clear (); found = true; }
		if (!found) { p.s = v[i]; p.marks = marks; p.first = first; break_para (p); }
		p.at = at;
		p.row = row;
		row += (int) p.rows.size ();
		paras.push_back (std::move (p));
		at = e + 1;
	}
}
int Page::rows () const { return paras.empty () ? 1 : paras.back ().row + (int) paras.back ().rows.size (); }

// ---- places ---------------------------------------------------------------------------------------------------------------------
const Para *Page::para_of (size_t at) const
{
	size_t a = 0, b = paras.size ();
	while (b - a > 1) { size_t m = (a + b) / 2; if (paras[m].at <= at) a = m; else b = m; }
	return &paras[a];
}
int Page::span_x (const Para &p, const Row &r, int at) const
{
	int x = r.x;
	for (const Span &s : r.spans)
	{
		if (at <= s.a) return s.x;
		if (at < s.b) return s.w ? s.x + measure (p.s.c_str () + s.a, at - s.a, s.style) : s.x;
		x = s.x + s.w;
	}
	return x;
}
void Page::where (size_t at, int *x, int *row) const
{
	*x = *row = 0;
	if (paras.empty ()) return;
	const Para *p = para_of (at);
	int k = (int) (at - p->at);
	size_t r = 0;
	while (r + 1 < p->rows.size () && k >= p->rows[r].b) r++;
	*row = p->row + (int) r;
	*x = span_x (*p, p->rows[r], k);
}
size_t Page::hit (int x, int row) const
{
	if (paras.empty () || row < 0) return 0;
	if (row >= rows ()) return text.size ();
	size_t a = 0, b = paras.size ();
	while (b - a > 1) { size_t m = (a + b) / 2; if (paras[m].row <= row) a = m; else b = m; }
	const Para &p = paras[a];
	const Row &r = p.rows[(size_t) (row - p.row)];
	bool last = row - p.row + 1 == (int) p.rows.size ();
	int e = r.b;
	if (!last && e > r.a) e = (int) utf8_prev (p.s, (size_t) e);	// (apres l'espace de fin, ce serait la ligne suivante)
	int best = r.a, bd = 1 << 30;
	for (int i = r.a; ; i = (int) utf8_next (p.s, (size_t) i))
	{
		int d = span_x (p, r, i) - x;
		if (d < 0) d = -d;
		if (d <= bd) { bd = d; best = i; }
		if (i >= e) break;
	}
	return p.at + (size_t) best;
}
void Page::range (size_t a, size_t b, int row, int *x0, int *x1) const
{
	*x0 = *x1 = 0;
	size_t lo = 0, hi = paras.size ();
	if (!hi || a >= b) return;
	while (hi - lo > 1) { size_t m = (lo + hi) / 2; if (paras[m].row <= row) lo = m; else hi = m; }
	const Para &p = paras[lo];
	const Row &r = p.rows[(size_t) (row - p.row)];
	size_t ra = p.at + (size_t) r.a, rb = p.at + (size_t) r.b;
	bool last = row - p.row + 1 == (int) p.rows.size ();
	if (b <= ra || a > rb || (a == rb && !last)) return;
	*x0 = a <= ra ? (r.a ? 0 : r.x) : span_x (p, r, (int) (a - p.at));
	*x1 = b >= rb ? span_x (p, r, r.b) : span_x (p, r, (int) (b - p.at));
	if (last && b > rb) *x1 += 8;				// (le retour a la ligne est pris aussi)
}

// ---- deplacements -----------------------------------------------------------------------------------------------------------------
void Page::go (size_t at, bool select)
{
	caret = std::min (at, text.size ());
	if (!select) anchor = caret;
	m_goalX = -1;
	layout ();
}
static bool space (char c) { return c == ' ' || c == '\n'; }
size_t Page::word_left (size_t at) const
{
	while (at && space (text[at - 1])) at--;
	while (at && !space (text[at - 1])) at--;
	return at;
}
size_t Page::word_right (size_t at) const
{
	while (at < text.size () && !space (text[at])) at++;
	while (at < text.size () && space (text[at])) at++;
	return at;
}
void Page::left (bool word, bool select)
{
	if (selected () && !select && !word) { go (from (), false); return; }
	go (word ? word_left (caret) : utf8_prev (text, caret), select);
}
void Page::right (bool word, bool select)
{
	if (selected () && !select && !word) { go (to (), false); return; }
	go (word ? word_right (caret) : utf8_next (text, caret), select);
}
void Page::vertical (int n, bool select)
{
	int x, row;
	where (caret, &x, &row);
	if (m_goalX >= 0) x = m_goalX;
	int to = row + n;
	size_t at = to < 0 ? 0 : to >= rows () ? text.size () : hit (x, to);
	go (at, select);
	m_goalX = x;
}
void Page::home (bool select) { int x, row; where (caret, &x, &row); go (hit (-1, row), select); }
void Page::end (bool select) { int x, row; where (caret, &x, &row); go (hit (1 << 28, row), select); }
void Page::word_at (size_t at)
{
	auto stop = [&] (size_t i)
	{
		unsigned char c = (unsigned char) text[i];
		if (c < 0x80) return !((c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z'));
		return c == 0xE2 || c == 0xC2;				// (apostrophe courbe, tirets, guillemets)
	};
	size_t a = at, b = at;
	while (a && !stop (utf8_prev (text, a))) a = utf8_prev (text, a);
	while (b < text.size () && !stop (b)) b = utf8_next (text, b);
	if (a == b) b = utf8_next (text, b);
	anchor = a; caret = b; m_goalX = -1;
	layout ();
}
void Page::para_at (size_t at)
{
	size_t a = at ? text.rfind ('\n', at - 1) : Str::npos, b = text.find ('\n', at);
	anchor = a == Str::npos ? 0 : a + 1;
	caret = b == Str::npos ? text.size () : b;
	m_goalX = -1;
	layout ();
}

// ---- changements --------------------------------------------------------------------------------------------------------------------
void Page::insert (const Str &s)
{
	size_t a = from ();
	text.replace (a, to () - a, s);
	caret = anchor = a + s.size ();
	m_goalX = -1;
	layout ();
}
bool Page::erase (bool forward, bool word)
{
	if (!selected ())
	{
		anchor = caret;
		caret = forward ? (word ? word_right (caret) : utf8_next (text, caret)) : (word ? word_left (caret) : utf8_prev (text, caret));
		if (caret == anchor) return false;
	}
	insert ("");
	return true;
}
void Page::toggle (const char *mark)
{
	Str m = mark;
	if (!selected ()) { insert (m + m); go (caret - m.size (), false); return; }
	size_t a = from (), b = to ();
	// (les espaces du bord restent dehors : « * mot* » ne serait pas de l'italique)
	while (a < b && text[a] == ' ') a++;
	while (b > a && text[b - 1] == ' ') b--;
	Str in = text.substr (a, b - a), out;
	size_t k = m.size ();
	auto star = [&] (size_t i) { return i < text.size () && text[i] == '*'; };
	bool around = a >= k && text.compare (a - k, k, m) == 0 && text.compare (b, k, m) == 0 && (k == 2 || !(a >= 2 && star (a - 2) && !(a >= 3 && star (a - 3))));
	if (around) { a -= k; b += k; out = in; }
	else if (in.size () >= 2 * k && in.compare (0, k, m) == 0 && in.compare (in.size () - k, k, m) == 0 && (k == 2 || in[1] != '*')) out = in.substr (k, in.size () - 2 * k);
	else
	{
		bool more = false;				// (chaque paragraphe a ses propres marques)
		for (const Str &l : split (in, '\n')) { out += Str (more ? "\n" : "") + (l.empty () ? l : m + l + m); more = true; }
	}
	anchor = a; caret = b;
	insert (out);
	anchor = a; caret = a + out.size ();
	layout ();
}

} // namespace ms
