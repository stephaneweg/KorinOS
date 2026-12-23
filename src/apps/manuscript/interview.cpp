//
// interview.cpp -- le fichier d'un entretien, et ce qu'on en dit a Claude (interview.h)
//
#include "interview.h"
#include <algorithm>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

namespace ms {

static Str one_line (const Str &s)
{
	Str o;
	for (char c : trim (s)) { if (c == '\r') continue; if (c == '\n' || c == '\t') c = ' '; if (c != ' ' || (!o.empty () && o.back () != ' ')) o += c; }
	return o;
}
static bool starts (const Str &s, const char *p) { return s.rfind (p, 0) == 0; }

Str interview_text (const Interview &i)
{
	Str o = "---\ntopic: " + one_line (i.topic) + "\nstate: " + (i.done ? "done" : "open") + "\n---\n";
	for (const Asked &a : i.asked)
	{
		o += "\n## " + one_line (a.question) + "\n\n";
		for (const Str &c : a.choices) o += "- " + one_line (c) + "\n";
		if (!a.choices.empty ()) o += "\n";
		if (!a.answer.empty ()) for (const Str &l : split (a.answer, '\n')) o += "> " + l + "\n";
	}
	if (!i.summary.empty ()) o += "\n# Bilan\n\n" + trim (i.summary) + "\n";
	return o;
}
Interview interview_of (const Str &text)
{
	Interview i;
	int head = 0;					// 1 : dans l'en-tete ; 2 : apres ; 3 : le bilan
	for (Str l : split (text, '\n'))
	{
		if (!l.empty () && l.back () == '\r') l.pop_back ();
		if (head == 3) { i.summary += l + "\n"; continue; }
		if (l == "---" && head < 2) { head++; continue; }
		if (head == 1)
		{
			if (starts (l, "topic:")) i.topic = trim (l.substr (6));
			else if (starts (l, "state:")) i.done = trim (l.substr (6)) == "done";
			continue;
		}
		if (l == "# Bilan") { head = 3; continue; }
		if (starts (l, "## ")) { i.asked.push_back ({ trim (l.substr (3)), {}, "" }); continue; }
		if (i.asked.empty ()) continue;
		Asked &a = i.asked.back ();
		if (l == ">" || starts (l, "> ")) a.answer += (a.answer.empty () ? "" : "\n") + (l.size () > 2 ? l.substr (2) : Str ());
		else if (starts (l, "- ") && a.answer.empty ()) a.choices.push_back (trim (l.substr (2)));
	}
	i.summary = trim (i.summary);
	return i;
}
static std::vector<Str> names (const Str &dir)
{
	std::vector<Str> v;
	if (DIR *d = opendir ((dir + "/interviews").c_str ()))
	{
		while (struct dirent *e = readdir (d)) { Str n = e->d_name; if (n.size () > 3 && n[0] != '.' && n.substr (n.size () - 3) == ".md") v.push_back (n); }
		closedir (d);
	}
	std::sort (v.begin (), v.end ());
	return v;
}
std::vector<Interview> load_interviews (const Str &dir)
{
	std::vector<Interview> v;
	for (const Str &n : names (dir))
	{
		Str t;
		if (!read_file (dir + "/interviews/" + n, t)) continue;
		Interview i = interview_of (t);
		if (i.topic.empty () && i.asked.empty ()) continue;
		i.file = "interviews/" + n;
		v.push_back (i);
	}
	return v;
}
bool save_interview (const Str &dir, Interview &i)
{
	bool fresh = i.file.empty ();
	if (fresh)
	{
		int k = 0;
		for (const Str &n : names (dir)) k = std::max (k, atoi (n.c_str ()));
		Str s = slug (i.topic);
		char b[16];
		snprintf (b, sizeof b, "%04d", k + 1);
		if (s.size () > 40) s.resize (40);		// (slug : de l'ASCII)
		i.file = Str ("interviews/") + b + (s.empty () ? "" : "-" + s) + ".md";
	}
	if (make_dirs (dir + "/interviews") && write_file (dir + "/" + i.file, interview_text (i), fresh)) return true;
	if (fresh) i.file.clear ();
	return false;
}
void remove_interview (const Str &dir, const Interview &i) { if (!i.file.empty ()) unlink ((dir + "/" + i.file).c_str ()); }

Str interview_prompt (int phase, const Interview &i, bool all, const Str &message)
{
	Str o = phase == IV_SUM ? "[Entretien : bilan]" : phase == IV_STORE ? "[Entretien : ranger]" : "[Entretien]";
	o += " Sujet : " + one_line (i.topic) + "\n";
	if (all && i.answers ())
	{
		o += "[Deja dit] Les questions deja posees et les reponses de l'auteur :\n";
		int k = 0;
		for (const Asked &a : i.asked) if (!a.answer.empty ()) o += std::to_string (++k) + ". " + a.question + "\n   Reponse : " + a.answer + "\n";
		if (!i.summary.empty ()) o += "Le bilan que tu en as fait :\n" + i.summary + "\n";
		o += "[/Deja dit]\n";
	}
	return o + "\n" + message;
}

} // namespace ms
