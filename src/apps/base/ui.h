//
// ui.h -- what Base's views share: UIKit, the theme's tokens (never a colour written in the code: ui_tokens), the
// translation, a few drawing helpers, the open base.
//
#ifndef _base_ui_h
#define _base_ui_h

#include <uikit.h>
#include <strings.h>
#include <time.h>
#include <string>
#include <vector>
#include "model.h"

namespace bu {

static struct ui_vars ui;
enum { J_FACE, J_SURFACE, J_CREUX, J_ELEVE, J_ELEVE_BAS, J_LIGNE, J_LIGNE_FORTE, J_TEXTE1, J_TEXTE2, J_TEXTE3,
       J_ACCENT, J_ACCENT_CLAIR, J_ACCENT_FONCE, J_ACCENT_VIF, J_DANGER, J_SUCCES, J_ALERTE };
static const unsigned *s_jet;
static inline unsigned jet (int j) { return s_jet[j] & 0xFFFFFF; }
static bool dark () { return s_jet && (s_jet[TJ_DARK / 4] & 1) != 0; }
#define TR(s)	((const char *) ui_tr ((long) (s)))
template <class T> static inline T wmin (T a, T b) { return a < b ? a : b; }
template <class T> static inline T wmax (T a, T b) { return a > b ? a : b; }
static unsigned accent_text () { return dark () ? jet (J_ACCENT_VIF) : jet (J_ACCENT); }
static unsigned row_alt () { return ui_mix (jet (J_SURFACE), jet (J_FACE), 128); }
static unsigned desk () { return ui_mix (jet (J_CREUX), jet (J_ACCENT), dark () ? 10 : 22); }

static void text (const std::string &s, int x, int base, unsigned c, int px = 14, bool bold = false, int maxw = 0)
{
	if (maxw > 0) ui_text_fit ((long) s.c_str (), x, base, c, px, bold ? (long) ui.font_b : (long) ui.font, maxw);
	else ui_text ((long) s.c_str (), x, base, c, px, bold ? (long) ui.font_b : (long) ui.font, 0);
}
static unsigned ui_ticks () { struct timespec t; clock_gettime (CLOCK_MONOTONIC, &t); return (unsigned) t.tv_sec * 100u + (unsigned) (t.tv_nsec / 10000000); }	// (centièmes)
static int text_w (const std::string &s, int px = 14, bool bold = false) { return (int) ui_text_width ((long) s.c_str (), px, bold ? (long) ui.font_b : (long) ui.font); }

// The open base, shared by every view.
static bm::Db g_db;

// Dialogs: Entrée in one of their fields answers 1 (UIKit leaves a field's Entrée to the program).
static long s_dlgFields[6];
static long (*s_dlgChange) (long w);		// (a field changed: the dialog updates what depends on it)
static long dlg_fn (long d, long w, long code)
{
	if (code == UN_ACTIVATE) for (long f : s_dlgFields) if (f && f == w) { ui_dialog_close (d, 1); break; }
	if (code == UN_CHANGE && s_dlgChange) s_dlgChange (w);
	return 0;
}
static void dlg_title (const char *t, int w = 440) { ui_label (20, 16, w, 26, (long) t, ULB_TITLE); }
static void say (const char *title, const std::string &msg) { ui_message ((long) title, (long) msg.c_str (), UM_OK); }

} // namespace bu
#endif
