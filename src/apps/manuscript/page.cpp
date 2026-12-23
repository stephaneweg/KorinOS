//
// page.cpp -- mise en lignes et curseur (page.h)
//
#include "page.h"
#include <algorithm>
#include <ctype.h>

namespace ms {

// ---- paragraphes ------------------------------------------------------------------------------------------------------------------
size_t Page::para_no (size_t at) const { return (size_t) std::count (text.begin (), text.begin () + (long) std::min (at, text.size ()), '\n'); }
void Page::bounds (size_t p, size_t *a, size_t *b) const
{
	*a = 0;
	while (p--) *a = text.find ('\n', *a) + 1;
	*b = std::min (text.find ('\n', *a), text.size ());
}
void Page::chosen (size_t *a, size_t *b) const { *a = para_no (from ()); *b = para_no (to ()); }

void Page::set (const Str &t, size_t at)
{
	text.clear (); m_st.clear (); m_blocks.clear ();
	std::vector<int> in;						// les espaces des niveaux ouverts
	for (const Str &src : split (t, '\n'))
	{
		Shape l;
		parse_line (src, l);
		Block b;
		b.kind = l.kind; b.src = src; b.dirty = false;
		if (l.kind == BK_HEAD) b.level = l.num;
		if (l.kind == BK_NUMBER) b.start = l.num;
		if (l.kind == BK_QUOTE) b.depth = std::min (l.depth, (int) MAX_DEPTH);
		if (is_list (l.kind))
		{
			while (in.size () && in.back () > l.indent) in.pop_back ();
			if (in.empty () || in.back () < l.indent) in.push_back (l.indent);
			b.depth = std::min ((int) in.size () - 1, (int) MAX_DEPTH);
		}
		else in.clear ();
		if (m_blocks.size ()) { text += '\n'; m_st += '\0'; }
		text += l.s; m_st += l.st;
		m_blocks.push_back (b);
	}
	number (true);
	finish ();
	caret = anchor = at_md (std::min (at, md.size ()));
	while (caret && caret < text.size () && ((unsigned char) text[caret] & 0xC0) == 0x80) caret--;
	anchor = caret;
	m_goalX = m_pen = -1;
	layout ();
}
void Page::number (bool loaded)						// les numeros des listes
{
	int n[MAX_DEPTH + 1] = { 0 };
	for (Block &b : m_blocks)
	{
		b.num = 0;
		if (!is_list (b.kind)) { for (int &x : n) x = 0; continue; }
		for (int d = b.depth + 1; d <= MAX_DEPTH; d++) n[d] = 0;
		if (b.kind == BK_BULLET) { n[b.depth] = 0; continue; }
		if (loaded && n[b.depth]) b.start = 0;			// (seul le premier dit d'ou l'on part)
		n[b.depth] = b.num = n[b.depth] ? n[b.depth] + 1 : std::max (b.start, 1);
	}
}
void Page::finish ()
{
	// une liste touchee, ou voisine : ses niveaux se suivent, ses numeros sont refaits
	const size_t n = m_blocks.size ();
	std::vector<std::pair<size_t, size_t> > lists;
	for (size_t i = 0; i < n; )
	{
		if (!is_list (m_blocks[i].kind)) { i++; continue; }
		size_t e = i;
		while (e < n && is_list (m_blocks[e].kind)) e++;
		bool d = false;
		for (size_t k = i ? i - 1 : 0; k <= e && k < n; k++) d = d || m_blocks[k].dirty;
		if (d) lists.push_back ({ i, e });
		i = e;
	}
	for (auto &r : lists) for (size_t k = r.first; k < r.second; k++)
	{
		int most = k == r.first ? 0 : m_blocks[k - 1].depth + 1;
		if (m_blocks[k].depth > most) { m_blocks[k].depth = most; m_blocks[k].dirty = true; }
	}
	number (false);
	for (auto &r : lists) for (size_t k = r.first; k < r.second; k++)
	{
		if (m_blocks[k].dirty) continue;
		Shape l;
		parse_line (m_blocks[k].src, l);
		if (l.indent != m_blocks[k].depth * 4 || (l.kind == BK_NUMBER && l.num != m_blocks[k].num)) m_blocks[k].dirty = true;
	}
	md.clear ();
	m_mdAt.clear ();
	size_t a = 0;
	for (size_t i = 0; i < n; i++)
	{
		Block &b = m_blocks[i];
		size_t e = std::min (text.find ('\n', a), text.size ());
		if (b.dirty)
		{
			Str s = text.substr (a, e - a), st = m_st.substr (a, e - a);
			even_spaces (s, st);
			m_st.replace (a, e - a, st);
			b.src = write_line (b.kind, b.depth, b.kind == BK_HEAD ? b.level : b.num, s, st);
			b.dirty = false;
		}
		if (i) md += '\n';
		m_mdAt.push_back (md.size ());
		md += b.src;
		a = e + 1;
	}
	layout ();
}
size_t Page::md_at (size_t at, bool end) const
{
	size_t p = para_no (at), a, b;
	bounds (p, &a, &b);
	Shape l;
	parse_line (m_blocks[p].src, l);
	size_t k = std::min (at, b) - a, r;
	if (l.s.empty ()) r = (size_t) l.start;
	else if (!k) r = (size_t) l.start;
	else if (k >= l.s.size ()) r = end ? m_blocks[p].src.size () : (size_t) l.b.back ();
	else
	{
		int x = l.st[k - 1], y = l.st[k];			// entre deux styles : les marques vont avec le passage
		r = (size_t) (end ? ((x & y) == y ? l.a[k] : l.b[k - 1]) : ((x & y) == x ? l.b[k - 1] : l.a[k]));
	}
	return m_mdAt[p] + r;
}
size_t Page::at_md (size_t m) const
{
	size_t p = (size_t) (std::upper_bound (m_mdAt.begin (), m_mdAt.end (), m) - m_mdAt.begin ()), a, b;
	if (!p) return 0;
	bounds (--p, &a, &b);
	Shape l;
	parse_line (m_blocks[p].src, l);
	int off = (int) (m - m_mdAt[p]);
	size_t k = 0;
	while (k < l.s.size () && l.b[k] <= off) k++;
	return a + k;
}
Str Page::selection_md () const
{
	if (!selected ()) return "";
	size_t a = md_at (from ()), b = md_at (to (), true);
	return b > a ? md.substr (a, b - a) : Str ();
}

void Page::break_para (Para &p)
{
	const Str &s = p.s;
	Str st = p.st;
	if (p.kind == BK_HEAD) for (char &c : st) c |= PS_HEAD;
	int n = (int) s.size ();
	p.x0 = is_list (p.kind) ? (p.depth + 1) * step : p.kind == BK_QUOTE ? p.depth * step : 0;
	if (p.x0 > width / 2) p.x0 = width / 2;
	// la largeur de [a, b[, bout de style par bout de style
	auto wide = [&] (int a, int b)
	{
		int w = 0;
		while (a < b)
		{
			int e = a + 1;
			while (e < b && st[e] == st[a]) e++;
			w += measure (s.c_str () + a, e - a, st[a]);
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
		r.x = p.x0 + (p.kind == BK_TEXT && p.rows.empty () && !p.first ? indent : 0);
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
			int sw = measure (s.c_str () + i, j - i, st[i]);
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
	size_t moved = old.size () > v.size () ? old.size () - v.size () : 0, grow = v.size () > old.size () ? v.size () - old.size () : 0;
	int row = 0;
	m_blocks.resize (std::max (v.size (), (size_t) 1));
	for (; i < v.size (); i++)
	{
		const Block &b = m_blocks[i];
		size_t e = at + v[i].size ();
		bool first = i == 0 || m_blocks[i - 1].kind == BK_HEAD || m_blocks[i - 1].kind == BK_RULE;
		Str st = m_st.substr (at, v[i].size ());
		Para p;
		bool found = false;
		// le meme paragraphe, a son ancien rang, compte depuis le debut ou depuis la fin
		for (size_t k : { i, i + moved, i >= grow ? i - grow : i })
			if (!found && k < old.size () && !old[k].rows.empty () && old[k].kind == b.kind && old[k].depth == b.depth && old[k].first == first && old[k].s == v[i] && old[k].st == st) { p = std::move (old[k]); old[k].rows.clear (); found = true; }
		if (!found) { p.s = v[i]; p.st = st; p.kind = b.kind; p.depth = b.depth; p.first = first; break_para (p); }
		p.num = b.num;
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
	*x0 = a <= ra ? r.x : span_x (p, r, (int) (a - p.at));
	*x1 = b >= rb ? span_x (p, r, r.b) : span_x (p, r, (int) (b - p.at));
	if (last && b > rb) *x1 += 8;				// (le retour a la ligne est pris aussi)
}

// ---- deplacements -----------------------------------------------------------------------------------------------------------------
void Page::go (size_t at, bool select)
{
	caret = std::min (at, text.size ());
	if (!select) anchor = caret;
	m_goalX = m_pen = -1;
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
	anchor = a; caret = b; m_goalX = m_pen = -1;
	layout ();
}
void Page::para_at (size_t at)
{
	size_t a = at ? text.rfind ('\n', at - 1) : Str::npos, b = text.find ('\n', at);
	anchor = a == Str::npos ? 0 : a + 1;
	caret = b == Str::npos ? text.size () : b;
	m_goalX = m_pen = -1;
	layout ();
}

// ---- changements --------------------------------------------------------------------------------------------------------------------
void Page::splice (size_t a, size_t b, const Str &s, const Str &st)	// (les paragraphes de plus sont comme le premier)
{
	size_t p = para_no (a), q = para_no (b), n = (size_t) std::count (s.begin (), s.end (), '\n');
	text.replace (a, b - a, s);
	m_st.replace (a, b - a, st);
	for (size_t i = 0; i < s.size (); i++) if (s[i] == '\n') m_st[a + i] = 0;
	Block &k = m_blocks[p];
	k.dirty = true;
	if (k.kind == BK_RULE && !s.empty ()) k.kind = BK_TEXT;
	Block more = k;
	more.start = 0;
	m_blocks.erase (m_blocks.begin () + (long) p + 1, m_blocks.begin () + (long) q + 1);
	m_blocks.insert (m_blocks.begin () + (long) p + 1, n, more);
	caret = anchor = a + s.size ();
	m_goalX = -1;
}
int Page::style_now () const
{
	if (selected ())
	{
		int st = 7;
		bool any = false;
		for (size_t i = from (); i < to (); i++) if (text[i] != ' ' && text[i] != '\n') { st &= m_st[i]; any = true; }
		return any ? st : 0;
	}
	if (m_pen >= 0) return m_pen;
	if (caret && text[caret - 1] != '\n') return m_st[caret - 1];
	return caret < text.size () ? m_st[caret] : 0;
}
int Page::kind_now () const
{
	size_t a, b;
	chosen (&a, &b);
	int k = m_blocks[a].kind;
	for (; a <= b; a++) if (m_blocks[a].kind != k) return -1;
	return k;
}
void Page::insert (const Str &s)
{
	int pen = selected () ? m_st[from ()] : style_now ();
	splice (from (), to (), s, Str (s.size (), (char) pen));
	finish ();
	m_pen = pen;						// (une espace tapee dans du gras, et l'on continue en gras)
}
void Page::paste (const Str &t)
{
	Str s, st;
	std::vector<Block> v;
	for (const Str &x : split (t, '\n'))
	{
		Shape l;
		parse_line (x, l);
		Block b;
		b.kind = l.kind; b.depth = std::min (is_list (l.kind) ? (l.indent + 2) / 4 : l.depth, (int) MAX_DEPTH); b.level = l.kind == BK_HEAD ? l.num : 0;
		if (v.size ()) { s += '\n'; st += '\0'; } else if (l.kind == BK_NUMBER) b.start = l.num;
		s += l.s; st += l.st;
		v.push_back (b);
	}
	size_t p = para_no (from ()), a, b;
	bounds (p, &a, &b);
	bool whole = from () == a && (v.size () > 1 || to () >= b);	// (un bout de texte prend la forme du paragraphe ou il arrive)
	splice (from (), to (), s, st);
	if (whole && (v[0].kind != BK_TEXT || v.size () > 1)) m_blocks[p] = v[0];
	for (size_t i = 1; i < v.size (); i++) m_blocks[p + i] = v[i];
	finish ();
	m_pen = -1;
}
Str Page::copy (bool markdown) const
{
	Str o;
	size_t p, q;
	if (!selected ()) return o;
	chosen (&p, &q);
	for (size_t i = p; i <= q; i++)
	{
		size_t a, b;
		bounds (i, &a, &b);
		const Block &k = m_blocks[i];
		bool whole = from () <= a && (p < q || to () >= b);
		a = std::max (a, from ()); b = std::min (b, to ());
		if (b < a) b = a;
		Str s = text.substr (a, b - a), st = m_st.substr (a, b - a);
		even_spaces (s, st);
		int kind = whole ? k.kind : (int) BK_TEXT;
		if (i > p) o += markdown ? "\n" : "\n\n";
		if (markdown) o += write_line (kind, k.depth, kind == BK_HEAD ? k.level : k.num, s, st);
		else o += (is_list (kind) ? Str ((size_t) k.depth * 4, ' ') + (kind == BK_NUMBER ? std::to_string (k.num) + ". " : Str ("- ")) : kind == BK_RULE ? Str ("***") : Str ()) + s;
	}
	return o;
}
void Page::enter ()
{
	size_t p = para_no (caret), a, b;
	bounds (p, &a, &b);
	Block &k = m_blocks[p];
	if (!selected () && a == b && (is_list (k.kind) || k.kind == BK_QUOTE)) { if (is_list (k.kind) && k.depth) shift (-1); else make (BK_TEXT); return; }	// (deux fois Entree : on en sort)
	int pen = style_now ();
	bool head = k.kind == BK_HEAD && to () >= b, rule = k.kind == BK_RULE, top = k.kind == BK_HEAD && to () == a && a < b;
	splice (from (), to (), "\n", Str (1, 0));
	if (rule) { m_blocks[p].kind = BK_RULE; m_blocks[p + 1].kind = BK_TEXT; }
	if (head) m_blocks[p + 1].kind = BK_TEXT;
	if (top) m_blocks[p].kind = BK_TEXT;
	finish ();
	m_pen = head ? 0 : pen;
}
bool Page::erase (bool forward, bool word)
{
	size_t p = para_no (caret), a, b;
	if (!selected ())
	{
		bounds (p, &a, &b);
		if (!forward && caret == a)
		{
			if (m_blocks[p].kind != BK_TEXT && (m_blocks[p].kind != BK_RULE || !p)) { make (BK_TEXT); return true; }
			if (p && m_blocks[p - 1].kind == BK_RULE) { m_blocks[p - 1].kind = BK_TEXT; m_blocks[p - 1].dirty = true; }
		}
		if (forward && caret == b && p + 1 < m_blocks.size () && m_blocks[p + 1].kind == BK_RULE) { m_blocks[p + 1].kind = BK_TEXT; m_blocks[p + 1].dirty = true; }
		anchor = caret;
		caret = forward ? (word ? word_right (caret) : utf8_next (text, caret)) : (word ? word_left (caret) : utf8_prev (text, caret));
		if (caret == anchor) { finish (); return false; }
	}
	size_t f = from (), t = to (), q = para_no (t);
	p = para_no (f);
	bounds (p, &a, &b);
	Block last = m_blocks[q];
	last.dirty = true;
	bool all = !f && t == text.size (), joins = q > p && f == a && (a == b || t < text.size ());	// (rien ne reste du premier : la forme du dernier)
	splice (f, t, "", "");
	if (all) m_blocks[0] = Block (); else if (joins) m_blocks[p] = last;
	finish ();
	m_pen = -1;
	return true;
}
bool Page::shortcut ()
{
	size_t p = para_no (caret), a, b;
	bounds (p, &a, &b);
	Str s = text.substr (a, caret - a);
	if (m_blocks[p].kind == BK_TEXT && s.size () > 1 && s.back () == ' ')
	{
		Shape l;
		parse_line (s, l);
		if (l.kind != BK_TEXT && l.kind != BK_RULE && l.s.empty () && !l.indent)
		{
			splice (a, caret, "", "");
			Block &k = m_blocks[p];
			k.kind = l.kind; k.depth = l.kind == BK_QUOTE ? l.depth : 0; k.level = HEAD_LEVEL; k.start = l.kind == BK_NUMBER ? l.num : 0;
			finish ();
			return true;
		}
	}
	for (int n : { 2, 1 })						// **mot**, ~~mot~~, *mot*
	{
		size_t k = (size_t) n;
		if (s.size () < 2 * k + 1) continue;
		char c = s.back ();
		if ((c != '*' && c != '~') || (c == '~' && n == 1) || s.compare (s.size () - k, k, Str (k, c)) != 0) continue;
		size_t e = s.size () - k, o = s.rfind (Str (k, c), e - 1);
		if (n == 1 && (s[e - 1] == '*' || (o != Str::npos && o && s[o - 1] == '*'))) continue;
		if (o == Str::npos || o + k >= e || s[o + k] == ' ' || s[e - 1] == ' ' || s[o + k] == c || s[e - 1] == c) continue;
		int bit = c == '~' ? PS_STRIKE : n == 2 ? PS_BOLD : PS_ITALIC, was = m_st[a + o];
		splice (a + e, a + e + k, "", "");
		splice (a + o, a + o + k, "", "");
		for (size_t i = a + o; i < a + e - k; i++) m_st[i] = (char) (m_st[i] | bit);
		caret = anchor = a + e - k;
		finish ();
		m_pen = was;
		return true;
	}
	return false;
}
bool Page::in_word () const
{
	auto letter = [&] (size_t i) { unsigned char c = (unsigned char) text[i]; return c >= 0x80 ? c != 0xE2 && c != 0xC2 : isalnum (c) != 0; };
	return !selected () && caret && caret < text.size () && letter (utf8_prev (text, caret)) && letter (caret);
}
void Page::toggle (int bit)
{
	if (in_word ())
	{
		size_t at = caret;
		word_at (at);
		toggle (bit);
		caret = anchor = at;
		return;
	}
	int st = style_now ();
	if (!selected ()) { m_pen = st ^ bit; return; }
	for (size_t i = from (); i < to (); i++) if (text[i] != '\n') m_st[i] = (char) (st & bit ? m_st[i] & ~bit : m_st[i] | bit);
	size_t a, b;
	for (chosen (&a, &b); a <= b; a++) m_blocks[a].dirty = true;
	finish ();
}
void Page::make (int kind)
{
	size_t a, b;
	if (kind_now () == kind) kind = BK_TEXT;
	for (chosen (&a, &b); a <= b; a++)
	{
		Block &k = m_blocks[a];
		k.depth = kind == BK_QUOTE ? 1 : is_list (kind) && is_list (k.kind) ? k.depth : 0;
		k.kind = kind; k.level = kind == BK_HEAD ? HEAD_LEVEL : 0; k.start = 0; k.dirty = true;
	}
	finish ();
}
bool Page::shift (int by)
{
	size_t a, b;
	bool any = false;
	for (chosen (&a, &b); a <= b; a++)
	{
		Block &k = m_blocks[a];
		int was = k.kind, d = k.depth;
		if (k.kind == BK_TEXT && by > 0) { k.kind = BK_QUOTE; k.depth = 1; }
		else if (k.kind == BK_QUOTE || is_list (k.kind))
		{
			k.depth = std::min (k.depth + by, is_list (k.kind) ? (a && is_list (m_blocks[a - 1].kind) ? std::min (m_blocks[a - 1].depth + 1, (int) MAX_DEPTH) : 0) : (int) MAX_DEPTH);
			if (k.depth < (k.kind == BK_QUOTE ? 1 : 0)) { k.kind = BK_TEXT; k.depth = 0; }
		}
		if (k.kind != was || k.depth != d) { k.dirty = any = true; k.start = 0; }
	}
	if (any) finish ();
	return any;
}
void Page::clear_format ()
{
	size_t a, b, x, y;
	chosen (&a, &b);
	bool sel = selected ();
	for (; a <= b; a++)
	{
		bounds (a, &x, &y);
		if (sel) { x = std::max (x, from ()); y = std::min (y, to ()); }
		for (size_t i = x; i < y; i++) m_st[i] = 0;
		if (m_blocks[a].kind != BK_RULE) { m_blocks[a].kind = BK_TEXT; m_blocks[a].depth = 0; }
		m_blocks[a].dirty = true;
	}
	finish ();
	m_pen = 0;
}

} // namespace ms
