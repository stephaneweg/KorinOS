//
// song.cpp -- les trois lecteurs (song.h). Le MIDI est lu ici (les pistes separees, ce que le lecteur de Media Player ne
// garde pas) ; le .fms par fms.h de FM Tracker ; le .kson par le moteur de Koton, qui calcule les notes des accords, des
// lignes et des rythmes (compileSong, ce que joue Koton).
//
#include "song.h"
#include "../koton/engine/compile.h"
#include "../fmtracker/fms.h"
#include <algorithm>
#include <map>
#include <stdio.h>
#include <string.h>
#include <strings.h>

namespace mm {

static const char *const E_READ = "Ce fichier ne peut pas être lu.";
static const char *const E_KIND = "Ce fichier n'est ni un MIDI, ni un FM Song, ni un morceau de Koton.";
static const char *const E_BAD = "Ce fichier est abîmé.";
static const char *const E_EMPTY = "Aucune note trouvée dans ce fichier.";
enum { MAX_FILE = 32 << 20, MAX_BEATS = 200000 };

template <class T, class F> static int last_at (const std::vector<T> &v, double t, F at)
{
	int l = 0, h = (int) v.size ();
	while (l < h) { int m = (l + h) / 2; if (at (v[m]) <= t) l = m + 1; else h = m; }
	return l - 1;
}
int note_at (const std::vector<Note> &v, double t) { return last_at (v, t, [] (const Note &n) { return n.on; }); }
int beat_at (const std::vector<double> &v, double t) { return last_at (v, t, [] (double b) { return b; }); }

static void sort_notes (std::vector<Note> &v)
{
	std::stable_sort (v.begin (), v.end (), [] (const Note &a, const Note &b) { return a.on != b.on ? a.on < b.on : a.key > b.key; });
}

// Une voix en fils : chaque note va au fil libre le plus proche en hauteur. Quand tous sont pris, une note de plus d'un
// accord n'a pas de fil (elle reste dans `notes`).
static void split_lines (Voice &v)
{
	for (const Note &n : v.notes)
	{
		Line *best = 0;
		double cost = 1e9;
		for (Line &l : v.lines)
		{
			const Note &p = l.back ();
			if (p.on > n.on - 0.03) continue;				// (le meme accord)
			if (p.off > n.on + 0.08 && v.lines.size () < MAX_LINES) continue;	// (elle sonne encore)
			double c = abs (p.key - n.key) + std::max (0.0, n.on - p.off) * 2;
			if (c < cost) { cost = c; best = &l; }
		}
		if (best) best->push_back (n);
		else if (v.lines.size () < MAX_LINES) v.lines.push_back (Line (1, n));
	}
}

static const char *finish (Song &s)
{
	for (size_t i = 0; i < s.voices.size (); )
		if (s.voices[i].notes.empty ()) s.voices.erase (s.voices.begin () + i); else i++;
	if (s.voices.empty () && s.drums.empty ()) return E_EMPTY;
	int lo = 127, hi = 0;
	s.length = 0;
	for (Voice &v : s.voices)
	{
		sort_notes (v.notes);
		for (const Note &n : v.notes) { lo = std::min (lo, n.key); hi = std::max (hi, n.key); s.length = std::max (s.length, n.off); }
		split_lines (v);
	}
	sort_notes (s.drums);
	for (const Note &n : s.drums) s.length = std::max (s.length, n.on + 0.2);
	if (lo > hi) { lo = 54; hi = 66; }
	if (hi - lo < 12) { hi += 6; lo -= 6; }
	s.low = lo; s.high = hi;
	return 0;
}

// ---- MIDI ------------------------------------------------------------------------------------------------------------
namespace {
struct Rd
{
	const unsigned char *p, *e;
	bool bad = false;
	int u8 () { if (p >= e) { bad = true; return 0; } return *p++; }
	unsigned be (int n) { unsigned v = 0; while (n--) v = v << 8 | (unsigned) u8 (); return v; }
	unsigned vlq () { unsigned v = 0; for (int i = 0; i < 4; i++) { int b = u8 (); v = v << 7 | (b & 127); if (!(b & 128)) break; } return v; }
	void skip (unsigned n) { if ((size_t) (e - p) < n) { p = e; bad = true; } else p += n; }
};
struct Tempo { unsigned tick, us; double at; };
struct RawNote { unsigned on, off; int key, vel; };
}

static const char *const FAMILY[16] = { "Piano", "Percussion claire", "Orgue", "Guitare", "Basse", "Cordes", "Ensemble", "Cuivres",
	"Anches", "Flûtes", "Synthé solo", "Synthé nappe", "Effets", "Monde", "Percussion", "Bruitages" };

static const char *read_midi (const std::vector<unsigned char> &f, Song &s)
{
	Rd r = { f.data (), f.data () + f.size () };
	if (f.size () > 20 && !memcmp (r.p, "RIFF", 4) && !memcmp (r.p + 8, "RMID", 4)) r.p += 20;	// (RMID : le MIDI dans « data »)
	if (r.e - r.p < 14 || memcmp (r.p, "MThd", 4)) return E_BAD;
	r.p += 4;
	unsigned hl = r.be (4);
	const unsigned char *h = r.p;
	r.be (2);
	unsigned ntrk = r.be (2), div = r.be (2);
	r.p = h;
	r.skip (hl);
	if (!div || r.bad) return E_BAD;
	bool smpte = (div & 0x8000) != 0;
	double perSec = 0;
	if (smpte)
	{
		int fps = -(signed char) (div >> 8);
		perSec = (fps == 29 ? 29.97 : fps) * (div & 255);
		if (perSec <= 0) return E_BAD;
	}
	std::vector<Tempo> tempo (1, Tempo { 0, 500000, 0 });
	struct RawVoice { std::string track; int ch, prog = 0; std::vector<RawNote> notes; };
	std::vector<RawVoice> raw;
	int prog[16] = { 0 };				// (un canal garde son instrument d'une piste a l'autre)
	unsigned last = 0;
	for (unsigned t = 0; t < ntrk && r.e - r.p >= 8; )
	{
		bool trk = !memcmp (r.p, "MTrk", 4);
		r.p += 4;
		unsigned len = r.be (4);
		Rd k = { r.p, (size_t) (r.e - r.p) < len ? r.e : r.p + len };
		r.p = k.e;
		if (!trk) continue;
		t++;
		std::string name;
		std::map<int, int> voice;		// canal -> son rang dans raw
		struct Open { unsigned on; int vel; };
		std::map<int, Open> open;		// canal * 128 + touche
		unsigned tick = 0;
		int st = 0;
		auto close = [&] (int key, unsigned at) {
			auto o = open.find (key);
			if (o == open.end ()) return;
			raw[voice[key >> 7]].notes.push_back (RawNote { o->second.on, at, key & 127, o->second.vel });
			open.erase (o);
		};
		while (k.p < k.e && !k.bad)
		{
			tick += k.vlq ();
			if (k.p >= k.e) break;
			int b = *k.p;
			if (b & 128) k.p++; else b = st;
			if (b == 0xFF)
			{
				int ty = k.u8 ();
				unsigned n = k.vlq ();
				if ((size_t) (k.e - k.p) < n) break;
				if (ty == 0x51 && n == 3) { Rd q = { k.p, k.e }; unsigned us = q.be (3); if (us) tempo.push_back (Tempo { tick, us, 0 }); }
				if (ty == 0x03 && name.empty ()) name.assign ((const char *) k.p, n);
				k.p += n;
				if (ty == 0x2F) break;
				continue;
			}
			if (b >= 0xF0) { k.skip (k.vlq ()); continue; }
			if (b < 0x80) break;			// (pas de statut courant : piste abimee)
			st = b;
			int c = b & 15, op = b >> 4, d1 = k.u8 () & 127, d2 = op == 12 || op == 13 ? 0 : k.u8 () & 127;
			if (k.bad) break;
			if (op == 12) { prog[c] = d1; if (voice.count (c) && raw[voice[c]].notes.empty ()) raw[voice[c]].prog = d1; }
			if (op != 8 && op != 9) continue;
			close (c * 128 + d1, tick);
			if (op == 9 && d2)
			{
				if (!voice.count (c)) { voice[c] = (int) raw.size (); RawVoice v; v.ch = c; v.prog = prog[c]; raw.push_back (v); }
				open[c * 128 + d1] = Open { tick, d2 };
			}
		}
		while (!open.empty ()) close (open.begin ()->first, tick);	// (une note jamais relachee : la fin de la piste)
		for (auto &v : voice) raw[v.second].track = name;
		last = std::max (last, tick);
	}
	// les pulsations en secondes
	std::stable_sort (tempo.begin (), tempo.end (), [] (const Tempo &a, const Tempo &b) { return a.tick < b.tick; });
	for (size_t i = 1; i < tempo.size (); i++)
		tempo[i].at = tempo[i - 1].at + (double) (tempo[i].tick - tempo[i - 1].tick) * tempo[i - 1].us / 1e6 / div;
	auto sec = [&] (unsigned tk) {
		if (smpte) return tk / perSec;
		size_t l = 0, h2 = tempo.size ();
		while (h2 - l > 1) { size_t m = (l + h2) / 2; if (tempo[m].tick <= tk) l = m; else h2 = m; }
		return tempo[l].at + (double) (tk - tempo[l].tick) * tempo[l].us / 1e6 / div;
	};
	for (RawVoice &v : raw)
	{
		Voice o;
		std::vector<Note> &dst = v.ch == 9 ? s.drums : o.notes;
		for (const RawNote &n : v.notes) dst.push_back (Note { sec (n.on), sec (n.off), n.key, n.vel });
		if (v.ch == 9) continue;
		// (un nom de piste qui n'est pas de l'UTF-8 ne peut pas s'afficher : la famille de l'instrument)
		bool ok = !v.track.empty ();
		for (unsigned char c : v.track) if (c < 32 || c > 126) ok = false;
		o.name = ok ? v.track : FAMILY[v.prog >> 3];
		s.voices.push_back (o);
	}
	for (unsigned long long tk = 0; !smpte && tk <= last && s.beats.size () < MAX_BEATS; tk += div) s.beats.push_back (sec ((unsigned) tk));
	return 0;
}

// ---- FM Song -----------------------------------------------------------------------------------------------------------
static const char *read_fms (const std::vector<unsigned char> &f, Song &s)
{
	std::unique_ptr<FmsSong> fs (new FmsSong);
	fs->npat = 0;
	if (!fms_parse (f.data (), (int) f.size (), fs.get ())) return E_BAD;
	s.voices.resize (FMS_CH);
	for (int c = 0; c < FMS_CH; c++) s.voices[c].name = fs->ins[c].name;
	double t = 0;
	bool on[FMS_CH] = { false };
	auto cut = [&] (int c) { if (on[c]) { s.voices[c].notes.back ().off = t; on[c] = false; } };
	static const int SEMI[7] = { 0, 2, 4, 5, 7, 9, 11 };
	for (int k = 0; k < fs->npat; k++)
	{
		const FmsPattern &p = fs->pat[k];
		double row = (p.speed < 1 ? 1 : p.speed) / 20.0;
		for (int c = 0; c < FMS_CH; c++) if (p.mute[c]) cut (c);
		for (int r = 0; r < p.rows; r++, t += row)
		{
			if (r % 4 == 0 && s.beats.size () < MAX_BEATS) s.beats.push_back (t);
			for (int c = 0; c < FMS_CH; c++)
			{
				int b = p.n[c * p.rows + r], n = b & 7;
				if (b == FMS_CONT || p.mute[c]) continue;
				cut (c);
				if (b == FMS_OFF || !n) continue;
				s.voices[c].notes.push_back (Note { t, t, SEMI[n - 1] + (b >> 6 & 1) + 12 * ((b >> 3 & 7) + 1), 100 });
				on[c] = true;
			}
		}
	}
	for (int c = 0; c < FMS_CH; c++) cut (c);
	if (fs->title[0]) s.title = fs->title;
	fms_clear (fs.get ());
	return 0;
}

// ---- Koton -------------------------------------------------------------------------------------------------------------
static const char *read_kson (const std::vector<unsigned char> &f, Song &s)
{
	std::shared_ptr<kt::Project> p (new kt::Project);
	char err[200];
	if (!kt::loadProject ((const char *) f.data (), f.size (), *p, err, sizeof err)) return E_BAD;
	enum { RATE = 48000 };				// (une echelle de temps, pas celle du son)
	std::unique_ptr<kt::CompiledSong> cs (kt::compileSong (*p, RATE));
	if (!cs) return E_BAD;
	bool solo = false;
	for (int i = 0; i < p->tracks.size (); i++)
	{
		const kt::Track &t = p->tracks[i];
		if (t.solo) solo = true;
		for (int k = 0; k < t.items.size (); k++)
			if (t.items[k].module && t.items[k].module->kind == kt::M_GENERATOR) { s.missing++; break; }
	}
	auto sec = [&] (int slice) { return (double) cs->sliceSample[slice] / RATE; };
	for (int i = 0; i < cs->tracks.size (); i++)
	{
		const kt::CTrack &t = cs->tracks[i];
		const kt::Track &src = p->tracks[t.srcIndex];
		if (t.silent || src.mute || (solo && !src.solo)) continue;	// (ce qu'on n'entend pas ne se voit pas)
		Voice v;
		v.name = (const char *) src.name;
		std::vector<Note> &dst = t.drum ? s.drums : v.notes;
		int open[128];
		for (int &o : open) o = -1;
		for (int e = 0; e < t.events.size (); e++)
		{
			const kt::CEvent &ev = t.events[e];
			int k = ev.note & 127;
			double at = sec (std::min (ev.slice, cs->totalSlices));
			if (open[k] >= 0) { dst[open[k]].off = at; open[k] = -1; }
			if (ev.kind == kt::EV_ON) { open[k] = (int) dst.size (); dst.push_back (Note { at, at, k, ev.vel }); }
		}
		for (int o : open) if (o >= 0) dst[o].off = sec (cs->totalSlices);
		if (!t.drum) s.voices.push_back (v);
	}
	for (int i = 0; i <= cs->totalSlices && s.beats.size () < MAX_BEATS; i += kt::CSPB) s.beats.push_back (sec (i));
	s.project = p;
	return 0;
}

const char *load_song (const char *path, Song &out)
{
	FILE *f = fopen (path, "rb");
	if (!f) return E_READ;
	std::vector<unsigned char> b;
	fseek (f, 0, SEEK_END);
	long n = ftell (f);
	fseek (f, 0, SEEK_SET);
	if (n > 0 && n <= MAX_FILE) { b.resize (n); if (fread (b.data (), 1, n, f) != (size_t) n) b.clear (); }
	fclose (f);
	if (b.empty ()) return E_READ;
	Song s;
	s.path = path;
	const char *base = strrchr (path, '/');
	s.title = base ? base + 1 : path;
	size_t dot = s.title.rfind ('.');
	if (dot != std::string::npos && dot) s.title.resize (dot);
	size_t i = b.size () >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF ? 3 : 0;
	while (i < b.size () && (b[i] == ' ' || b[i] == '\n' || b[i] == '\r' || b[i] == '\t')) i++;
	const char *err;
	if (b.size () > 15 && !memcmp (b.data (), "fm-song-project", 15)) { s.format = F_FMS; err = read_fms (b, s); }
	else if (b.size () > 4 && (!memcmp (b.data (), "MThd", 4) || !memcmp (b.data (), "RIFF", 4))) { s.format = F_MIDI; err = read_midi (b, s); }
	else if (i < b.size () && b[i] == '{') { s.format = F_KSON; err = read_kson (b, s); }
	else return E_KIND;
	if (!err) err = finish (s);
	if (!err) out = std::move (s);
	return err;
}

} // namespace mm
