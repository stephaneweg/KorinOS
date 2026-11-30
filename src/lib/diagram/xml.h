//
// xml.h -- a small XML reader of its own (the engine builds on the host too: DocumentKit is Korin's) and the escapes
// of the writer. Enough for the diagram's data (svgio.h): elements, attributes, text, the five entities and numeric
// references, comments, processing instructions, CDATA. Not a validating parser: what it does not understand, it skips.
//
#ifndef DG_XML_H
#define DG_XML_H

#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace dg {

struct XNode
{
	std::string name;			// (with its prefix: "dg:shape")
	std::vector<std::pair<std::string, std::string>> attr;
	std::string text;			// its text (the pieces between its children, joined)
	std::vector<XNode> kids;
	const XNode *kid (const char *n) const { for (const XNode &k : kids) if (k.name == n) return &k; return 0; }
	std::string get (const char *n, const char *def = "") const { for (const auto &a : attr) if (a.first == n) return a.second; return def; }
	bool has (const char *n) const { for (const auto &a : attr) if (a.first == n) return true; return false; }
	float num (const char *n, float def) const { for (const auto &a : attr) if (a.first == n) return (float) atof (a.second.c_str ()); return def; }
	int inum (const char *n, int def) const { for (const auto &a : attr) if (a.first == n) return atoi (a.second.c_str ()); return def; }
};

static void xml_put_utf8 (std::string &o, unsigned c)
{
	if (c < 0x80) o += (char) c;
	else if (c < 0x800) { o += (char) (0xC0 | c >> 6); o += (char) (0x80 | (c & 63)); }
	else if (c < 0x10000) { o += (char) (0xE0 | c >> 12); o += (char) (0x80 | (c >> 6 & 63)); o += (char) (0x80 | (c & 63)); }
	else { o += (char) (0xF0 | c >> 18); o += (char) (0x80 | (c >> 12 & 63)); o += (char) (0x80 | (c >> 6 & 63)); o += (char) (0x80 | (c & 63)); }
}
static std::string xml_unesc (const char *s, size_t n)
{
	std::string o;
	for (size_t i = 0; i < n; i++)
	{
		if (s[i] != '&') { o += s[i]; continue; }
		size_t j = i + 1;
		while (j < n && j - i < 12 && s[j] != ';') j++;
		if (j >= n || s[j] != ';') { o += '&'; continue; }
		std::string e (s + i + 1, j - i - 1);
		if (e == "lt") o += '<'; else if (e == "gt") o += '>'; else if (e == "amp") o += '&'; else if (e == "quot") o += '"'; else if (e == "apos") o += '\'';
		else if (!e.empty () && e[0] == '#') xml_put_utf8 (o, (unsigned) strtoul (e.c_str () + 1 + (e.size () > 1 && (e[1] == 'x' || e[1] == 'X')), 0, e.size () > 1 && (e[1] == 'x' || e[1] == 'X') ? 16 : 10));
		else { o += '&'; continue; }
		i = j;
	}
	return o;
}
static std::string xml_esc (const std::string &s, bool attr = true)
{
	std::string o;
	for (char c : s)
	{
		if (c == '&') o += "&amp;"; else if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;";
		else if (c == '"' && attr) o += "&quot;"; else if (c == '\n' && attr) o += "&#10;"; else o += c;
	}
	return o;
}

// The document's tree (its root element) from n bytes. -> false: not XML.
static bool xml_parse (const char *b, size_t n, XNode &root)
{
	std::vector<XNode *> stack;
	XNode doc;
	stack.push_back (&doc);
	size_t i = 0;
	while (i < n)
	{
		if (b[i] != '<')
		{
			size_t j = i; while (j < n && b[j] != '<') j++;
			stack.back ()->text += xml_unesc (b + i, j - i);
			i = j; continue;
		}
		if (n - i >= 4 && !strncmp (b + i, "<!--", 4)) { const char *e = strstr (b + i, "-->"); i = e && (size_t) (e - b) < n ? (size_t) (e - b) + 3 : n; continue; }
		if (n - i >= 9 && !strncmp (b + i, "<![CDATA[", 9)) { const char *e = strstr (b + i, "]]>"); size_t z = e && (size_t) (e - b) < n ? (size_t) (e - b) : n; stack.back ()->text.append (b + i + 9, z - i - 9); i = z + 3; continue; }
		if (i + 1 < n && (b[i + 1] == '?' || b[i + 1] == '!')) { while (i < n && b[i] != '>') i++; i++; continue; }
		if (i + 1 < n && b[i + 1] == '/')					// an end
		{
			while (i < n && b[i] != '>') i++;
			i++;
			if (stack.size () > 1) stack.pop_back ();
			continue;
		}
		i++;
		size_t s0 = i;
		while (i < n && b[i] != ' ' && b[i] != '\t' && b[i] != '\n' && b[i] != '\r' && b[i] != '>' && b[i] != '/') i++;
		XNode node; node.name.assign (b + s0, i - s0);
		bool empty = false;
		for (;;)
		{
			while (i < n && (b[i] == ' ' || b[i] == '\t' || b[i] == '\n' || b[i] == '\r')) i++;
			if (i >= n) break;
			if (b[i] == '/') { empty = true; i++; continue; }
			if (b[i] == '>') { i++; break; }
			size_t a0 = i;
			while (i < n && b[i] != '=' && b[i] != '>' && b[i] != ' ' && b[i] != '/') i++;
			std::string an (b + a0, i - a0);
			while (i < n && b[i] == ' ') i++;
			if (i < n && b[i] == '=')
			{
				i++;
				while (i < n && b[i] == ' ') i++;
				char q = i < n ? b[i] : '"';
				if (q != '"' && q != '\'') continue;
				size_t v0 = ++i;
				while (i < n && b[i] != q) i++;
				node.attr.push_back ({ an, xml_unesc (b + v0, i - v0) });
				i++;
			}
		}
		stack.back ()->kids.push_back (node);
		if (!empty) stack.push_back (&stack.back ()->kids.back ());
	}
	if (doc.kids.empty ()) return false;
	root = doc.kids[0];
	return true;
}

} // namespace dg

#endif
