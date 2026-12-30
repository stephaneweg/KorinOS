// voice.cpp -- Grimoire : synthèse et transcription (voice.h).
#include "voice.h"
#include "mimic.h"
#include "core.h"
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <deque>
#include <memory>

namespace gr {

struct Lock { pthread_mutex_t &m; Lock (pthread_mutex_t &x) : m (x) { pthread_mutex_lock (&m); } ~Lock () { pthread_mutex_unlock (&m); } };

Usage usage;
static pthread_mutex_t g_um = PTHREAD_MUTEX_INITIALIZER;
UsageLock::UsageLock () { pthread_mutex_lock (&g_um); }
UsageLock::~UsageLock () { pthread_mutex_unlock (&g_um); }
double Usage::cost (const Config &c) const { return (c.provider () == "claude-code" ? 0 : (double) (in - cached) * c.priceIn + (double) cached * (c.priceCached > 0 ? c.priceCached : c.priceIn) + (double) out * c.priceOut) / 1e6 + heard / 60 * c.priceStt + (double) chars / 1000 * c.priceTts; }

static std::string trim (const std::string &s) { size_t a = s.find_first_not_of (" \t\r\n"), b = s.find_last_not_of (" \t\r\n"); return a == std::string::npos ? "" : s.substr (a, b - a + 1); }

struct Key { const char *n; std::string Config::*s; float Config::*f; int Config::*i; bool Config::*b; const char *help; };
static const Key KEYS[] = {
	{ "brain", &Config::brain, 0, 0, 0, "le MJ : mistral, claude, claude-code (la CLI, avec votre compte Claude), conteur (sans réseau), auto" },
	{ "mistral_key", &Config::mistralKey, 0, 0, 0, "la clé d'API de Mistral : la voix, l'écoute, et le MJ si brain = mistral" },
	{ "claude_key", &Config::claudeKey, 0, 0, 0, "la clé d'API d'Anthropic, si brain = claude" },
	{ "mistral_model", &Config::mistralModel, 0, 0, 0, "les modèles de Mistral, du préféré au secours, séparés par des virgules" }, { "claude_model", &Config::claudeModel, 0, 0, 0, "" }, { "claude_code_model", &Config::codeModel, 0, 0, 0, "opus, sonnet ou haiku, si brain = claude-code" }, { "claude_effort", &Config::effort, 0, 0, 0, "low, medium, high : la réflexion avant de répondre" },
	{ "stt_model", &Config::sttModel, 0, 0, 0, "" }, { "tts_model", &Config::ttsModel, 0, 0, 0, "" }, { "mistral_url", &Config::mistralUrl, 0, 0, 0, "" }, { "claude_url", &Config::claudeUrl, 0, 0, 0, "" },
	{ "narrator", &Config::narrator, 0, 0, 0, "la voix du MJ, un numéro ou un nom de Mistral (vide : celle du jeu)" }, { "mimic", 0, 0, &Config::mimic, 0, "1 : le MJ imite tous les personnages ; 2 : woman fait les femmes et les enfants ; 0 : chacun a sa voix" }, { "woman", &Config::woman, 0, 0, 0, "" }, { "voice", 0, 0, 0, &Config::voice, "1 : la narration est dite" }, { "volume", 0, 0, &Config::volume, 0, "la voix, 0 à 10" }, { "music", 0, 0, &Config::music, 0, "" }, { "sound", 0, 0, &Config::sound, 0, "" },
	{ "view", 0, &Config::view, 0, 0, "la vue, en degrés : 85 du dessus, 58 inclinée" }, { "fov", 0, &Config::fov, 0, 0, "la perspective de la vue du dessus : le champ, en degrés (0 : sans perspective)" }, { "margin", 0, &Config::margin, 0, 0, "marge du projecteur, en points (la mire : F2)" }, { "both_sides", 0, 0, 0, &Config::turned, "1 : les textes des deux côtés de la table" },
	{ "price_in", 0, &Config::priceIn, 0, 0, "dollars par million de jetons lus (0 : le coût n'est pas compté)" }, { "price_cached", 0, &Config::priceCached, 0, 0, "" }, { "price_out", 0, &Config::priceOut, 0, 0, "" },
	{ "price_stt", 0, &Config::priceStt, 0, 0, "dollars par minute écoutée" }, { "price_tts", 0, &Config::priceTts, 0, 0, "dollars par millier de caractères dits" },
};
void Config::parse (const std::string &t)
{
	for (size_t p = 0; p < t.size ();) {
		size_t e = std::min (t.size (), t.find ('\n', p));
		std::string l = trim (t.substr (p, e - p));
		p = e + 1;
		size_t q = l.find ('=');
		if (l.empty () || strchr ("#;[", l[0]) || q == std::string::npos) continue;
		std::string k = trim (l.substr (0, q)), v = trim (l.substr (q + 1));
		for (auto &x : KEYS) if (k == x.n) {
			if (x.s) { if (!v.empty ()) this->*x.s = v; }
			else if (x.f) this->*x.f = (float) atof (v.c_str ());
			else if (x.i) this->*x.i = std::max (0, std::min (10, atoi (v.c_str ())));
			else this->*x.b = v == "1" || v == "oui";
		}
	}
	if (priceIn == 0 && provider () == "claude" && claudeModel == "claude-opus-5-6") priceIn = 4, priceOut = 20, priceCached = .2f;
}
std::string Config::ini (bool keys) const
{
	std::string t = "# Grimoire (docs/GRIMOIRE.md)\n";
	for (auto &x : KEYS) {
		if (*x.help) t += std::string ("# ") + x.help + "\n";
		std::string v = x.s ? this->*x.s : x.f ? str ("%g", this->*x.f) : x.i ? str ("%d", this->*x.i) : this->*x.b ? "1" : "0";
		if (!keys && strstr (x.n, "_key")) v.clear ();
		t += std::string (x.n) + " = " + v + "\n";
	}
	return t;
}
std::string Config::provider () const
{
	if (brain == "mistral" || brain == "claude") return (brain == "claude" ? claudeKey : mistralKey).empty () ? "conteur" : brain;
	if (brain == "claude-code") return brain;
	if (brain == "auto") return !mistralKey.empty () ? "mistral" : !claudeKey.empty () ? "claude" : "conteur";
	return "conteur";
}

// --- le texte ---------------------------------------------------------------------------------------------------------

std::string speakable (const std::string &t)
{
	std::string o;
	int in = 0;		// (une didascalie entre parenthèses ou crochets ne se dit pas)
	for (size_t i = 0; i < t.size (); i++) {
		char c = t[i];
		if (c == '(' || c == '[') { in++; continue; }
		if (c == ')' || c == ']') { in = std::max (0, in - 1); continue; }
		if (in) continue;
		if (c == '*' || c == '#' || c == '`' || c == '_') continue;
		if (c == '\n' || c == '\r' || c == '\t') c = ' ';
		if (c == ' ' && (o.empty () || o.back () == ' ')) continue;
		if (c == '-' && (o.empty ()) && i + 1 < t.size () && t[i + 1] == ' ') continue;
		o += c;
	}
	for (unsigned char c : o) if (isalnum (c) || c == 0xC3 || c == 0xC5) return trim (o);
	return "";			// (« … » : rien à dire)
}
std::vector<std::string> sentences (const std::string &text, size_t min, size_t max)
{
	std::vector<std::string> out;
	std::string t = speakable (text), cur;
	auto flush = [&] { std::string c = trim (cur); if (!c.empty ()) out.push_back (c); cur.clear (); };
	for (size_t i = 0; i < t.size (); i++) {
		cur += t[i];
		bool stop = strchr (".!?", t[i]) || (i >= 2 && !t.compare (i - 2, 3, "…"));
		if (stop && (i + 1 >= t.size () || t[i + 1] == ' ')) {
			if (!t.compare (i + 1, 3, " »")) { cur += " »", i += 3; }
			if (cur.size () >= min) flush ();
		} else if (cur.size () > max && t[i] == ' ') {	// une phrase sans fin : à la dernière virgule, sinon ici
			size_t c = cur.find_last_of (",;:");
			if (c != std::string::npos && c > max / 2) { std::string r = cur.substr (c + 1); cur.resize (c + 1), flush (), cur = r; } else flush ();
		}
	}
	flush ();
	return out;
}

// --- dire -------------------------------------------------------------------------------------------------------------

namespace speech {
struct Clip { int id; std::string text, voice, mimic; bool woman = false; std::vector<short> pcm; bool done = false, failed = false; double pos = 0; };
typedef std::shared_ptr<Clip> P;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static pthread_t th;
static bool running;
static volatile bool quit, cut;
static std::deque<P> todo;
static std::map<int, P> clips;
static P cur;
static int next_, playing;
static float lvl;
static std::string lastErr;
static Config cfg;

static int b64 (unsigned char c) { return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1; }

static void *loop (void *)
{
	Http http;
	http.cancel = &cut;
	for (;;) {
		P c;
		{
			Lock l (mu);
			while (todo.empty () && !quit) pthread_cond_wait (&cv, &mu);
			if (quit) return nullptr;
			c = todo.front (), todo.pop_front (); cut = false;
		}
		std::string body = "{\"model\":" + quote (cfg.ttsModel) + ",\"voice_id\":" + quote (c->voice) + ",\"response_format\":\"pcm\",\"stream\":true,\"input\":" + quote (c->text) + "}", why;
		uint8_t f4[4]; int nf = 0;
		Mimic as (mimicry (c->mimic), c->woman);
		size_t got = 0;
		Sse sse;
		sse.data = [&] (const std::string &d) {
			size_t a = d.find ("\"audio_data\"");
			if (a == std::string::npos) { if (d.find ("\"error\"") != std::string::npos) why = d.substr (0, 200); return; }
			if ((a = d.find ('"', d.find (':', a))) == std::string::npos) return;
			std::vector<short> s;
			unsigned acc = 0; int bits = 0;
			for (a++; a < d.size () && d[a] != '"'; a++) {
				int v = b64 ((unsigned char) d[a]);
				if (v < 0) continue;
				acc = acc << 6 | (unsigned) v, bits += 6;
				if (bits < 8) continue;
				bits -= 8, f4[nf++] = (uint8_t) (acc >> bits);
				if (nf < 4) continue;
				nf = 0;
				float x; memcpy (&x, f4, 4);
				s.push_back ((short) std::max (-32767.0f, std::min (32767.0f, x == x ? x * 32767 : 0)));
			}
			got += s.size (), s = as.push (s);
			Lock l (mu);
			c->pcm.insert (c->pcm.end (), s.begin (), s.end ());
		};
		int code = http.post (cfg.mistralUrl + "/v1/audio/speech", "Authorization: Bearer " + cfg.mistralKey + "\r\nAccept: text/event-stream\r\n", "application/json", body, [&] (const char *p, size_t n) { sse.feed (p, n); return !cut; });
		sse.feed ("\n", 1);
		std::vector<short> end;
		if (got) end = as.push ({}, true);
		Lock l (mu);
		c->pcm.insert (c->pcm.end (), end.begin (), end.end ());
		c->done = true, c->failed = !got;
		if (c->failed && code == 403 && http.err.find ("guardrail") != std::string::npos) lastErr = "une phrase refusée par le filtre du service de voix : elle se lit à l'écran";
		else if (c->failed && !cut) lastErr = "voix : " + (!why.empty () ? why : code ? str ("HTTP %d ", code) + http.err.substr (0, 160) : http.err);
		if (!c->failed) { UsageLock u; usage.chars += (long) c->text.size (), usage.spoken += (double) got / 24000; }
	}
}
void start (const Config &c)
{
	stop ();
	cfg = c, quit = false; cut = false;
	if (!c.voice || c.mistralKey.empty ()) return;
	running = pthread_create (&th, nullptr, loop, nullptr) == 0;
}
void stop ()
{
	hush ();
	if (!running) return;
	{ Lock l (mu); quit = true; cut = true; pthread_cond_signal (&cv); }
	pthread_join (th, nullptr);
	running = false;
}
int say (const std::string &t, const std::string &voice, const std::string &mimic, bool woman)
{
	if (!running || t.empty ()) return 0;
	Lock l (mu);
	P c = std::make_shared<Clip> ();
	c->id = ++next_, c->text = t, c->voice = voice, c->mimic = mimic, c->woman = woman;
	clips[c->id] = c, todo.push_back (c);
	pthread_cond_signal (&cv);
	return c->id;
}
void play (int id) { Lock l (mu); auto i = clips.find (id); if (i != clips.end ()) cur = i->second, playing = id; }
State state (int id)
{
	Lock l (mu);
	auto i = clips.find (id);
	if (i == clips.end ()) return FAILED;
	Clip &c = *i->second;
	if (c.failed) return FAILED;
	if (c.done && c.pos >= (double) c.pcm.size ()) return DONE;
	return c.pos > 0 ? PLAYING : WAITING;
}
float level () { Lock l (mu); return lvl; }
void drop (int id) { Lock l (mu); if (playing == id) cur.reset (), playing = 0, lvl = 0; clips.erase (id); }
void hush () { Lock l (mu); todo.clear (), clips.clear (), cur.reset (); playing = 0; lvl = 0; cut = true; }
void mix (short *out, int frames, float vol)
{
	Lock l (mu);
	if (!cur) { lvl *= .8f; return; }
	Clip &c = *cur;
	size_t n = c.pcm.size ();
	if (c.pos == 0 && !c.done && n < 24000 / 5) return;	// (un cinquième de seconde d'avance : pas de hachage au départ)
	float pk = 0;
	for (int i = 0; i < frames; i++) {
		size_t k = (size_t) c.pos;
		if (k + 1 >= n) { if (c.done) c.pos = (double) n; break; }
		float f = (float) (c.pos - (double) k), s = ((float) c.pcm[k] * (1 - f) + (float) c.pcm[k + 1] * f) * vol;
		pk = std::max (pk, fabsf (s));
		for (int ch = 0; ch < 2; ch++) out[i * 2 + ch] = (short) std::max (-32767.0f, std::min (32767.0f, (float) out[i * 2 + ch] + s));
		c.pos += 24000.0 / 44100;
	}
	lvl = std::max (lvl * .85f, std::min (1.0f, pk / 14000));
}
std::string error () { Lock l (mu); std::string e; e.swap (lastErr); return e; }
}

// --- entendre ---------------------------------------------------------------------------------------------------------

namespace ear {
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static pthread_t th;
static bool running, work, ready;
static volatile bool quit;
static std::vector<short> snd;
static std::string text, fault;
static Config cfg;

std::vector<short> to16k (const std::vector<short> &s)
{
	std::vector<short> o;
	double step = 44100.0 / 16000;	// (la moyenne de chaque intervalle : assez pour une voix)
	size_t n = s.size () / 2;
	for (double p = 0; p + step < (double) n; p += step) {
		size_t a = (size_t) p, b = (size_t) (p + step);
		int v = 0;
		for (size_t i = a; i < b; i++) v += s[i * 2] + s[i * 2 + 1];
		o.push_back ((short) (v / (int) (2 * (b - a))));
	}
	return o;
}
std::string wav (const std::vector<short> &m)
{
	uint32_t n = (uint32_t) m.size () * 2;
	std::string h = "RIFF";
	auto u32 = [&] (uint32_t v) { h.append ((const char *) &v, 4); };
	auto u16 = [&] (uint16_t v) { h.append ((const char *) &v, 2); };
	u32 (36 + n), h += "WAVEfmt ", u32 (16), u16 (1), u16 (1), u32 (16000), u32 (32000), u16 (2), u16 (16), h += "data", u32 (n);
	h.append ((const char *) m.data (), n);
	return h;
}
static void *loop (void *)
{
	Http http;
	http.cancel = &quit;
	for (;;) {
		std::vector<short> s;
		{ Lock l (mu); while (!work && !quit) pthread_cond_wait (&cv, &mu); if (quit) return nullptr; s.swap (snd); }
		const char *B = "----grimoire7c1f0e52";
		auto field = [&] (const char *n, const std::string &v) { return std::string ("--") + B + "\r\nContent-Disposition: form-data; name=\"" + n + "\"\r\n\r\n" + v + "\r\n"; };
		std::string body = field ("model", cfg.sttModel) + field ("language", "fr") + "--" + B + "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"voix.wav\"\r\nContent-Type: audio/wav\r\n\r\n" + wav (s) + "\r\n--" + B + "--\r\n", ans, t, e;
		int code = http.post (cfg.mistralUrl + "/v1/audio/transcriptions", "Authorization: Bearer " + cfg.mistralKey + "\r\n", std::string ("multipart/form-data; boundary=") + B, body, [&] (const char *p, size_t n) { ans.append (p, n); return true; });
		Json j;
		if (code == 200 && j.d.parse (ans.data (), ans.size ())) t = trim (j->operator[] ("text").asStr ());
		else e = "écoute : " + (code ? str ("HTTP %d ", code) + http.err.substr (0, 160) : http.err);
		{ UsageLock u; usage.heard += (double) s.size () / 16000; }
		Lock l (mu);
		text = t, fault = e, ready = true, work = false;
	}
}
void start (const Config &c) { stop (); cfg = c, quit = false; work = false; ready = false; if (!c.mistralKey.empty ()) running = pthread_create (&th, nullptr, loop, nullptr) == 0; }
void stop () { if (!running) return; { Lock l (mu); quit = true; pthread_cond_signal (&cv); } pthread_join (th, nullptr); running = false; }
void hear (std::vector<short> &&m)
{
	Lock l (mu);
	if (!running) { text.clear (), fault = "pas de clé Mistral : la parole ne peut pas être transcrite", ready = true; return; }
	snd = std::move (m), work = true, ready = false;
	pthread_cond_signal (&cv);
}
bool busy () { Lock l (mu); return work; }
bool result (std::string &t, std::string &e) { Lock l (mu); if (!ready) return false; ready = false, t = text, e = fault; return true; }
}

}
