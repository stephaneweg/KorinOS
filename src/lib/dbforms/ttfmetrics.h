//
// ttfmetrics.h -- the widths of a TrueType font's glyphs, without UIKit (baseweb, and anything that lays text out
// away from the screen): the file read once, its tables head (units per em), hhea and hmtx (advances), cmap
// (format 4: Unicode -> glyph). A text's width = the sum of its glyphs' advances (no kerning, as UIKit's DejaVu).
// The PDF writer embeds the same bytes (data, len) and places each glyph by these advances.
//
#ifndef _ttfmetrics_h
#define _ttfmetrics_h

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

namespace bf {

struct Ttf
{
	std::vector<unsigned char> data;
	const unsigned char *cmap = 0;
	unsigned upem = 2048, nh = 0;
	const unsigned char *hmtx = 0;
	unsigned nglyphs = 0;

	static unsigned be16 (const unsigned char *p) { return (unsigned) p[0] << 8 | p[1]; }
	static unsigned be32 (const unsigned char *p) { return (unsigned) p[0] << 24 | (unsigned) p[1] << 16 | (unsigned) p[2] << 8 | p[3]; }
	bool ok () const { return cmap && hmtx && nh; }
	const unsigned char *table (const char *tag, unsigned *len = 0) const
	{
		const unsigned char *b = data.data ();
		size_t n = data.size ();
		if (n < 12) return 0;
		for (unsigned i = 0, k = be16 (b + 4); i < k && 12 + i * 16 + 16 <= n; i++)
		{
			const unsigned char *e = b + 12 + i * 16;
			if (memcmp (e, tag, 4)) continue;
			unsigned off = be32 (e + 8), l = be32 (e + 12);
			if (off + l > n) return 0;
			if (len) *len = l;
			return b + off;
		}
		return 0;
	}
	bool load (const std::string &path)
	{
		FILE *f = fopen (path.c_str (), "rb");
		if (!f) return false;
		fseek (f, 0, SEEK_END); long sz = ftell (f); fseek (f, 0, SEEK_SET);
		if (sz <= 12) { fclose (f); return false; }
		data.resize ((size_t) sz);
		size_t got = fread (data.data (), 1, (size_t) sz, f);
		fclose (f);
		if (got != (size_t) sz) return false;
		unsigned l;
		if (const unsigned char *h = table ("head", &l)) if (l >= 20) upem = be16 (h + 18);
		if (const unsigned char *h = table ("hhea", &l)) if (l >= 36) nh = be16 (h + 34);
		if (const unsigned char *m = table ("maxp", &l)) if (l >= 6) nglyphs = be16 (m + 4);
		hmtx = table ("hmtx", &l);
		if (hmtx && l < nh * 4) hmtx = 0;
		if (const unsigned char *c = table ("cmap", &l))
			for (unsigned j = 0, k = be16 (c + 2); j < k && 4 + j * 8 + 8 <= l; j++)
			{
				const unsigned char *r = c + 4 + j * 8;
				unsigned so = be32 (r + 4);
				if (so + 14 > l) continue;
				if (be16 (c + so) == 4 && ((be16 (r) == 3 && be16 (r + 2) == 1) || be16 (r) == 0)) { cmap = c + so; break; }
			}
		return ok ();
	}
	unsigned gid (unsigned cp) const
	{
		if (!cmap || cp > 0xFFFF) return 0;
		const unsigned char *m = cmap;
		int seg = (int) be16 (m + 6) / 2;
		const unsigned char *ends = m + 14, *starts = ends + seg * 2 + 2, *deltas = starts + seg * 2, *ranges = deltas + seg * 2;
		for (int i = 0; i < seg; i++)
		{
			if (cp > be16 (ends + i * 2)) continue;
			unsigned st = be16 (starts + i * 2);
			if (cp < st) return 0;
			unsigned ro = be16 (ranges + i * 2);
			if (!ro) return (cp + be16 (deltas + i * 2)) & 0xFFFF;
			unsigned g = be16 (ranges + i * 2 + ro + (cp - st) * 2);
			return g ? (g + be16 (deltas + i * 2)) & 0xFFFF : 0;
		}
		return 0;
	}
	// a glyph's advance, in em units
	unsigned advance (unsigned g) const
	{
		if (!hmtx || !nh) return 0;
		if (g >= nh) g = nh - 1;
		return be16 (hmtx + g * 4);
	}
	static unsigned next_cp (const std::string &s, size_t &i)
	{
		unsigned c = (unsigned char) s[i++];
		if (c < 0x80) return c;
		int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
		c &= 0x3F >> n;
		while (n-- > 0 && i < s.size ()) c = c << 6 | ((unsigned char) s[i++] & 0x3F);
		return c;
	}
	// the text's width at size (points)
	float width (const std::string &s, float size) const
	{
		if (!ok ()) return (float) s.size () * size * 0.55f;
		unsigned long w = 0;
		for (size_t i = 0; i < s.size ();) w += advance (gid (next_cp (s, i)));
		return (float) w * size / (float) upem;
	}
};

} // namespace bf
#endif
