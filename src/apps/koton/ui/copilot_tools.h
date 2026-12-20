//
// ui/copilot_tools.h -- the copilot's tools: what Claude (the Claude Code CLI, ui/copilot.h) may read and do in the song,
// as a person using Koton would. Each tool takes JSON arguments and answers JSON text; the session hands them to the
// CLI as an MCP server of its own ("koton", in-process: no socket, the CLI's own pipes).
//
// Conventions the model is told (ui/copilot.h's system prompt):
//   - places in bars (1-based) and beats in the bar (1-based, quarter notes; 6/8 has 3 beats a bar);
//   - pitches in MIDI (60 = middle C); a riff's notes start at the block's start, in beats;
//   - tracks and blocks by their indexes (get_overview / get_track), a block's fields as the file has them
//     (get_module: the .kson "$type" object), patched by update_module.
//
// What the app gives (CopilotHost): the transport, the plugins' live states, the views to refresh: the tools
// work on g_doc alone, so that a headless test can run them.
//
// One message, one undo step: the session calls copilotBeginTurn / copilotEndTurn; a tool that changes the song
// takes the turn's checkpoint at its first change (Doc::holdHistory stops the helpers' own checkpoints while it runs).
//
#ifndef _koton_copilot_tools_h
#define _koton_copilot_tools_h

#include "ui/ops.h"
#include "engine/ai.h"
#include "plug/plughost.h"

namespace kui {

extern PlugHost *g_plug;			// 0: no plugins

// ---- what the app gives the tools -------------------------------------------------------------------------------------------
struct CopilotHost
{
	void (*play) (double beat);
	void (*stop) ();
	bool (*isPlaying) ();
	double (*playhead) ();
	double (*cursor) ();
	void (*setCursor) (double beat);
	void (*getLoop) (bool *on, double *a, double *b);
	void (*setLoop) (bool on, double a, double b);
	bool (*undo) ();
	bool (*redo) ();
	void (*select) (int t, int i);
	void (*savePlugins) ();			// the live plugins' states into the song (before they are read)
	void (*pushPlugins) ();			// the song's plugin slots to the live plugins (after they changed)
	void (*refresh) ();			// the views, the editor
};
static CopilotHost g_copilotHost;

// ---- the turn ------------------------------------------------------------------------------------------------------------------
static bool s_turnCheckpointed = false;		// this message's undo step is taken
static int s_turnEdits = 0;			// the tools that changed the song in this message
static inline void copilotBeginTurn () { s_turnCheckpointed = false; s_turnEdits = 0; }
static inline void copilotEndTurn () { s_turnCheckpointed = false; g_doc.holdHistory = false; }

// ---- the arguments -------------------------------------------------------------------------------------------------------------
typedef json::Value JV;
struct ToolErr { char msg[300]; ToolErr () { msg[0] = 0; } bool set (const char *fmt, ...) __attribute__ ((format (printf, 2, 3))); };
inline bool ToolErr::set (const char *fmt, ...) { va_list a; va_start (a, fmt); vsnprintf (msg, sizeof msg, fmt, a); va_end (a); return false; }

static inline bool argHas (const JV &a, const char *k) { return a.has (k) && !a[k].isNull (); }
static inline int argInt (const JV &a, const char *k, int def) { return argHas (a, k) ? a[k].asInt (def) : def; }
static inline double argNum (const JV &a, const char *k, double def) { return argHas (a, k) ? a[k].asDouble (def) : def; }
static inline bool argBool (const JV &a, const char *k, bool def) { return argHas (a, k) ? a[k].asBool (def) : def; }
static inline const char *argStr (const JV &a, const char *k, const char *def = "") { return argHas (a, k) && a[k].isStr () ? a[k].asStr (def) : def; }

static inline int barBeatsOf (const Project &p) { return imax (1, p.barBeats ()); }
// bar (1-based) + beat (1-based) -> the absolute beat; def when no bar is given
static inline double posBeat (const JV &a, double def, const char *barK = "bar", const char *beatK = "beat")
{
	if (!argHas (a, barK)) return def;
	double bar = argNum (a, barK, 1), beat = argNum (a, beatK, 1);
	return dmax (0, (bar - 1) * barBeatsOf (g_doc.p) + (beat - 1));
}
static inline void wPos (json::Writer &w, const char *k, double beat)
{
	int bb = barBeatsOf (g_doc.p);
	int bar = ifloor (beat / bb + 1e-9);
	w.key (k); w.beginObj (true);
	w.key ("bar"); w.num (bar + 1);
	w.key ("beat"); w.num (beat - bar * bb + 1, 4);
	w.endObj ();
}
static inline bool trackArg (const JV &a, int &t, ToolErr &e, const char *k = "track")
{
	if (!argHas (a, k)) return e.set ("'%s' is required (a track index, see get_overview)", k);
	t = a[k].asInt (-1);
	if (t < 0 || t >= g_doc.p.tracks.size ()) return e.set ("track %d does not exist (0..%d)", t, g_doc.p.tracks.size () - 1);
	return true;
}
static inline bool itemArg (const JV &a, int t, int &i, ToolErr &e, const char *k = "item")
{
	if (!argHas (a, k)) return e.set ("'%s' is required (a block index on the track, see get_track)", k);
	i = a[k].asInt (-1);
	const Track &tr = g_doc.p.tracks[t];
	if (i < 0 || i >= tr.items.size () || !tr.items[i].module) return e.set ("block %d does not exist on track %d (0..%d)", i, t, tr.items.size () - 1);
	return true;
}

// a pitch class from a number or a name ("C", "F#", "Bb", "Do", "Ré", "sol#")
static inline int pitchClassOf (const JV &v)
{
	if (v.isNum ()) return imod (v.asInt (0), 12);
	const char *s = v.asStr ("");
	static const struct { const char *n; int pc; } names[] = { { "do", 0 }, { "re", 2 }, { "ré", 2 }, { "mi", 4 }, { "fa", 5 }, { "sol", 7 },
		{ "la", 9 }, { "si", 11 }, { "c", 0 }, { "d", 2 }, { "e", 4 }, { "f", 5 }, { "g", 7 }, { "a", 9 }, { "b", 11 }, { "h", 11 } };
	for (unsigned k = 0; k < sizeof names / sizeof names[0]; k++)
	{
		int n = (int) strlen (names[k].n);
		if (strncasecmp (s, names[k].n, n)) continue;
		const char *r = s + n;
		int pc = names[k].pc;
		while (*r == ' ') r++;
		for (; *r; r++)
		{
			if (*r == '#' || !strncmp (r, "\xE2\x99\xAF", 3)) pc++;			// # or ♯
			else if (*r == 'b' || !strncmp (r, "\xE2\x99\xAD", 3)) pc--;		// b or ♭
			else if (!strncasecmp (r, "dièse", 5) || !strncasecmp (r, "diese", 5)) { pc++; break; }
			else if (!strncasecmp (r, "bémol", 5) || !strncasecmp (r, "bemol", 5)) { pc--; break; }
			else if (*r == ' ') continue;
			else break;
		}
		return imod (pc, 12);
	}
	return -1;
}
// a chord quality from its index or its name (Koton's French name, the English one, or the symbol: "m7", "maj7"...)
static inline int qualityOf (const JV &v)
{
	if (v.isNum ()) { int q = v.asInt (-1); return q >= 0 && q < QUALITY_COUNT ? q : -1; }
	const char *s = v.asStr ("");
	int q = qualityIndex (s);
	if (q >= 0) return q;
	for (int i = 0; i < QUALITY_COUNT; i++) if (!strcmp (g_qualitySymbols[i], s)) return i;
	for (int i = 0; i < QUALITY_COUNT; i++) if (!strcasecmp (g_qualityNames[i], s)) return i;
	if (!strcasecmp (s, "major") || !strcasecmp (s, "maj")) return 0;
	return -1;
}
// a name in a list (case ignored) or an index -> the index, -1
static inline int nameIndex (const JV &v, const char *const *names, int n)
{
	if (v.isNum ()) { int i = v.asInt (-1); return i >= 0 && i < n ? i : -1; }
	const char *s = v.asStr ("");
	for (int i = 0; i < n; i++) if (names[i] && !strcasecmp (names[i], s)) return i;
	return -1;
}

// ---- JSON: a patch merged into an object (objects merged key by key, the rest replaced) -------------------------------------------
static void mergeWrite (json::Writer &w, const JV &base, const JV *patch)
{
	if (!patch) { w.value (base); return; }
	if (!base.isObj () || !patch->isObj ()) { w.value (*patch); return; }
	w.beginObj ();
	for (const JV *k = base.first (); k; k = k->next)
	{
		w.key (k->key);
		mergeWrite (w, *k, patch->has (k->key) ? &(*patch)[k->key] : 0);
	}
	for (const JV *k = patch->first (); k; k = k->next) if (!base.has (k->key)) { w.key (k->key); w.value (*k); }
	w.endObj ();
}

// ---- the song as the model reads it -------------------------------------------------------------------------------------------
static const char *trackTypeName (int t) { return t == TRACK_DRUM ? "drums" : t == TRACK_CHORD ? "chords" : "instrument"; }

static void wKey (json::Writer &w)
{
	char b[80]; keyName (g_doc.p.key, b, sizeof b);
	w.key ("key"); w.beginObj (true);
	w.key ("name"); w.str (b);
	w.key ("tonic"); w.str (spellPc (tonicPc (g_doc.p.key), g_doc.p.key));
	w.key ("mode"); w.num (effectiveMode (g_doc.p.key));
	w.endObj ();
}
static void wItemBrief (json::Writer &w, int t, int i)
{
	const Project &p = g_doc.p;
	const Module *m = p.tracks[t].items[i].module;
	double s = g_doc.itemStart (t, i), len = g_doc.itemLen (t, i);
	char lab[80]; lab[0] = 0;
	if (m) moduleLabel (p, *m, lab, sizeof lab);
	w.beginObj (true);
	w.key ("item"); w.num (i);
	w.key ("type"); w.str (m ? m->typeName () : "empty");
	w.key ("label"); w.str (lab);
	wPos (w, "start", s);
	w.key ("startBeat"); w.num (s, 4);
	w.key ("lengthBeats"); w.num (len, 4);
	if (m && m->kind == M_PLAYRIFF)
	{
		const char *rid = ((const PlayRiffModule *) m)->riffId.c ();
		int users = 0;
		for (int u = 0; u < p.tracks.size (); u++) for (int k = 0; k < p.tracks[u].items.size (); k++)
		{ const Module *o = p.tracks[u].items[k].module; if (o && o->kind == M_PLAYRIFF && ((const PlayRiffModule *) o)->riffId == rid) users++; }
		if (users > 1) { w.key ("sharedRiff"); w.num (users); }
	}
	if (m && m->kind == M_PATTERN)
	{
		const PatternModule *pg = (const PatternModule *) m;
		char c[40]; chordLabel (pg->root, pg->quality, p.key, c, sizeof c);
		w.key ("chord"); w.str (c);
		if (pg->degree >= 0) { w.key ("degree"); w.num (pg->degree + 1); }
	}
	w.endObj ();
}
static void wTrackBrief (json::Writer &w, int t, bool items)
{
	const Track &tr = g_doc.p.tracks[t];
	w.beginObj ();
	w.key ("track"); w.num (t);
	w.key ("name"); w.str (tr.name.c ());
	w.key ("type"); w.str (trackTypeName (tr.type));
	if (tr.type == TRACK_INSTRUMENT) { w.key ("program"); w.num (tr.instrument); }
	if (tr.type == TRACK_DRUM) { w.key ("drumKit"); w.num (tr.drumKit); }
	w.key ("sound"); w.str (instrumentName (tr));
	if (!tr.instrumentPlugin.id.empty ()) { w.key ("instrumentPlugin"); w.str (tr.instrumentPlugin.id.c ()); }
	w.key ("volume"); w.num (tr.volume, 3); w.key ("pan"); w.num (tr.pan, 3);
	if (tr.mute) { w.key ("mute"); w.boolean (true); }
	if (tr.solo) { w.key ("solo"); w.boolean (true); }
	if (tr.inserts.size ())
	{
		w.key ("inserts"); w.beginArr (true);
		for (int s = 0; s < tr.inserts.size (); s++) { w.beginObj (true); w.key ("slot"); w.num (s); w.key ("plugin"); w.str (tr.inserts[s].id.c ()); w.key ("enabled"); w.boolean (tr.inserts[s].enabled); w.endObj (); }
		w.endArr ();
	}
	w.key ("blocks"); w.num (tr.items.size ());
	if (tr.items.size ()) { w.key ("endBeat"); w.num (g_doc.p.trackEnd (tr), 4); }
	if (items)
	{
		w.key ("items"); w.beginArr ();
		for (int i = 0; i < tr.items.size (); i++) wItemBrief (w, t, i);
		w.endArr ();
	}
	w.endObj ();
}
static void wChordsUnder (json::Writer &w, double from, double len)
{
	Vec<ChordSeg> s = segments (g_doc.p, from, len);
	w.beginArr ();
	for (int i = 0; i < s.size (); i++)
	{
		char c[40]; chordLabel (s[i].root, s[i].quality, g_doc.p.key, c, sizeof c);
		char rn[24]; romanNumeral (g_doc.p.key, s[i].root, s[i].quality, -1, rn, sizeof rn);
		w.beginObj (true);
		wPos (w, "at", s[i].start);
		w.key ("beats"); w.num (s[i].len, 4);
		w.key ("chord"); w.str (c);
		w.key ("roman"); w.str (rn);
		w.key ("root"); w.num (s[i].root); w.key ("quality"); w.str (g_qualityNames[iclamp (s[i].quality, 0, QUALITY_COUNT - 1)]);
		w.endObj ();
	}
	w.endArr ();
}

// ---- the tools -----------------------------------------------------------------------------------------------------------------
typedef bool (*ToolFn) (const JV &a, json::Writer &w, ToolErr &e);
struct CopilotTool { const char *name; bool edits; const char *desc; const char *schema; ToolFn run; };

#define OBJ(props, req) "{\"type\":\"object\",\"properties\":{" props "},\"required\":[" req "]}"
#define P_TRACK "\"track\":{\"type\":\"integer\",\"description\":\"track index (get_overview)\"}"
#define P_ITEM "\"item\":{\"type\":\"integer\",\"description\":\"block index on the track (get_track)\"}"
#define P_BAR "\"bar\":{\"type\":\"number\",\"description\":\"bar, 1-based\"},\"beat\":{\"type\":\"number\",\"description\":\"beat in the bar, 1-based (default 1)\"}"

// -- reading --
static bool t_overview (const JV &a, json::Writer &w, ToolErr &e)
{
	(void) a; (void) e;
	const Project &p = g_doc.p;
	w.beginObj ();
	w.key ("file"); w.str (g_doc.path[0] ? g_doc.path : "(untitled)");
	w.key ("unsaved"); w.boolean (g_doc.dirty);
	w.key ("bpm"); w.num (p.mainBpm (), 2);
	if (p.tempo.size () > 1)
	{
		w.key ("tempoChanges"); w.beginArr (true);
		for (int i = 1; i < p.tempo.size (); i++) { w.beginObj (true); wPos (w, "at", p.tempo[i].beat); w.key ("bpm"); w.num (p.tempo[i].bpm, 2); w.endObj (); }
		w.endArr ();
	}
	w.key ("timeSignature"); { char b[16]; snprintf (b, sizeof b, "%d/%d", p.timeSigNum, p.timeSigDen); w.str (b); }
	w.key ("beatsPerBar"); w.num (barBeatsOf (p));
	wKey (w);
	if (p.pickupBeats > 0) { w.key ("pickupBeats"); w.num (p.pickupBeats, 3); }
	w.key ("swing"); w.num (p.swingPercent, 1);
	w.key ("humanize"); w.num (p.humanizePercent);
	w.key ("agogic"); w.num (p.agogicPercent);
	double total = p.totalBeats ();
	w.key ("totalBeats"); w.num (total, 3);
	w.key ("bars"); w.num (iceil (total / barBeatsOf (p) - 1e-9));
	w.key ("markers"); w.beginArr (true);
	for (int i = 0; i < p.markers.size (); i++) { w.beginObj (true); w.key ("marker"); w.num (i); w.key ("name"); w.str (p.markers[i].name.c ()); wPos (w, "at", p.markers[i].beat); w.endObj (); }
	w.endArr ();
	w.key ("tracks"); w.beginArr ();
	for (int t = 0; t < p.tracks.size (); t++) wTrackBrief (w, t, true);
	w.endArr ();
	w.endObj ();
	return true;
}
static bool t_state (const JV &a, json::Writer &w, ToolErr &e)
{
	(void) a; (void) e;
	CopilotHost &h = g_copilotHost;
	w.beginObj ();
	w.key ("playing"); w.boolean (h.isPlaying && h.isPlaying ());
	if (h.isPlaying && h.isPlaying () && h.playhead) wPos (w, "playhead", h.playhead ());
	if (h.cursor) wPos (w, "cursor", h.cursor ());
	if (h.getLoop) { bool on; double la, lb; h.getLoop (&on, &la, &lb); w.key ("loop"); w.beginObj (true); w.key ("on"); w.boolean (on); wPos (w, "from", la); wPos (w, "to", lb); w.endObj (); }
	w.key ("selectedTrack"); w.num (g_doc.selTrack);
	if (g_doc.sel.valid ()) { w.key ("selectedBlock"); w.beginObj (true); w.key ("track"); w.num (g_doc.sel.track); w.key ("item"); w.num (g_doc.sel.item); w.endObj (); }
	w.key ("canUndo"); w.boolean (g_doc.canUndo ());
	w.key ("canRedo"); w.boolean (g_doc.canRedo ());
	w.endObj ();
	return true;
}
static bool t_track (const JV &a, json::Writer &w, ToolErr &e)
{
	int t; if (!trackArg (a, t, e)) return false;
	const Track &tr = g_doc.p.tracks[t];
	w.beginObj ();
	w.key ("track"); wTrackBrief (w, t, true);
	if (tr.volumeAutomation.size ())
	{
		w.key ("volumeAutomation"); w.beginArr (true);
		for (int i = 0; i < tr.volumeAutomation.size (); i++) { w.beginObj (true); w.key ("beat"); w.num (tr.volumeAutomation[i].beat, 3); w.key ("value"); w.num (tr.volumeAutomation[i].volume, 3); w.endObj (); }
		w.endArr ();
	}
	static const char *const apn[9] = { "volume", "pan", "expression", "modulation", "sustain", "reverb", "chorus", "pitchbend", "staccato" };
	if (tr.lanes.size ())
	{
		w.key ("automation"); w.beginArr ();
		for (int l = 0; l < tr.lanes.size (); l++)
		{
			w.beginObj (true); w.key ("param"); w.str (apn[iclamp (tr.lanes[l].param, 0, 8)]); w.key ("enabled"); w.boolean (tr.lanes[l].enabled);
			w.key ("points"); w.beginArr (true);
			for (int k = 0; k < tr.lanes[l].points.size (); k++) { w.beginObj (true); w.key ("beat"); w.num (tr.lanes[l].points[k].beat, 3); w.key ("value"); w.num (tr.lanes[l].points[k].value, 3); w.endObj (); }
			w.endArr (); w.endObj ();
		}
		w.endArr ();
	}
	w.endObj ();
	return true;
}
static bool t_module (const JV &a, json::Writer &w, ToolErr &e)
{
	int t, i; if (!trackArg (a, t, e) || !itemArg (a, t, i, e)) return false;
	const Module *m = g_doc.p.tracks[t].items[i].module;
	w.beginObj ();
	w.key ("block"); wItemBrief (w, t, i);
	w.key ("fields"); writeModuleJson (w, *m);
	if (m->kind == M_PLAYRIFF)
	{
		const Riff *r = g_doc.p.riffById (((const PlayRiffModule *) m)->riffId);
		if (r) { w.key ("riff"); w.beginObj (true); w.key ("name"); w.str (r->name.c ()); w.key ("notes"); w.num (r->notes.size ()); w.key ("lengthBeats"); w.num (r->beats (), 4); w.endObj (); }
	}
	if (m->kind == M_GENERATOR)
	{
		Str st; moduleStateJson (*(const GeneratorModule *) m, st);
		w.key ("generatorState"); w.str (st.c ());
	}
	w.endObj ();
	return true;
}
static bool t_notes (const JV &a, json::Writer &w, ToolErr &e)
{
	int t, i; if (!trackArg (a, t, e) || !itemArg (a, t, i, e)) return false;
	const Project &p = g_doc.p;
	double s = g_doc.itemStart (t, i);
	int carry[9] = { -1, -1, -1, -1, -1, -1, -1, -1, -1 };
	Riff cell;
	Riff r = renderModule (*p.tracks[t].items[i].module, p, s, carry, &cell);
	bool drum = p.tracks[t].type == TRACK_DRUM;
	int spq = r.spq > 0 ? r.spq : SPQ, cspq = cell.spq > 0 ? cell.spq : SPQ;
	int n = r.notes.size () + cell.notes.size (), limit = imin (n, 1500);
	w.beginObj ();
	w.key ("block"); wItemBrief (w, t, i);
	w.key ("count"); w.num (n);
	if (n > limit) { w.key ("truncated"); w.num (limit); }
	w.key ("notes"); w.beginArr ();
	for (int k = 0; k < limit; k++)
	{
		bool c2 = k >= r.notes.size ();
		const RiffNote &nn = c2 ? cell.notes[k - r.notes.size ()] : r.notes[k];
		int q = c2 ? cspq : spq;
		w.beginObj (true);
		w.key ("midi"); w.num (nn.note + 12);
		if (drum) { int ln = laneForKey (nn.note + 12); if (ln >= 0 && ln < DRUM_LANES) { w.key ("drum"); w.str (g_laneNames[ln]); } }
		w.key ("beat"); w.num ((double) nn.start / q, 4);
		wPos (w, "at", s + (double) nn.start / q);
		w.key ("dur"); w.num ((double) nn.length / q, 4);
		if (c2) { w.key ("cell"); w.boolean (true); }
		w.endObj ();
	}
	w.endArr ();
	w.endObj ();
	return true;
}
static bool t_chords (const JV &a, json::Writer &w, ToolErr &e)
{
	(void) e;
	int bb = barBeatsOf (g_doc.p);
	double from = posBeat (a, 0, "from_bar", "from_beat");
	double to = argHas (a, "to_bar") ? argNum (a, "to_bar", 1) * bb : dmax (g_doc.p.totalBeats (), from + bb);
	if (to <= from) to = from + bb;
	w.beginObj ();
	w.key ("chords"); wChordsUnder (w, from, to - from);
	w.endObj ();
	return true;
}

// -- catalogs --
static void wNames (json::Writer &w, const char *k, const char *const *names, int n)
{
	w.key (k); w.beginArr (true);
	for (int i = 0; i < n; i++) w.str (names[i] ? names[i] : "");
	w.endArr ();
}
static bool t_catalog (const JV &a, json::Writer &w, ToolErr &e)
{
	const char *k = argStr (a, "kind");
	const Project &p = g_doc.p;
	w.beginObj ();
	if (!strcmp (k, "instruments")) { const char *n[128]; for (int i = 0; i < 128; i++) n[i] = g_names.gm[i]; wNames (w, "programs (index = General MIDI program)", n, 128); }
	else if (!strcmp (k, "drum_kits"))
	{
		w.key ("kits (index = drumKit)"); w.beginArr (true);
		for (int i = 0; i < g_names.nKits; i++) w.str (g_names.kit[i]);
		if (!g_names.nKits) w.str ("Standard");
		w.endArr ();
		wNames (w, "lanes (DrumKit custom notes: note = lane index)", g_laneNames, DRUM_LANES);
	}
	else if (!strcmp (k, "chord_qualities")) { wNames (w, "qualities (index = Quality)", g_qualityNames, QUALITY_COUNT); wNames (w, "symbols", g_qualitySymbols, QUALITY_COUNT); wNames (w, "frenchNames", aidet::kQualityFr, QUALITY_COUNT); }
	else if (!strcmp (k, "accompaniment_styles"))
	{
		wNames (w, "styles (index = Style of Pattern / ChordArticulation / Cadence; the last = custom grid)", g_styleNames, STYLE_COUNT);
		wNames (w, "customVoiceRows (custom grid: note = row)", g_customVoiceNames, CUSTOM_VOICE_COUNT);
		w.key ("userStyles"); w.beginArr (true); for (int i = 0; i < p.userChordStyles.size (); i++) w.str (p.userChordStyles[i].name.c ()); w.endArr ();
	}
	else if (!strcmp (k, "drum_styles"))
	{
		wNames (w, "styles (index = DrumKit Style; the last = custom)", g_drumStyleNames, DRUM_STYLE_COUNT);
		wNames (w, "densities", g_densityNames, 4);
		w.key ("catalog (set_drum_pattern category / motif)"); w.beginArr ();
		for (int c = 0; c < g_drumCatalog.cats.size (); c++)
		{
			const DrumCategory &dc = g_drumCatalog.cats[c];
			w.beginObj (true); w.key ("category"); w.str (dc.name.c ());
			w.key ("motifs"); w.beginArr (true); for (int m = 0; m < dc.motifs.size (); m++) w.str (dc.motifs[m].name.c ()); w.endArr ();
			w.endObj ();
		}
		w.endArr ();
		w.key ("userStyles"); w.beginArr (true); for (int i = 0; i < p.userDrumStyles.size (); i++) w.str (p.userDrumStyles[i].name.c ()); w.endArr ();
	}
	else if (!strcmp (k, "melodic"))
	{
		wNames (w, "contours (MelodicLine Contour)", g_contourNames, 9);
		wNames (w, "anchors (MelodicLine Anchor)", g_anchorNames, 6);
		wNames (w, "variations (MelodicLine Variation)", g_variationNames, 5);
		w.key ("userLines"); w.beginArr (true); for (int i = 0; i < p.userMelodicLines.size (); i++) w.str (p.userMelodicLines[i].name.c ()); w.endArr ();
	}
	else if (!strcmp (k, "cadences")) wNames (w, "styles (add_cadence style)", g_cadenceStyles, CADENCE_STYLE_COUNT);
	else if (!strcmp (k, "modes"))
	{
		wNames (w, "modes (set_song mode)", g_modeNames, MODE_COUNT);
		wNames (w, "colours (Pattern DiatonicColour)", g_colourNames, 5);
		wNames (w, "suspensions (Pattern Suspension)", g_suspensionNames, 3);
		wNames (w, "modeOverrides (Pattern ModeOverride)", g_modeOverrideNames, 6);
		wNames (w, "moods", g_moodNames, MOOD_COUNT);
	}
	else if (!strcmp (k, "automation_params"))
	{
		static const char *const apn[9] = { "volume (0..1.5)", "pan (-1..1)", "expression (0..1)", "modulation (0..1)", "sustain (0/1)", "reverb (0..1)", "chorus (0..1)", "pitchbend (-1..1)", "staccato (0..1)" };
		wNames (w, "params", apn, 9);
	}
	else { w.endObj (); return e.set ("unknown kind '%s': instruments, drum_kits, chord_qualities, accompaniment_styles, drum_styles, melodic, cadences, modes, automation_params", k); }
	w.endObj ();
	return true;
}

// the module kinds, by their file name (or a few words)
static int kindOf (const char *s)
{
	for (int k = 0; k < M_KINDS; k++) if (!strcasecmp (s, moduleTypeName (k))) return k;
	static const struct { const char *n; int k; } al[] = { { "riff", M_PLAYRIFF }, { "chord", M_PATTERN }, { "drums", M_DRUMKIT }, { "drum", M_DRUMKIT },
		{ "accompaniment", M_ARTICULATION }, { "articulation", M_ARTICULATION }, { "melodic_line", M_MELODICLINE }, { "line", M_MELODICLINE },
		{ "polyrhythm", M_POLYDRUM }, { "melodic_rings", M_MELODICPOLY }, { "poly_chords", M_POLYCHORD }, { "generator", M_GENERATOR } };
	for (unsigned i = 0; i < sizeof al / sizeof al[0]; i++) if (!strcasecmp (s, al[i].n)) return al[i].k;
	return -1;
}
static bool kindFits (int kind, int trackType)
{
	if (trackType == TRACK_CHORD) return kind == M_PATTERN || kind == M_CADENCE || kind == M_POLYCHORD;
	if (kind == M_PATTERN || kind == M_CADENCE) return false;
	if (trackType == TRACK_DRUM) return kind == M_DRUMKIT || kind == M_POLYDRUM || kind == M_PLAYRIFF || kind == M_GENERATOR;
	return kind != M_DRUMKIT && kind != M_POLYDRUM;
}
static bool t_types (const JV &a, json::Writer &w, ToolErr &e)
{
	(void) a; (void) e;
	static const char *const what[M_KINDS] = {
		"a riff: explicit notes (set_notes, MIDI pitches)", "a chord of the chord track (degree-locked or absolute) and how it is played",
		"a drum groove: a built-in style, a catalog motif (set_drum_pattern) or a custom grid", "a cadence: several chords in one block (chord track)",
		"a melodic line: the rhythm of up to 3 voices; the pitches follow the harmony", "drum polyrhythm: euclidean rings E(k,n) per lane",
		"melodic rings: euclidean rings per voice, pitches from the harmony", "poly chords: chords played by euclidean rings",
		"an accompaniment: plays whatever chord the chord track has (style, octave, voicing)", "a generator plugin's block (KotonGenerator, plugin id)" };
	w.beginObj ();
	w.key ("types"); w.beginArr ();
	for (int k = 0; k < M_KINDS; k++)
	{
		w.beginObj (true); w.key ("type"); w.str (moduleTypeName (k)); w.key ("what"); w.str (what[k]);
		w.key ("tracks"); w.beginArr (true);
		if (kindFits (k, TRACK_INSTRUMENT)) w.str ("instrument");
		if (kindFits (k, TRACK_DRUM)) w.str ("drums");
		if (kindFits (k, TRACK_CHORD)) w.str ("chords");
		w.endArr (); w.endObj ();
	}
	w.endArr ();
	if (g_plug && g_plug->available ())
	{
		w.key ("generatorPlugins"); w.beginArr (true);
		for (int i = 0; i < g_plug->count (); i++) if (g_plug->info (i).kind == KP_GENERATOR) w.str (g_plug->info (i).id.c ());
		w.endArr ();
	}
	w.endObj ();
	return true;
}
static int firstTrackFor (int kind)
{
	for (int t = 0; t < g_doc.p.tracks.size (); t++) if (kindFits (kind, g_doc.p.tracks[t].type)) return t;
	return -1;
}
static bool t_describe (const JV &a, json::Writer &w, ToolErr &e)
{
	int kind = kindOf (argStr (a, "type"));
	if (kind < 0) return e.set ("unknown type '%s' (list_module_types)", argStr (a, "type"));
	w.beginObj ();
	w.key ("type"); w.str (moduleTypeName (kind));
	if (kind == M_PLAYRIFF) { w.key ("fields"); w.raw ("{\"$type\":\"PlayRiff\",\"RiffId\":\"<the riff>\"}"); w.key ("note"); w.str ("a riff's notes: set_notes (midi, beat, dur in beats from the block's start); its length: set_notes length_beats"); }
	else if (kind == M_GENERATOR) { w.key ("note"); w.str ("add_module type KotonGenerator with plugin (a generator plugin id) and length_beats; its parameters: set_plugin_params where=generator"); }
	else
	{
		int t = argHas (a, "track") ? argInt (a, "track", -1) : firstTrackFor (kind);
		if (t < 0 || t >= g_doc.p.tracks.size ()) t = firstTrackFor (kind);
		Module *m = t >= 0 ? newModule (kind, t) : 0;
		if (m) { w.key ("defaults"); writeModuleJson (w, *m); delete m; }
		static const char *const notes[M_KINDS] = { 0,
			"Root 0..11 (pitch class), Quality (list_catalog chord_qualities), Degree -1 absolute or 0..6 (locked to the key: root/quality follow DiatonicColour/Suspension/ModeOverride), BeatsPerBar = its length in beats (x Repeats), Style (accompaniment_styles) when the chord track is heard, Octave, Inversion. Prefer set_chords / set_chord to change chords.",
			"BeatsPerBar x Repeats = length in beats; Style (drum_styles; the last = custom grid), Density 0..3, FillLast; a catalog motif: set_drum_pattern; custom hits: set_notes (midi drum keys or lanes).",
			"CadenceStyle (cadences), StartDegree 0..6, Measures, ChordsPerMeasure, Chords [...]: prefer add_cadence.",
			"BeatsPerBar = its whole length in beats; VoiceCount 1..3; Contour/Anchor/Variation (list_catalog melodic); RegisterShift (octaves), Amplitude, TensionSlope; its rhythm: set_notes with row = voice 0..2.",
			"Beats (cycle), BeatsPerBar, Repeats; Layers [{Lane (drum lane), Hits, Steps, Rotation, AccentLane, Muted}].",
			"Beats, BeatsPerBar, Repeats; Layers [{Voice, Hits, Steps, Rotation, Octave, Legato, Muted}].",
			"CycleBeats, Beats (whole length), Chords [{Root, Quality, Degree, Beats...}], Layers [{Hits, Steps, Rotation, Octave, ToneIndex, Legato}].",
			"Beats (the cell), LengthBeats (the whole block), Style (accompaniment_styles; the last = custom grid: set_notes grid=custom, row = customVoiceRows), Octave, Inversion, OpenVoicing, Bass, BassPerBeat.",
			0 };
		if (notes[kind]) { w.key ("note"); w.str (notes[kind]); }
	}
	w.endObj ();
	return true;
}
static void wParams (json::Writer &w, const PlugInfo &pi, const JV *vals)
{
	w.key ("params"); w.beginArr ();
	for (int k = 0; k < pi.params.size (); k++)
	{
		const PlugParam &pp = pi.params[k];
		w.beginObj (true);
		w.key ("id"); w.str (pp.id.c ()); w.key ("name"); w.str (pp.name.c ());
		if (!pp.unit.empty ()) { w.key ("unit"); w.str (pp.unit.c ()); }
		w.key ("min"); w.num (pp.min, 4); w.key ("max"); w.num (pp.max, 4); w.key ("default"); w.num (pp.def, 4);
		if (pp.choices.size ()) { w.key ("choices"); w.beginArr (true); for (int c = 0; c < pp.choices.size (); c++) w.str (pp.choices[c].c ()); w.endArr (); }
		if (vals && vals->has (pp.id.c ())) { w.key ("value"); w.num ((*vals)[pp.id.c ()].asDouble (pp.def), 4); }
		w.endObj ();
	}
	w.endArr ();
}
static bool t_plugins (const JV &a, json::Writer &w, ToolErr &e)
{
	(void) e;
	const char *kind = argStr (a, "kind");
	int want = !strcmp (kind, "instrument") ? KP_INSTRUMENT : !strcmp (kind, "effect") ? KP_EFFECT : !strcmp (kind, "generator") ? KP_GENERATOR : -1;
	w.beginObj ();
	w.key ("available"); w.boolean (g_plug && g_plug->available ());
	w.key ("plugins"); w.beginArr ();
	for (int i = 0; g_plug && g_plug->available () && i < g_plug->count (); i++)
	{
		const PlugInfo &pi = g_plug->info (i);
		if (want >= 0 && pi.kind != want) continue;
		w.beginObj ();
		w.key ("id"); w.str (pi.id.c ()); w.key ("name"); w.str (pi.name.c ());
		w.key ("kind"); w.str (pi.kind == KP_INSTRUMENT ? "instrument" : pi.kind == KP_EFFECT ? "effect" : "generator");
		if (!pi.text.empty ()) { w.key ("about"); w.str (pi.text.c ()); }
		if (argBool (a, "with_params", false)) wParams (w, pi, 0);
		else { w.key ("paramCount"); w.num (pi.params.size ()); }
		w.endObj ();
	}
	w.endArr ();
	w.endObj ();
	return true;
}

// -- the song --
static bool t_tempo (const JV &a, json::Writer &w, ToolErr &e)
{
	double bpm = argNum (a, "bpm", 0);
	if (bpm < 20 || bpm > 400) return e.set ("bpm must be 20..400");
	Project &p = g_doc.p;
	if (!p.tempo.size ()) { TempoChange t; t.beat = 0; t.bpm = 120; p.tempo.push (t); }
	if (argHas (a, "bar") && posBeat (a, 0) > 1e-6)
	{
		double at = posBeat (a, 0);
		int k = 1; while (k < p.tempo.size () && p.tempo[k].beat < at - 1e-6) k++;
		if (k < p.tempo.size () && fabs (p.tempo[k].beat - at) < 1e-6) p.tempo[k].bpm = bpm;
		else { TempoChange t; t.beat = at; t.bpm = bpm; p.tempo.insert (k, t); }
	}
	else p.tempo[0].bpm = bpm;
	if (argBool (a, "clear_changes", false)) while (p.tempo.size () > 1) p.tempo.removeAt (p.tempo.size () - 1);
	w.beginObj (); w.key ("bpm"); w.num (p.mainBpm (), 2); w.key ("tempoChanges"); w.num (p.tempo.size () - 1); w.endObj ();
	return true;
}
static bool t_song (const JV &a, json::Writer &w, ToolErr &e)
{
	Project &p = g_doc.p;
	// the key: its tonic and mode (a change transposes the song, or the chords keep their degrees)
	if (argHas (a, "tonic") || argHas (a, "mode"))
	{
		Key nk = p.key;
		if (argHas (a, "tonic"))
		{
			const char *s = argStr (a, "tonic");
			int pc = pitchClassOf (a["tonic"]);
			if (pc < 0) return e.set ("unknown tonic '%s' (C, F#, Bb, Do, Ré...)", s);
			// its spelling: the letter given, its accidental
			static const int letterPc[7] = { 0, 2, 4, 5, 7, 9, 11 };
			char c0 = (char) (s[0] | 0x20);
			int letter = c0 == 'c' ? 0 : c0 == 'd' ? 1 : c0 == 'e' ? 2 : c0 == 'f' ? 3 : c0 == 'g' ? 4 : c0 == 'a' ? 5 : c0 == 'b' ? 6 : -1;
			if (!strncasecmp (s, "do", 2)) letter = 0; else if (!strncasecmp (s, "r", 1)) letter = 1; else if (!strncasecmp (s, "mi", 2)) letter = 2;
			else if (!strncasecmp (s, "fa", 2)) letter = 3; else if (!strncasecmp (s, "sol", 3)) letter = 4; else if (!strncasecmp (s, "la", 2)) letter = 5;
			else if (!strncasecmp (s, "si", 2)) letter = 6;
			if (letter < 0) return e.set ("unknown tonic '%s'", s);
			int acc = imod (pc - letterPc[letter] + 6, 12) - 6;
			if (acc < -1 || acc > 1) return e.set ("tonic '%s': one sharp or flat at most", s);
			nk.tonicLetter = letter; nk.accidental = acc;
		}
		if (argHas (a, "mode"))
		{
			int m = nameIndex (a["mode"], g_modeNames, MODE_COUNT);
			const char *ms = argStr (a, "mode");
			if (m < 0 && (!strcasecmp (ms, "major") || !strcasecmp (ms, "majeur"))) m = 0;
			if (m < 0 && (!strcasecmp (ms, "minor") || !strcasecmp (ms, "mineur"))) m = 1;
			if (m < 0) return e.set ("unknown mode (list_catalog modes: an index or a name)");
			nk.fullMode = m; nk.mode = modeScale (m)[2] == 3 ? 1 : 0;
		}
		if (nk.tonicLetter != p.key.tonicLetter || nk.accidental != p.key.accidental || effectiveMode (nk) != effectiveMode (p.key))
		{
			if (argBool (a, "transpose", true)) transposeProject (p, nk, 0, effectiveMode (nk));
			else { Key old = p.key; p.key = nk; resolveChordDegrees (p, old); }
		}
		else p.key = nk;
	}
	if (argHas (a, "time_signature"))
	{
		int n = 0, d = 0;
		if (sscanf (argStr (a, "time_signature"), "%d/%d", &n, &d) != 2 || n < 1 || n > 32 || (d != 2 && d != 4 && d != 8 && d != 16))
			return e.set ("time_signature: \"3/4\", \"6/8\"... (denominator 2, 4, 8 or 16)");
		p.timeSigNum = n; p.timeSigDen = d;
	}
	if (argHas (a, "bpm")) { double b = argNum (a, "bpm", 120); if (b < 20 || b > 400) return e.set ("bpm must be 20..400"); if (!p.tempo.size ()) { TempoChange t; t.beat = 0; t.bpm = b; p.tempo.push (t); } p.tempo[0].bpm = b; }
	if (argHas (a, "swing")) { double s = argNum (a, "swing", 0); p.swingPercent = s <= 50 ? 0 : dmin (75, s); }
	if (argHas (a, "humanize")) p.humanizePercent = iclamp (argInt (a, "humanize", 0), 0, 100);
	if (argHas (a, "agogic")) p.agogicPercent = iclamp (argInt (a, "agogic", 0), 0, 100);
	if (argHas (a, "pickup_beats")) p.pickupBeats = dmax (0, argNum (a, "pickup_beats", 0));
	if (argHas (a, "length_bars")) p.minBeats = imax (1, argInt (a, "length_bars", 8)) * barBeatsOf (p);
	int ci = p.chordTrackIndex ();
	if (ci >= 0) revoiceTrack (p.tracks[ci]);
	w.beginObj ();
	w.key ("bpm"); w.num (p.mainBpm (), 2);
	w.key ("timeSignature"); { char b[16]; snprintf (b, sizeof b, "%d/%d", p.timeSigNum, p.timeSigDen); w.str (b); }
	wKey (w);
	w.key ("swing"); w.num (p.swingPercent, 1); w.key ("humanize"); w.num (p.humanizePercent); w.key ("agogic"); w.num (p.agogicPercent);
	w.endObj ();
	return true;
}
static bool t_marker (const JV &a, json::Writer &w, ToolErr &e)
{
	Project &p = g_doc.p;
	if (!argHas (a, "bar")) return e.set ("'bar' is required");
	double at = posBeat (a, 0);
	const char *name = argStr (a, "name");
	int k = -1;
	for (int i = 0; i < p.markers.size (); i++) if (fabs (p.markers[i].beat - at) < 0.01) k = i;
	if (k >= 0) { if (!name[0]) p.markers.removeAt (k); else p.markers[k].name = name; }
	else if (name[0]) { Marker m; m.beat = at; m.name = name; int j = 0; while (j < p.markers.size () && p.markers[j].beat < at) j++; p.markers.insert (j, m); }
	w.beginObj (); w.key ("markers"); w.num (p.markers.size ()); w.endObj ();
	return true;
}

// -- tracks --
static bool soundArgs (const JV &a, Track &tr, ToolErr &e)
{
	if (argHas (a, "program"))
	{
		int pr = a["program"].isNum () ? a["program"].asInt (-1) : -1;
		if (pr < 0) { const char *n[128]; for (int i = 0; i < 128; i++) n[i] = g_names.gm[i]; pr = nameIndex (a["program"], n, 128); }
		if (pr < 0 || pr > 127) return e.set ("program: a General MIDI program 0..127 or its name (list_catalog instruments)");
		tr.instrument = pr;
		if (!argHas (a, "instrument_plugin")) { tr.instrumentPlugin.id = ""; tr.instrumentPlugin.state = ""; }
	}
	if (argHas (a, "drum_kit")) tr.drumKit = imax (0, argInt (a, "drum_kit", 0));
	if (argHas (a, "instrument_plugin"))
	{
		const char *id = argStr (a, "instrument_plugin");
		if (id[0])
		{
			const PlugInfo *pi = g_plug && g_plug->available () ? g_plug->find (id) : 0;
			if (!pi || pi->kind != KP_INSTRUMENT) return e.set ("'%s' is not an instrument plugin (list_plugins kind=instrument)", id);
			tr.instrumentPlugin.id = pi->id; tr.instrumentPlugin.state = ""; tr.instrumentPlugin.enabled = true;
		}
		else { tr.instrumentPlugin.id = ""; tr.instrumentPlugin.state = ""; }
	}
	return true;
}
static bool t_addTrack (const JV &a, json::Writer &w, ToolErr &e)
{
	const char *ty = argStr (a, "type", "instrument");
	int type = !strcmp (ty, "drums") || !strcmp (ty, "drum") ? TRACK_DRUM : TRACK_INSTRUMENT;
	if (!strcmp (ty, "chords")) return e.set ("the song has one chord track; it cannot be added");
	char nm[64]; snprintf (nm, sizeof nm, "%s", argStr (a, "name", type == TRACK_DRUM ? TR ("Drums") : ""));
	if (!nm[0]) snprintf (nm, sizeof nm, TR ("Track %d"), g_doc.p.tracks.size ());
	Track probe; probe.type = type;
	if (!soundArgs (a, probe, e)) return false;
	int t = g_doc.addTrack (nm, type, probe.instrument);
	Track &tr = g_doc.p.tracks[t];
	tr.drumKit = probe.drumKit; tr.instrumentPlugin = probe.instrumentPlugin;
	if (argHas (a, "volume")) tr.volume = dmax (0, dmin (1.5, argNum (a, "volume", 1)));
	if (argHas (a, "pan")) tr.pan = dmax (-1, dmin (1, argNum (a, "pan", 0)));
	g_doc.selTrack = t;
	wTrackBrief (w, t, false);
	return true;
}
static bool t_updateTrack (const JV &a, json::Writer &w, ToolErr &e)
{
	int t; if (!trackArg (a, t, e)) return false;
	Track &tr = g_doc.p.tracks[t];
	if (argHas (a, "name") && argStr (a, "name")[0]) tr.name = argStr (a, "name");
	if (tr.type != TRACK_CHORD && !soundArgs (a, tr, e)) return false;
	if (argHas (a, "volume")) tr.volume = dmax (0, dmin (1.5, argNum (a, "volume", 1)));
	if (argHas (a, "pan")) tr.pan = dmax (-1, dmin (1, argNum (a, "pan", 0)));
	if (argHas (a, "mute")) tr.mute = argBool (a, "mute", false);
	if (argHas (a, "solo")) tr.solo = argBool (a, "solo", false);
	if (argHas (a, "reverb")) tr.reverbOffset = iclamp (argInt (a, "reverb", DEFAULT_REVERB), 0, 127) - DEFAULT_REVERB;
	if (argHas (a, "reverb_bus_send")) tr.reverbBusSend = dmax (0, dmin (1, argNum (a, "reverb_bus_send", 0)));
	wTrackBrief (w, t, false);
	return true;
}
static bool t_moveTrack (const JV &a, json::Writer &w, ToolErr &e)
{
	int t; if (!trackArg (a, t, e)) return false;
	int to = argInt (a, "to", t);
	if (g_doc.p.tracks[t].type == TRACK_CHORD) return e.set ("the chord track stays last");
	int ci = g_doc.p.chordTrackIndex ();
	int most = (ci >= 0 ? ci : g_doc.p.tracks.size ()) - 1;
	to = iclamp (to, 0, most);
	while (t < to) { g_doc.moveTrack (t, 1); t++; }
	while (t > to) { g_doc.moveTrack (t, -1); t--; }
	g_doc.sel = Selection (); g_doc.selTrack = t;
	w.beginObj (); w.key ("track"); w.num (t); w.endObj ();
	return true;
}
static bool t_deleteTrack (const JV &a, json::Writer &w, ToolErr &e)
{
	int t; if (!trackArg (a, t, e)) return false;
	if (g_doc.p.tracks[t].type == TRACK_CHORD) return e.set ("the chord track cannot be deleted (delete its blocks instead)");
	g_doc.removeTrack (t);
	g_doc.pruneRiffs ();
	w.beginObj (); w.key ("tracks"); w.num (g_doc.p.tracks.size ()); w.endObj ();
	return true;
}
static bool t_automation (const JV &a, json::Writer &w, ToolErr &e)
{
	int t; if (!trackArg (a, t, e)) return false;
	Track &tr = g_doc.p.tracks[t];
	static const char *const apn[9] = { "volume", "pan", "expression", "modulation", "sustain", "reverb", "chorus", "pitchbend", "staccato" };
	int prm = nameIndex (a["param"], apn, 9);
	if (prm < 0) return e.set ("param: volume, pan, expression, modulation, sustain, reverb, chorus, pitchbend, staccato");
	Vec<AutomationPoint> pts;
	for (const JV *q = a["points"].first (); q; q = q->next)
	{
		AutomationPoint ap; ap.beat = posBeat (*q, argNum (*q, "abs_beat", 0)); ap.value = argNum (*q, "value", 0);
		int k = 0; while (k < pts.size () && pts[k].beat <= ap.beat) k++;
		pts.insert (k, ap);
	}
	if (prm == AP_VOLUME)
	{
		tr.volumeAutomation.clear ();
		for (int k = 0; k < pts.size (); k++) { VolumePoint v; v.beat = pts[k].beat; v.volume = dmax (0, dmin (1.5, pts[k].value)); tr.volumeAutomation.push (v); }
	}
	else
	{
		int l = -1;
		for (int i = 0; i < tr.lanes.size (); i++) if (tr.lanes[i].param == prm) l = i;
		if (!pts.size ()) { if (l >= 0) tr.lanes.removeAt (l); }
		else { if (l < 0) { tr.lanes.add ().param = prm; l = tr.lanes.size () - 1; } tr.lanes[l].points = pts; tr.lanes[l].enabled = true; }
	}
	w.beginObj (); w.key ("param"); w.str (apn[prm]); w.key ("points"); w.num (pts.size ()); w.endObj ();
	return true;
}

// -- blocks --
static void afterBlockEdit (int t) { if (t >= 0 && t < g_doc.p.tracks.size () && g_doc.p.tracks[t].type == TRACK_CHORD) revoiceTrack (g_doc.p.tracks[t]); }
// the fields patched into a module: -> the new module (the old one deleted), 0 with a message
static Module *patchModule (const Module &m, const JV &fields, ToolErr &e)
{
	json::Writer cur (false);
	writeModuleJson (cur, m);
	json::Doc base;
	if (!base.parse (cur.data (), cur.size ())) { e.set ("internal: the block's JSON"); return 0; }
	json::Writer merged (false);
	mergeWrite (merged, base.root (), &fields);
	json::Doc d;
	if (!d.parse (merged.data (), merged.size ())) { e.set ("internal: the merged JSON"); return 0; }
	// the type and the id stay
	if (strcmp (d.root ()["$type"].asStr (""), m.typeName ())) { e.set ("a block's $type cannot change (delete it, add another)"); return 0; }
	Module *n = readModuleJson (d.root ());
	if (!n) { e.set ("the fields do not make a %s", m.typeName ()); return 0; }
	n->id = m.id;
	return n;
}
static void replaceModule (int t, int i, Module *n)
{
	double old = g_doc.itemLen (t, i);
	delete g_doc.p.tracks[t].items[i].module;
	g_doc.p.tracks[t].items[i].module = n;
	g_doc.lengthChanged (t, i, old);
	afterBlockEdit (t);
}
static bool t_addModule (const JV &a, json::Writer &w, ToolErr &e)
{
	int t; if (!trackArg (a, t, e)) return false;
	int kind = kindOf (argStr (a, "type"));
	if (kind < 0) return e.set ("unknown type '%s' (list_module_types)", argStr (a, "type"));
	Track &tr = g_doc.p.tracks[t];
	if (!kindFits (kind, tr.type)) return e.set ("a %s does not go on a %s track", moduleTypeName (kind), trackTypeName (tr.type));
	Module *m = 0;
	if (kind == M_GENERATOR)
	{
		const char *id = argStr (a, "plugin");
		const PlugInfo *pi = g_plug && g_plug->available () ? g_plug->find (id) : 0;
		if (!pi || pi->kind != KP_GENERATOR) return e.set ("'plugin': a generator plugin id (list_plugins kind=generator)");
		GeneratorModule *gm = new GeneratorModule; gm->id = newId (); gm->generatorId = pi->id;
		gm->durationBeats = dmax (1, argNum (a, "length_beats", 4 * barBeatsOf (g_doc.p)));
		m = gm;
	}
	else
	{
		m = newModule (kind, t);
		if (!m) return e.set ("cannot make a %s", moduleTypeName (kind));
		if (kind == M_PLAYRIFF)
		{
			Riff *r = g_doc.p.riffById (((PlayRiffModule *) m)->riffId);
			if (r && argHas (a, "name")) r->name = argStr (a, "name");
			if (r && argHas (a, "length_beats")) r->lengthSlices = imax (1, iround (argNum (a, "length_beats", 4) * r->spq));
		}
	}
	if (argHas (a, "fields") && a["fields"].isObj ())
	{
		Module *n = patchModule (*m, a["fields"], e);
		delete m;
		if (!n) { g_doc.pruneRiffs (); return false; }
		m = n;
	}
	double at = posBeat (a, -1);
	int i = at < 0 ? g_doc.append (t, m) : g_doc.place (t, m, at);
	afterBlockEdit (t);
	g_doc.sel.track = t; g_doc.sel.item = i; g_doc.selTrack = t;
	w.beginObj (); w.key ("added"); wItemBrief (w, t, i); w.endObj ();
	return true;
}
static bool t_updateModule (const JV &a, json::Writer &w, ToolErr &e)
{
	int t, i; if (!trackArg (a, t, e) || !itemArg (a, t, i, e)) return false;
	if (!a["fields"].isObj ()) return e.set ("'fields': an object of the block's fields to change (get_module)");
	Module *n = patchModule (*g_doc.p.tracks[t].items[i].module, a["fields"], e);
	if (!n) return false;
	if (n->kind == M_PATTERN && (a["fields"].has ("Degree") || a["fields"].has ("DiatonicColour") || a["fields"].has ("Suspension") || a["fields"].has ("ModeOverride")))
	{ PatternModule *pg = (PatternModule *) n; if (pg->degree >= 0) applyDiatonic (*pg, g_doc.p.key); }
	replaceModule (t, i, n);
	w.beginObj (); w.key ("block"); wItemBrief (w, t, i); w.endObj ();
	return true;
}
static bool t_moveModule (const JV &a, json::Writer &w, ToolErr &e)
{
	int t, i; if (!trackArg (a, t, e) || !itemArg (a, t, i, e)) return false;
	int to = argHas (a, "to_track") ? argInt (a, "to_track", t) : t;
	if (to < 0 || to >= g_doc.p.tracks.size ()) return e.set ("to_track %d does not exist", to);
	double at = posBeat (a, g_doc.itemStart (t, i));
	if (to == t && !argBool (a, "push", false))
	{
		g_doc.moveItem (t, i, at);
		afterBlockEdit (t);
		w.beginObj (); w.key ("block"); wItemBrief (w, t, i); w.key ("note"); w.str ("moved between its neighbours (clamped); push=true to move it past them"); w.endObj ();
		return true;
	}
	Module *m = g_doc.p.tracks[t].items[i].module;
	if (!kindFits (m->kind, g_doc.p.tracks[to].type)) return e.set ("a %s does not go on a %s track", m->typeName (), trackTypeName (g_doc.p.tracks[to].type));
	Module *c = m->clone ();
	g_doc.removeItem (t, i);
	int k = g_doc.place (to, c, at);
	afterBlockEdit (t); afterBlockEdit (to);
	g_doc.sel.track = to; g_doc.sel.item = k;
	w.beginObj (); w.key ("track"); w.num (to); w.key ("block"); wItemBrief (w, to, k); w.endObj ();
	return true;
}
static bool t_copyModule (const JV &a, json::Writer &w, ToolErr &e)
{
	int t, i; if (!trackArg (a, t, e) || !itemArg (a, t, i, e)) return false;
	int to = argHas (a, "to_track") ? argInt (a, "to_track", t) : t;
	if (to < 0 || to >= g_doc.p.tracks.size ()) return e.set ("to_track %d does not exist", to);
	const Module *m = g_doc.p.tracks[t].items[i].module;
	if (!kindFits (m->kind, g_doc.p.tracks[to].type)) return e.set ("a %s does not go on a %s track", m->typeName (), trackTypeName (g_doc.p.tracks[to].type));
	int times = iclamp (argInt (a, "times", 1), 1, 64);
	double at = posBeat (a, g_doc.itemStart (t, i) + g_doc.itemLen (t, i));
	bool share = argBool (a, "share_riff", false);
	int k = -1;
	for (int n = 0; n < times; n++)
	{
		Module *c = m->clone ();
		c->id = newId ();
		if (c->kind == M_PLAYRIFF && !share)
		{
			PlayRiffModule *pr = (PlayRiffModule *) c;
			const Riff *r = g_doc.p.riffById (pr->riffId);
			if (r) { Riff nr = *r; nr.id = newId (); pr->riffId = nr.id; g_doc.p.riffs.push (nr); }
		}
		double len = moduleBeats (c, g_doc.p);
		k = g_doc.place (to, c, at);
		at += len;
	}
	afterBlockEdit (to);
	g_doc.sel.track = to; g_doc.sel.item = k;
	w.beginObj (); w.key ("copies"); w.num (times); w.key ("last"); wItemBrief (w, to, k); w.endObj ();
	return true;
}
static bool t_deleteModule (const JV &a, json::Writer &w, ToolErr &e)
{
	int t, i; if (!trackArg (a, t, e)) return false;
	Vec<int> idx;
	if (a["items"].isArr ()) for (const JV *v = a["items"].first (); v; v = v->next) idx.push (v->asInt (-1));
	else { if (!itemArg (a, t, i, e)) return false; idx.push (i); }
	idx.sort ([] (const int &x, const int &y) { return x > y; });
	int n = 0;
	for (int k = 0; k < idx.size (); k++)
	{
		if (idx[k] < 0 || idx[k] >= g_doc.p.tracks[t].items.size () || (k && idx[k] == idx[k - 1])) continue;
		g_doc.removeItem (t, idx[k]); n++;
	}
	if (argBool (a, "close_gaps", false))
		for (int k = 0; k < g_doc.p.tracks[t].items.size (); k++) g_doc.p.tracks[t].items[k].silenceBefore = 0;
	afterBlockEdit (t);
	g_doc.pruneRiffs ();
	w.beginObj (); w.key ("deleted"); w.num (n); w.key ("blocks"); w.num (g_doc.p.tracks[t].items.size ()); w.endObj ();
	return true;
}
// notes of a riff (MIDI), a drum grid (MIDI drum keys or lanes), a melodic line's rhythm (rows = voices), a chord's /
// an accompaniment's custom or melodic grid (rows)
static bool t_setNotes (const JV &a, json::Writer &w, ToolErr &e)
{
	int t, i; if (!trackArg (a, t, e) || !itemArg (a, t, i, e)) return false;
	Project &p = g_doc.p;
	Module *m = p.tracks[t].items[i].module;
	if (!a["notes"].isArr ()) return e.set ("'notes': [{midi | row, beat, dur}], beat from the block's start");
	double oldLen = g_doc.itemLen (t, i);
	int spq = SPQ;
	Vec<RiffNote> nn;
	for (const JV *q = a["notes"].first (); q; q = q->next)
	{
		int v;
		if (m->kind == M_PLAYRIFF || (m->kind == M_DRUMKIT && argHas (*q, "midi")))
		{
			int midi = argInt (*q, "midi", -1);
			if (midi < 12 || midi > 107) return e.set ("midi %d: 12..107", midi);
			v = m->kind == M_DRUMKIT ? laneForKey (midi) : midi - 12;
			if (v < 0) return e.set ("midi %d is no drum lane (list_catalog drum_kits)", midi);
		}
		else if (m->kind == M_DRUMKIT && argHas (*q, "drum")) { v = nameIndex ((*q)["drum"], g_laneNames, DRUM_LANES); if (v < 0) return e.set ("unknown drum lane"); }
		else v = argInt (*q, "row", argInt (*q, "lane", -1));
		if (v < 0) return e.set ("each note: midi (riff, drums), or row");
		double b = argNum (*q, "beat", 0), d = argNum (*q, "dur", 1);
		RiffNote r (v, iround (dmax (0, b) * spq), imax (1, iround (d * spq)));
		r.voice = argInt (*q, "voice", 0);
		nn.push (r);
	}
	sortNotes (nn);
	double lenBeats = argNum (a, "length_beats", 0);
	int lenSl = lenBeats > 0 ? iround (lenBeats * spq) : 0;
	bool add = argBool (a, "add", false);
	switch (m->kind)
	{
	case M_PLAYRIFF:
	{
		PlayRiffModule *pr = (PlayRiffModule *) m;
		Riff *r = p.riffById (pr->riffId);
		if (!r) return e.set ("the block's riff is missing");
		int users = 0;
		for (int u = 0; u < p.tracks.size (); u++) for (int k = 0; k < p.tracks[u].items.size (); k++)
		{ const Module *o = p.tracks[u].items[k].module; if (o && o->kind == M_PLAYRIFF && ((const PlayRiffModule *) o)->riffId == pr->riffId) users++; }
		if (users > 1 && !argBool (a, "all_copies", false))		// a shared riff: this block gets its own
		{ Riff c = *r; c.id = newId (); pr->riffId = c.id; p.riffs.push (c); r = p.riffById (pr->riffId); }
		// the riff's own resolution kept: the notes scaled to it
		int rs = r->spq > 0 ? r->spq : SPQ;
		if (!add) r->notes.clear ();
		for (int k = 0; k < nn.size (); k++) { RiffNote x = nn[k]; x.start = x.start * rs / spq; x.length = imax (1, x.length * rs / spq); x.glideFrom = x.note; r->notes.push (x); }
		sortNotes (r->notes);
		if (lenSl > 0) r->lengthSlices = lenSl * rs / spq;
		else r->lengthSlices = imax (r->lengthSlices, notes::lengthOf (r->notes));
	} break;
	case M_DRUMKIT:
	{
		DrumModule *dp = (DrumModule *) m;
		if (!drumIsCustom (*dp)) customizeDrum (*dp);
		Vec<RiffNote> cur;
		if (add) { cur = dp->custom.notes; int f = imax (1, dp->custom.spq); for (int k = 0; k < cur.size (); k++) { cur[k].start = cur[k].start * spq / f; cur[k].length = imax (1, cur[k].length * spq / f); } }
		for (int k = 0; k < nn.size (); k++) cur.push (nn[k]);
		sortNotes (cur);
		dp->style = DRUM_CUSTOM_STYLE; dp->catCategory = CUSTOM_CAT; dp->catMotif = "";
		int cell = lenSl > 0 ? lenSl : imax (dp->beatsPerBar * spq, notes::lengthOf (cur));
		dp->beatsPerBar = imax (1, iceil (cell / (double) spq - 1e-9));
		dp->custom.setNotes (cur, spq, dp->beatsPerBar * spq);
	} break;
	case M_MELODICLINE:
	{
		MelodicLineModule *ml = (MelodicLineModule *) m;
		for (int k = 0; k < nn.size (); k++) if (nn[k].note >= MelodicLineModule::MaxVoices) return e.set ("a melodic line's rows are its voices 0..2");
		int len = lenSl > 0 ? lenSl : imax (ml->beatsPerBar * spq, notes::lengthOf (nn));
		ml->beatsPerBar = imax (1, iceil (len / (double) spq - 1e-9));
		int vc = 1; for (int k = 0; k < nn.size (); k++) vc = imax (vc, nn[k].note + 1);
		ml->voiceCount = imax (ml->voiceCount, vc);
		ml->rhythm.setNotes (nn, spq, ml->beatsPerBar * spq);
	} break;
	case M_PATTERN: case M_ARTICULATION: case M_CADENCE:
	{
		bool mel = !strcmp (argStr (a, "grid", "custom"), "melodic");
		if (mel && m->kind == M_CADENCE) return e.set ("a cadence has no melodic grid");
		CustomGrid *g = m->kind == M_PATTERN ? (mel ? &((PatternModule *) m)->melodic : &((PatternModule *) m)->custom)
			: m->kind == M_ARTICULATION ? (mel ? &((ArticulationModule *) m)->melodic : &((ArticulationModule *) m)->custom)
			: &((CadenceModule *) m)->custom;
		if (!mel)
		{
			for (int k = 0; k < nn.size (); k++) if (nn[k].note >= CUSTOM_VOICE_COUNT) return e.set ("custom grid rows: 0..%d (list_catalog accompaniment_styles)", CUSTOM_VOICE_COUNT - 1);
			if (m->kind == M_PATTERN) ((PatternModule *) m)->style = CUSTOM_STYLE;
			else if (m->kind == M_ARTICULATION) ((ArticulationModule *) m)->style = CUSTOM_STYLE;
			else ((CadenceModule *) m)->style = CUSTOM_STYLE;
		}
		int cellBeats = m->kind == M_ARTICULATION ? iround (((ArticulationModule *) m)->beats) : m->kind == M_PATTERN ? ((PatternModule *) m)->beatsPerBar : ((CadenceModule *) m)->beatsPerBar;
		int len = lenSl > 0 ? lenSl : imax (cellBeats * spq, notes::lengthOf (nn));
		g->setNotes (nn, spq, len);
	} break;
	default: return e.set ("a %s has no notes of its own (update_module its fields)", m->typeName ());
	}
	g_doc.lengthChanged (t, i, oldLen);
	afterBlockEdit (t);
	w.beginObj (); w.key ("notes"); w.num (nn.size ()); w.key ("block"); wItemBrief (w, t, i); w.endObj ();
	return true;
}
static bool t_drumPattern (const JV &a, json::Writer &w, ToolErr &e)
{
	int t, i; if (!trackArg (a, t, e) || !itemArg (a, t, i, e)) return false;
	Module *m = g_doc.p.tracks[t].items[i].module;
	if (m->kind != M_DRUMKIT) return e.set ("block %d is a %s, not a DrumKit", i, m->typeName ());
	DrumModule *dp = (DrumModule *) m;
	double old = g_doc.itemLen (t, i);
	if (argHas (a, "category"))
	{
		const char *cat = argStr (a, "category"), *mo = argStr (a, "motif");
		const char *cname = cat;
		for (int c = 0; c < g_drumCatalog.cats.size (); c++) if (!strcasecmp (g_drumCatalog.cats[c].name, cat) || !strcasecmp (catDisplayName (g_drumCatalog.cats[c].name), cat)) cname = g_drumCatalog.cats[c].name;
		if (strcmp (cname, CUSTOM_CAT) && !g_drumCatalog.find (cname, mo)) return e.set ("no motif '%s' in '%s' (list_catalog drum_styles)", mo, cat);
		applyDrumCatalog (g_doc.p, *dp, cname, mo);
	}
	else if (argHas (a, "style"))
	{
		int s = nameIndex (a["style"], g_drumStyleNames, DRUM_STYLE_COUNT);
		if (s < 0) return e.set ("unknown style (list_catalog drum_styles)");
		dp->style = s; dp->catCategory = ""; dp->catMotif = "";
	}
	if (argHas (a, "density")) dp->density = iclamp (argInt (a, "density", 0), 0, 3);
	if (argHas (a, "fill_last")) dp->fillLast = argBool (a, "fill_last", false);
	if (argHas (a, "bars")) dp->repeats = imax (1, iround (argNum (a, "bars", 1) * barBeatsOf (g_doc.p) / imax (1, dp->beatsPerBar)));
	for (const JV *q = a["euclid"].first (); q; q = q->next)
	{
		int lane = argHas (*q, "drum") ? nameIndex ((*q)["drum"], g_laneNames, DRUM_LANES) : argHas (*q, "midi") ? laneForKey (argInt (*q, "midi", 36)) : argInt (*q, "lane", -1);
		if (lane < 0) return e.set ("euclid: each {lane | drum | midi, hits, steps, rotation?}");
		applyEuclideanDrum (*dp, lane, iclamp (argInt (*q, "hits", 3), 0, 64), iclamp (argInt (*q, "steps", 8), 1, 64), argInt (*q, "rotation", 0), 1);
	}
	g_doc.lengthChanged (t, i, old);
	w.beginObj (); w.key ("block"); wItemBrief (w, t, i); w.endObj ();
	return true;
}
// chords: on the chord track, from a bar, the blocks under them replaced
static bool chordArg (const JV &c, int &root, int &quality, int &degree, ToolErr &e)
{
	const Key &k = g_doc.p.key;
	degree = -1;
	if (argHas (c, "degree"))
	{
		int d = c["degree"].asInt (0);
		if (d < 1 || d > 7) return e.set ("degree: 1..7");
		degree = d - 1;
		RootQ q = diatonicChord (k, degree);
		root = q.root; quality = q.quality;
	}
	else if (argHas (c, "root"))
	{
		root = pitchClassOf (c["root"]);
		if (root < 0) return e.set ("unknown root (0..11 or C, F#, Bb, Do, Ré...)");
		quality = 0;
	}
	else return e.set ("each chord: degree (1..7) or root");
	if (argHas (c, "quality")) { quality = qualityOf (c["quality"]); if (quality < 0) return e.set ("unknown quality '%s' (list_catalog chord_qualities)", argStr (c, "quality")); }
	return true;
}
static PatternModule *chordModule (const JV &c, int beats, ToolErr &e)
{
	int root, q, deg;
	if (!chordArg (c, root, q, deg, e)) return 0;
	PatternModule *pg = makeChord (g_doc.p.key, root, q, beats);
	if (argHas (c, "inversion")) pg->inversion = iclamp (argInt (c, "inversion", 0), 0, 3);
	if (argHas (c, "octave")) pg->octave = iclamp (argInt (c, "octave", 4), 1, 7);
	return pg;
}
static bool t_setChords (const JV &a, json::Writer &w, ToolErr &e)
{
	Project &p = g_doc.p;
	int ci = p.chordTrackIndex ();
	if (ci < 0) return e.set ("the song has no chord track");
	if (!a["chords"].isArr () || !a["chords"].size ()) return e.set ("'chords': [{degree | root, quality?, beats?}]");
	int bb = barBeatsOf (p);
	double from = posBeat (a, p.trackEnd (p.tracks[ci]));
	Vec<PatternModule *> made; Vec<double> lens;
	double total = 0;
	for (const JV *c = a["chords"].first (); c; c = c->next)
	{
		double beats = argNum (*c, "beats", argHas (*c, "bars") ? argNum (*c, "bars", 1) * bb : bb);
		int bi = imax (1, iround (beats));
		PatternModule *pg = chordModule (*c, bi, e);
		if (!pg) { for (int k = 0; k < made.size (); k++) delete made[k]; return false; }
		made.push (pg); lens.push (bi); total += bi;
	}
	// what was under them goes (a block that only begins before is kept)
	Track &tr = p.tracks[ci];
	int removed = 0;
	for (int i = tr.items.size () - 1; i >= 0; i--)
	{
		double s = g_doc.itemStart (ci, i);
		if (s >= from - 1e-6 && s < from + total - 1e-6) { g_doc.removeItem (ci, i); removed++; }
	}
	double at = from; int first = -1;
	for (int k = 0; k < made.size (); k++) { int i = g_doc.place (ci, made[k], at); if (first < 0) first = i; at += lens[k]; }
	revoiceTrack (tr);
	w.beginObj ();
	w.key ("placed"); w.num (made.size ()); w.key ("replaced"); w.num (removed);
	w.key ("chords"); wChordsUnder (w, from, total);
	w.endObj ();
	return true;
}
static bool t_setChord (const JV &a, json::Writer &w, ToolErr &e)
{
	int t, i; if (!trackArg (a, t, e) || !itemArg (a, t, i, e)) return false;
	Module *m = g_doc.p.tracks[t].items[i].module;
	if (m->kind != M_PATTERN) return e.set ("block %d is a %s, not a chord (Pattern)", i, m->typeName ());
	PatternModule *pg = (PatternModule *) m;
	double old = g_doc.itemLen (t, i);
	const Key &k = g_doc.p.key;
	if (argHas (a, "degree") || argHas (a, "root"))
	{
		int root, q, deg;
		if (!chordArg (a, root, q, deg, e)) return false;
		DegColour dc = degColour (k, root, q);
		pg->root = root; pg->quality = q; pg->degree = dc.degree; pg->diatonicColour = dc.colour; pg->suspension = dc.suspension; pg->modeOverride = dc.mode;
	}
	else if (argHas (a, "quality"))
	{
		int q = qualityOf (a["quality"]);
		if (q < 0) return e.set ("unknown quality (list_catalog chord_qualities)");
		DegColour dc = degColour (k, pg->root, q);
		pg->quality = q; pg->degree = dc.degree; pg->diatonicColour = dc.colour; pg->suspension = dc.suspension; pg->modeOverride = dc.mode;
	}
	if (argHas (a, "beats")) pg->beatsPerBar = imax (1, argInt (a, "beats", 4));
	if (argHas (a, "inversion")) pg->inversion = iclamp (argInt (a, "inversion", 0), 0, 3);
	if (argHas (a, "octave")) pg->octave = iclamp (argInt (a, "octave", 4), 1, 7);
	g_doc.lengthChanged (t, i, old);
	afterBlockEdit (t);
	w.beginObj (); w.key ("block"); wItemBrief (w, t, i); w.endObj ();
	return true;
}
static bool t_cadence (const JV &a, json::Writer &w, ToolErr &e)
{
	if (g_doc.p.chordTrackIndex () < 0) return e.set ("the song has no chord track");
	int style = argHas (a, "style") ? nameIndex (a["style"], g_cadenceStyles, CADENCE_STYLE_COUNT) : 0;
	if (style < 0) return e.set ("unknown style (list_catalog cadences)");
	int start = argHas (a, "start_degree") ? iclamp (argInt (a, "start_degree", 1) - 1, 0, 6) : lastChordDegree (g_doc.p);
	int first = insertCadence (g_doc, start, style, iclamp (argInt (a, "bars", 4), 1, 64), iclamp (argInt (a, "chords_per_bar", 1), 1, 4), argInt (a, "seed", (int) ticks ()));
	if (first < 0) return e.set ("no cadence made");
	int ci = g_doc.p.chordTrackIndex ();
	double from = g_doc.itemStart (ci, first);
	w.beginObj (); w.key ("chords"); wChordsUnder (w, from, g_doc.p.trackEnd (g_doc.p.tracks[ci]) - from); w.endObj ();
	return true;
}
static bool t_chain (const JV &a, json::Writer &w, ToolErr &e)
{
	int ci = g_doc.p.chordTrackIndex ();
	if (ci < 0 || !g_doc.p.tracks[ci].items.size ()) return e.set ("the chord track has no chord to continue");
	int i = argHas (a, "item") ? argInt (a, "item", 0) : g_doc.p.tracks[ci].items.size () - 1;
	if (i < 0 || i >= g_doc.p.tracks[ci].items.size ()) return e.set ("item %d does not exist on the chord track", i);
	double from = g_doc.itemStart (ci, i) + g_doc.itemLen (ci, i);
	int last = chainProgression (g_doc, ci, i, iclamp (argInt (a, "bars", 4), 1, 32));
	revoiceTrack (g_doc.p.tracks[ci]);
	w.beginObj (); w.key ("last"); w.num (last); w.key ("chords"); wChordsUnder (w, from, g_doc.p.trackEnd (g_doc.p.tracks[ci]) - from); w.endObj ();
	return true;
}

// -- plugins: their parameters through the states the song keeps ({"v":1, "params": {id: value}}) --
struct PlugTarget { PluginSlot *slot; GeneratorModule *gen; const PlugInfo *info; };
static bool plugTarget (const JV &a, PlugTarget &pt, ToolErr &e)
{
	pt.slot = 0; pt.gen = 0; pt.info = 0;
	if (!g_plug || !g_plug->available ()) return e.set ("no plugins on this system");
	int t; if (!trackArg (a, t, e)) return false;
	Track &tr = g_doc.p.tracks[t];
	const char *where = argStr (a, "where", "instrument");
	if (!strcmp (where, "instrument"))
	{
		if (tr.instrumentPlugin.id.empty ()) return e.set ("track %d plays the SoundFont, not a plugin (update_track instrument_plugin)", t);
		pt.slot = &tr.instrumentPlugin;
	}
	else if (!strcmp (where, "insert"))
	{
		int s = argInt (a, "slot", 0);
		if (s < 0 || s >= tr.inserts.size ()) return e.set ("track %d has no insert %d", t, s);
		pt.slot = &tr.inserts[s];
	}
	else if (!strcmp (where, "generator"))
	{
		int i; if (!itemArg (a, t, i, e)) return false;
		Module *m = tr.items[i].module;
		if (m->kind != M_GENERATOR) return e.set ("block %d is not a generator", i);
		pt.gen = (GeneratorModule *) m;
	}
	else return e.set ("where: instrument, insert or generator");
	const char *id = pt.slot ? pt.slot->id.c () : pt.gen->generatorId.c ();
	pt.info = g_plug->find (id);
	if (!pt.info) return e.set ("the plugin '%s' is not installed", id);
	return true;
}
static void stateOf (const PlugTarget &pt, Str &json) { if (pt.slot) json = pt.slot->state; else moduleStateJson (*pt.gen, json); }
static bool t_getParams (const JV &a, json::Writer &w, ToolErr &e)
{
	if (g_copilotHost.savePlugins) g_copilotHost.savePlugins ();
	PlugTarget pt; if (!plugTarget (a, pt, e)) return false;
	Str st; stateOf (pt, st);
	json::Doc d; const JV *vals = 0;
	if (!st.empty () && d.parse (st.c ())) vals = d.root ().has ("params") ? &d.root ()["params"] : &d.root ();
	w.beginObj ();
	w.key ("plugin"); w.str (pt.info->id.c ()); w.key ("name"); w.str (pt.info->name.c ());
	wParams (w, *pt.info, vals);
	w.endObj ();
	return true;
}
static bool t_setParams (const JV &a, json::Writer &w, ToolErr &e)
{
	if (g_copilotHost.savePlugins) g_copilotHost.savePlugins ();
	PlugTarget pt; if (!plugTarget (a, pt, e)) return false;
	if (!a["params"].isObj ()) return e.set ("'params': {id: value} (get_plugin_params)");
	// the values checked, clamped; a choice by its name
	json::Writer pw (false);
	pw.beginObj (); pw.key ("v"); pw.num (1); pw.key ("params"); pw.beginObj ();
	int n = 0;
	for (const JV *v = a["params"].first (); v; v = v->next)
	{
		const PlugParam *pp = 0;
		for (int k = 0; k < pt.info->params.size (); k++) if (pt.info->params[k].id == v->key || pt.info->params[k].name == v->key) pp = &pt.info->params[k];
		if (!pp) return e.set ("'%s' has no parameter '%s' (get_plugin_params)", pt.info->id.c (), v->key);
		double x;
		if (v->isStr () && pp->choices.size ())
		{
			int c = -1; for (int k = 0; k < pp->choices.size (); k++) if (!strcasecmp (pp->choices[k].c (), v->asStr ())) c = k;
			if (c < 0) return e.set ("'%s': no choice '%s'", pp->id.c (), v->asStr ());
			x = pp->min + c * (pp->step > 0 ? pp->step : 1);
		}
		else x = v->asDouble (pp->def);
		x = dmax (pp->min, dmin (pp->max, x));
		pw.key (pp->id.c ()); pw.num (x, 6);
		n++;
	}
	pw.endObj (); pw.endObj ();
	json::Doc patch; patch.parse (pw.data (), pw.size ());
	Str st; stateOf (pt, st);
	json::Doc base;
	json::Writer out (false);
	if (!st.empty () && base.parse (st.c ()) && base.root ().isObj ())
	{
		// a state of flat ids: made {"v":1, "params": {...}} first
		if (!base.root ().has ("params"))
		{
			json::Writer f (false); f.beginObj (); f.key ("v"); f.num (1); f.key ("params"); f.value (base.root ()); f.endObj ();
			base.clear (); base.parse (f.data (), f.size ());
		}
		mergeWrite (out, base.root (), &patch.root ());
	}
	else out.value (patch.root ());
	if (pt.slot) pt.slot->state = out.data ();
	else setModuleStateJson (*pt.gen, out.data ());
	if (g_copilotHost.pushPlugins) g_copilotHost.pushPlugins ();
	w.beginObj (); w.key ("plugin"); w.str (pt.info->id.c ()); w.key ("set"); w.num (n); w.endObj ();
	return true;
}
static bool t_insert (const JV &a, json::Writer &w, ToolErr &e)
{
	int t; if (!trackArg (a, t, e)) return false;
	Track &tr = g_doc.p.tracks[t];
	if (tr.type == TRACK_CHORD) return e.set ("the chord track is silent: no effects");
	const char *act = argStr (a, "action", "add");
	if (!strcmp (act, "add"))
	{
		const char *id = argStr (a, "plugin");
		const PlugInfo *pi = g_plug && g_plug->available () ? g_plug->find (id) : 0;
		if (!pi || pi->kind != KP_EFFECT) return e.set ("'plugin': an effect plugin id (list_plugins kind=effect)");
		if (tr.inserts.size () >= 4) return e.set ("a track has four effects at most");
		PluginSlot ps; ps.id = pi->id; tr.inserts.push (ps);
	}
	else
	{
		if (g_copilotHost.savePlugins) g_copilotHost.savePlugins ();
		int s = argInt (a, "slot", -1);
		if (s < 0 || s >= tr.inserts.size ()) return e.set ("track %d has no insert %d", t, s);
		if (!strcmp (act, "remove")) tr.inserts.removeAt (s);
		else if (!strcmp (act, "enable")) tr.inserts[s].enabled = true;
		else if (!strcmp (act, "disable")) tr.inserts[s].enabled = false;
		else if (!strcmp (act, "move")) { int to = iclamp (argInt (a, "to", s), 0, tr.inserts.size () - 1); PluginSlot ps = tr.inserts[s]; tr.inserts.removeAt (s); tr.inserts.insert (to, ps); }
		else return e.set ("action: add, remove, enable, disable, move");
	}
	if (g_copilotHost.pushPlugins) g_copilotHost.pushPlugins ();
	wTrackBrief (w, t, false);
	return true;
}

// -- the transport, the history, the selection --
static bool t_transport (const JV &a, json::Writer &w, ToolErr &e)
{
	CopilotHost &h = g_copilotHost;
	const char *act = argStr (a, "action");
	if (!strcmp (act, "play")) { if (!h.play) return e.set ("no transport here"); h.play (posBeat (a, h.cursor ? h.cursor () : 0)); }
	else if (!strcmp (act, "stop")) { if (h.stop) h.stop (); }
	else if (!strcmp (act, "seek")) { if (!h.setCursor) return e.set ("no transport here"); h.setCursor (posBeat (a, 0)); }
	else if (!strcmp (act, "loop"))
	{
		if (!h.setLoop) return e.set ("no transport here");
		double from = posBeat (a, 0, "from_bar", "from_beat");
		double to = argHas (a, "to_bar") ? argNum (a, "to_bar", 1) * barBeatsOf (g_doc.p) : from + 4 * barBeatsOf (g_doc.p);
		if (to <= from) return e.set ("to_bar (inclusive) must not be before from_bar");
		h.setLoop (true, from, to);
	}
	else if (!strcmp (act, "loop_off")) { if (h.getLoop && h.setLoop) { bool on; double la, lb; h.getLoop (&on, &la, &lb); h.setLoop (false, la, lb); } }
	else return e.set ("action: play, stop, seek, loop, loop_off");
	return t_state (a, w, e);
}
static bool t_history (const JV &a, json::Writer &w, ToolErr &e)
{
	const char *act = argStr (a, "action");
	int n = iclamp (argInt (a, "steps", 1), 1, MAX_UNDO);
	int done = 0;
	for (int k = 0; k < n; k++)
	{
		bool ok = !strcmp (act, "redo") ? (g_copilotHost.redo ? g_copilotHost.redo () : g_doc.redo ()) : (g_copilotHost.undo ? g_copilotHost.undo () : g_doc.undo ());
		if (!ok) break;
		done++;
	}
	if (strcmp (act, "undo") && strcmp (act, "redo")) return e.set ("action: undo or redo");
	w.beginObj (); w.key (act); w.num (done); w.key ("canUndo"); w.boolean (g_doc.canUndo ()); w.key ("canRedo"); w.boolean (g_doc.canRedo ()); w.endObj ();
	return true;
}
static bool t_select (const JV &a, json::Writer &w, ToolErr &e)
{
	int t; if (!trackArg (a, t, e)) return false;
	int i = -1;
	if (argHas (a, "item") && !itemArg (a, t, i, e)) return false;
	g_doc.selTrack = t;
	if (g_copilotHost.select) g_copilotHost.select (t, i); else { g_doc.sel.track = i >= 0 ? t : -1; g_doc.sel.item = i; }
	return t_state (a, w, e);
}

static const CopilotTool s_tools[] = {
	{ "get_overview", false, "The whole song: file, tempo, meter, key, feel, length, markers, every track (index, type, sound, mix, effects) with its blocks (index, type, label, start bar/beat, length). Call it first.",
		OBJ ("", ""), t_overview },
	{ "get_state", false, "The transport and the selection: playing, playhead, cursor, loop, selected track / block, undo / redo.", OBJ ("", ""), t_state },
	{ "get_track", false, "One track in detail: its blocks and its automation.", OBJ (P_TRACK, "\"track\""), t_track },
	{ "get_module", false, "One block: every field as the file has it (the .kson \"$type\" object: change them with update_module), its riff, a generator's state.",
		OBJ (P_TRACK "," P_ITEM, "\"track\",\"item\""), t_module },
	{ "get_notes", false, "The notes a block really plays (rendered: chords, accompaniments, lines, drums, generators): MIDI pitch, beat from the block's start, bar/beat, length.",
		OBJ (P_TRACK "," P_ITEM, "\"track\",\"item\""), t_notes },
	{ "get_chords", false, "The chords in effect from a bar to a bar (the chord track as heard): name, roman numeral, place, length.",
		OBJ ("\"from_bar\":{\"type\":\"number\"},\"to_bar\":{\"type\":\"number\",\"description\":\"inclusive\"}", ""), t_chords },
	{ "list_catalog", false, "Names and indexes: instruments (GM programs), drum_kits (and drum lanes), chord_qualities, accompaniment_styles, drum_styles (with the drum catalog's categories / motifs), melodic, cadences, modes, automation_params.",
		OBJ ("\"kind\":{\"type\":\"string\",\"enum\":[\"instruments\",\"drum_kits\",\"chord_qualities\",\"accompaniment_styles\",\"drum_styles\",\"melodic\",\"cadences\",\"modes\",\"automation_params\"]}", "\"kind\""), t_catalog },
	{ "list_module_types", false, "The kinds of blocks, what each does, which tracks take them; the generator plugins.", OBJ ("", ""), t_types },
	{ "describe_module_type", false, "A kind of block's fields with the values a new one gets, and what they mean.",
		OBJ ("\"type\":{\"type\":\"string\"}," P_TRACK, "\"type\""), t_describe },
	{ "list_plugins", false, "The plugins installed (instruments, effects, generators), with their parameters when asked.",
		OBJ ("\"kind\":{\"type\":\"string\",\"enum\":[\"instrument\",\"effect\",\"generator\"]},\"with_params\":{\"type\":\"boolean\"}", ""), t_plugins },

	{ "set_tempo", true, "The tempo (BPM); with bar: a tempo change there. clear_changes drops the changes.",
		OBJ ("\"bpm\":{\"type\":\"number\"}," P_BAR ",\"clear_changes\":{\"type\":\"boolean\"}", "\"bpm\""), t_tempo },
	{ "set_song", true, "The key (tonic + mode; transpose=true moves every note, false keeps the chords' degrees), the time signature, the tempo, swing (0 or 51..75), humanize, agogic (0..100), pickup, length in bars.",
		OBJ ("\"tonic\":{\"type\":\"string\"},\"mode\":{\"type\":[\"string\",\"integer\"]},\"transpose\":{\"type\":\"boolean\"},\"time_signature\":{\"type\":\"string\"},\"bpm\":{\"type\":\"number\"},\"swing\":{\"type\":\"number\"},\"humanize\":{\"type\":\"integer\"},\"agogic\":{\"type\":\"integer\"},\"pickup_beats\":{\"type\":\"number\"},\"length_bars\":{\"type\":\"integer\"}", ""), t_song },
	{ "set_marker", true, "A section marker at a bar (a new name renames it; an empty name removes it).",
		OBJ (P_BAR ",\"name\":{\"type\":\"string\"}", "\"bar\""), t_marker },
	{ "add_track", true, "A new instrument or drum track (before the chord track): its name, a GM program (or name), a drum kit, or an instrument plugin.",
		OBJ ("\"type\":{\"type\":\"string\",\"enum\":[\"instrument\",\"drums\"]},\"name\":{\"type\":\"string\"},\"program\":{\"type\":[\"integer\",\"string\"]},\"drum_kit\":{\"type\":\"integer\"},\"instrument_plugin\":{\"type\":\"string\"},\"volume\":{\"type\":\"number\"},\"pan\":{\"type\":\"number\"}", "\"type\""), t_addTrack },
	{ "update_track", true, "A track's name, sound (program, drum_kit, instrument_plugin: \"\" = back to the SoundFont), volume (0..1.5), pan (-1..1), mute, solo, reverb (0..127), reverb_bus_send (0..1).",
		OBJ (P_TRACK ",\"name\":{\"type\":\"string\"},\"program\":{\"type\":[\"integer\",\"string\"]},\"drum_kit\":{\"type\":\"integer\"},\"instrument_plugin\":{\"type\":\"string\"},\"volume\":{\"type\":\"number\"},\"pan\":{\"type\":\"number\"},\"mute\":{\"type\":\"boolean\"},\"solo\":{\"type\":\"boolean\"},\"reverb\":{\"type\":\"integer\"},\"reverb_bus_send\":{\"type\":\"number\"}", "\"track\""), t_updateTrack },
	{ "move_track", true, "A track moved to another index (the chord track stays last).", OBJ (P_TRACK ",\"to\":{\"type\":\"integer\"}", "\"track\",\"to\""), t_moveTrack },
	{ "delete_track", true, "A track deleted with its blocks (not the chord track).", OBJ (P_TRACK, "\"track\""), t_deleteTrack },
	{ "set_automation", true, "A track's automation curve for a param (list_catalog automation_params); points [{bar, beat, value}] replace it, [] clears it.",
		OBJ (P_TRACK ",\"param\":{\"type\":\"string\"},\"points\":{\"type\":\"array\",\"items\":{\"type\":\"object\"}}", "\"track\",\"param\",\"points\""), t_automation },
	{ "set_insert", true, "A track's effect chain (4 at most): add an effect plugin, remove / enable / disable / move a slot.",
		OBJ (P_TRACK ",\"action\":{\"type\":\"string\",\"enum\":[\"add\",\"remove\",\"enable\",\"disable\",\"move\"]},\"plugin\":{\"type\":\"string\"},\"slot\":{\"type\":\"integer\"},\"to\":{\"type\":\"integer\"}", "\"track\",\"action\""), t_insert },
	{ "get_plugin_params", false, "A plugin's parameters and their values: a track's instrument plugin, one of its inserts (slot), a generator block (item).",
		OBJ (P_TRACK ",\"where\":{\"type\":\"string\",\"enum\":[\"instrument\",\"insert\",\"generator\"]},\"slot\":{\"type\":\"integer\"}," P_ITEM, "\"track\",\"where\""), t_getParams },
	{ "set_plugin_params", true, "Plugin parameters set (by id or name; a choice by its name): {params: {id: value}}.",
		OBJ (P_TRACK ",\"where\":{\"type\":\"string\",\"enum\":[\"instrument\",\"insert\",\"generator\"]},\"slot\":{\"type\":\"integer\"}," P_ITEM ",\"params\":{\"type\":\"object\"}", "\"track\",\"where\",\"params\""), t_setParams },

	{ "add_module", true, "A new block on a track at a bar (default: after its last block), set as the app sets a new one; fields: its fields to change at once (as get_module shows them). PlayRiff: name, length_beats; KotonGenerator: plugin, length_beats.",
		OBJ (P_TRACK ",\"type\":{\"type\":\"string\"}," P_BAR ",\"fields\":{\"type\":\"object\"},\"name\":{\"type\":\"string\"},\"length_beats\":{\"type\":\"number\"},\"plugin\":{\"type\":\"string\"}", "\"track\",\"type\""), t_addModule },
	{ "update_module", true, "A block's fields changed (merged into get_module's fields: objects merged, arrays replaced). The blocks after it keep their places.",
		OBJ (P_TRACK "," P_ITEM ",\"fields\":{\"type\":\"object\"}", "\"track\",\"item\",\"fields\""), t_updateModule },
	{ "set_notes", true, "A block's notes, from its start: a riff [{midi, beat, dur}] (a shared riff gets its own copy unless all_copies), drums [{midi | drum | lane, beat, dur}], a melodic line's rhythm [{row = voice, beat, dur}], a chord / accompaniment / cadence grid [{row, beat, dur}] (grid custom or melodic). add=true keeps the notes there; length_beats sets the length.",
		OBJ (P_TRACK "," P_ITEM ",\"notes\":{\"type\":\"array\",\"items\":{\"type\":\"object\"}},\"length_beats\":{\"type\":\"number\"},\"add\":{\"type\":\"boolean\"},\"grid\":{\"type\":\"string\",\"enum\":[\"custom\",\"melodic\"]},\"all_copies\":{\"type\":\"boolean\"}", "\"track\",\"item\",\"notes\""), t_setNotes },
	{ "set_drum_pattern", true, "A DrumKit block's groove: a catalog motif (category + motif), a built-in style, density, fill_last, its length in bars, euclidean hits per lane [{drum | midi | lane, hits, steps, rotation}].",
		OBJ (P_TRACK "," P_ITEM ",\"category\":{\"type\":\"string\"},\"motif\":{\"type\":\"string\"},\"style\":{\"type\":[\"string\",\"integer\"]},\"density\":{\"type\":\"integer\"},\"fill_last\":{\"type\":\"boolean\"},\"bars\":{\"type\":\"number\"},\"euclid\":{\"type\":\"array\",\"items\":{\"type\":\"object\"}}", "\"track\",\"item\""), t_drumPattern },
	{ "move_module", true, "A block moved to a bar (between its neighbours) or to another track (to_track; push=true: anywhere, the next blocks pushed).",
		OBJ (P_TRACK "," P_ITEM "," P_BAR ",\"to_track\":{\"type\":\"integer\"},\"push\":{\"type\":\"boolean\"}", "\"track\",\"item\""), t_moveModule },
	{ "copy_module", true, "A block copied (times copies, one after the other) to a bar of a track (default: right after it). A riff is copied unless share_riff.",
		OBJ (P_TRACK "," P_ITEM ",\"to_track\":{\"type\":\"integer\"}," P_BAR ",\"times\":{\"type\":\"integer\"},\"share_riff\":{\"type\":\"boolean\"}", "\"track\",\"item\""), t_copyModule },
	{ "delete_module", true, "A block (item) or several (items) deleted; the next blocks keep their places unless close_gaps.",
		OBJ (P_TRACK "," P_ITEM ",\"items\":{\"type\":\"array\",\"items\":{\"type\":\"integer\"}},\"close_gaps\":{\"type\":\"boolean\"}", "\"track\""), t_deleteModule },
	{ "set_chords", true, "Chords written on the chord track from a bar (default: after the last one), replacing the chord blocks there: [{degree 1..7 | root, quality?, beats? | bars?, inversion?, octave?}] (a degree alone: the key's chord).",
		OBJ (P_BAR ",\"chords\":{\"type\":\"array\",\"items\":{\"type\":\"object\"}}", "\"chords\""), t_setChords },
	{ "set_chord", true, "One chord block changed: degree or root, quality, beats, inversion, octave.",
		OBJ (P_TRACK "," P_ITEM ",\"degree\":{\"type\":\"integer\"},\"root\":{\"type\":[\"integer\",\"string\"]},\"quality\":{\"type\":[\"integer\",\"string\"]},\"beats\":{\"type\":\"integer\"},\"inversion\":{\"type\":\"integer\"},\"octave\":{\"type\":\"integer\"}", "\"track\",\"item\""), t_setChord },
	{ "add_cadence", true, "A cadence of a style (list_catalog cadences) appended to the chord track: bars, chords_per_bar, start_degree (1..7).",
		OBJ ("\"style\":{\"type\":[\"string\",\"integer\"]},\"bars\":{\"type\":\"integer\"},\"chords_per_bar\":{\"type\":\"integer\"},\"start_degree\":{\"type\":\"integer\"},\"seed\":{\"type\":\"integer\"}", ""), t_cadence },
	{ "chain_progression", true, "The co-pilot's progression after a chord block (default: the last one) for some bars.",
		OBJ (P_ITEM ",\"bars\":{\"type\":\"integer\"}", ""), t_chain },

	{ "transport", false, "Play (from a bar, default the cursor), stop, seek (the cursor), loop (from_bar..to_bar inclusive), loop_off.",
		OBJ ("\"action\":{\"type\":\"string\",\"enum\":[\"play\",\"stop\",\"seek\",\"loop\",\"loop_off\"]}," P_BAR ",\"from_bar\":{\"type\":\"number\"},\"to_bar\":{\"type\":\"number\"}", "\"action\""), t_transport },
	{ "history", false, "Undo or redo (steps): the user's and yours alike (each of your answers is one step).",
		OBJ ("\"action\":{\"type\":\"string\",\"enum\":[\"undo\",\"redo\"]},\"steps\":{\"type\":\"integer\"}", "\"action\""), t_history },
	{ "select", false, "A track (and a block: its editor opens below the arrangement) selected, as a click does.",
		OBJ (P_TRACK "," P_ITEM, "\"track\""), t_select },
};
static const int s_toolCount = (int) (sizeof s_tools / sizeof s_tools[0]);

// tools/list's result
static void copilotToolList (json::Writer &w)
{
	w.beginObj ();
	w.key ("tools"); w.beginArr ();
	for (int k = 0; k < s_toolCount; k++)
	{
		w.beginObj ();
		w.key ("name"); w.str (s_tools[k].name);
		w.key ("description"); w.str (s_tools[k].desc);
		json::Doc d; d.parse (s_tools[k].schema);
		w.key ("inputSchema"); w.value (d.root ());
		w.endObj ();
	}
	w.endArr ();
	w.endObj ();
}

// One call: -> its text (JSON or the error), *isError. A tool that changes the song: the turn's undo step taken first,
// the helpers' own checkpoints held while it runs, the song marked changed after.
static void copilotCall (const char *name, const JV &args, Str &text, bool *isError, bool *edited = 0)
{
	*isError = false;
	if (edited) *edited = false;
	const CopilotTool *tool = 0;
	for (int k = 0; k < s_toolCount; k++) if (!strcmp (s_tools[k].name, name)) tool = &s_tools[k];
	if (!tool) { text = "unknown tool"; *isError = true; return; }
	json::Writer w (false);
	ToolErr e;
	bool ok;
	if (tool->edits)
	{
		if (!s_turnCheckpointed) { g_doc.checkpoint (); s_turnCheckpointed = true; }
		g_doc.holdHistory = true;
		ok = tool->run (args, w, e);
		g_doc.holdHistory = false;
		// (a refused call may have changed nothing, or a little: the song is redrawn anyway, the step is there to undo it)
		g_doc.changed ();
		s_turnEdits++;
		if (edited) *edited = true;
	}
	else ok = tool->run (args, w, e);
	if (!ok) { text = e.msg[0] ? e.msg : "failed"; *isError = true; return; }
	if (!w.ok ()) { text = "out of memory"; *isError = true; return; }
	text = w.data ();
}

#undef OBJ
#undef P_TRACK
#undef P_ITEM
#undef P_BAR

} // namespace kui

#endif
