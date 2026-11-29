//
// secure.h -- a secured passage (docs/DESIGN-CARNET.md, screen p and §14): a part of a note's text replaced by its
// encrypted copy. The key is Argon2id of the password (a salt of 16 bytes of its own, 64 MiB, 3 passes, as the key
// vault does: src/svc/keyvault), the text is encrypted by AES-256-GCM (a nonce of 12 bytes; the passage's id as
// associated data). OpenSSL 3.5, as the key vault and Mail.
//
// In the text, the passage is one character, a field of Letters (FK_APP) whose argument is its id; its text is
// given by app_field: a padlock's room and dots, or the text itself for a minute once the password is given. The
// text in clear is never written to the disk, never searched, never exported; copying the text around it copies the
// dots. Securing empties the box's undo history (it held the text in clear).
//
#ifndef _folio_secure_h
#define _folio_secure_h

#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include "page.h"

namespace fo {

enum { SEC_MKIB = 65536, SEC_ITER = 3, SEC_SHOW = 6000, SEC_REMEMBER = 90000, SEC_CLIPWIPE = 3000 };	// (ticks: 60 s, 15 min, 30 s)

struct Revealed { std::string text; unsigned until; };
static std::map<std::string, Revealed> g_revealed;	// the passages shown in clear, until when
static std::string g_pwCache; static unsigned g_pwUntil;	// the last password, kept 15 minutes in memory
static int g_fails; static unsigned g_failsUntil;	// wrong passwords in a row (5: 30 s to wait)
static bool g_maskAll;					// (while the text is copied: the dots, never the text)
static unsigned g_clipWipeAt; static unsigned g_clipHash; static int g_clipN;

static std::string fmt_s (const char *f, const char *a) { char t[512]; snprintf (t, sizeof t, f, a); return t; }
static void wipe (std::string &s) { if (!s.empty ()) OPENSSL_cleanse (&s[0], s.size ()); s.clear (); }
static unsigned str_hash (const char *s, size_t n) { unsigned h = 2166136261u; for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char) s[i]) * 16777619u; return h; }

// ---- the cryptography ------------------------------------------------------------------------------------------------
static bool sec_kdf (const std::string &pw, const unsigned char *salt, unsigned mkib, unsigned iter, unsigned char key[32])
{
	EVP_KDF *kdf = EVP_KDF_fetch (0, "ARGON2ID", 0);
	if (!kdf) return false;
	EVP_KDF_CTX *c = EVP_KDF_CTX_new (kdf);
	EVP_KDF_free (kdf);
	if (!c) return false;
	std::string p = "folio:" + pw;			// (OpenSSL's Argon2 refuses an empty password)
	unsigned threads = 1, lanes = 1;
	OSSL_PARAM prm[] = {
		OSSL_PARAM_construct_octet_string (OSSL_KDF_PARAM_PASSWORD, &p[0], p.size ()),
		OSSL_PARAM_construct_octet_string (OSSL_KDF_PARAM_SALT, (void *) salt, 16),
		OSSL_PARAM_construct_uint32 (OSSL_KDF_PARAM_ITER, &iter),
		OSSL_PARAM_construct_uint32 (OSSL_KDF_PARAM_ARGON2_LANES, &lanes),
		OSSL_PARAM_construct_uint32 (OSSL_KDF_PARAM_ARGON2_MEMCOST, &mkib),
		OSSL_PARAM_construct_uint32 (OSSL_KDF_PARAM_THREADS, &threads),
		OSSL_PARAM_construct_end (),
	};
	bool ok = EVP_KDF_derive (c, key, 32, prm) == 1;
	EVP_KDF_CTX_free (c);
	wipe (p);
	return ok;
}
static bool sec_gcm (bool enc, const unsigned char *k, const unsigned char *iv, const std::string &aad, const unsigned char *in, int n,
                     unsigned char *out, unsigned char *tag)
{
	EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new ();
	if (!c) return false;
	int l = 0;
	bool ok = EVP_CipherInit_ex (c, EVP_aes_256_gcm (), 0, 0, 0, enc) == 1 && EVP_CIPHER_CTX_ctrl (c, EVP_CTRL_GCM_SET_IVLEN, 12, 0) == 1
	          && EVP_CipherInit_ex (c, 0, 0, k, iv, enc) == 1
	          && EVP_CipherUpdate (c, 0, &l, (const unsigned char *) aad.data (), (int) aad.size ()) == 1
	          && (n == 0 || EVP_CipherUpdate (c, out, &l, in, n) == 1);
	if (ok && !enc) ok = EVP_CIPHER_CTX_ctrl (c, EVP_CTRL_GCM_SET_TAG, 16, tag) == 1;
	ok = ok && EVP_CipherFinal_ex (c, out + (n ? l : 0), &l) == 1;
	if (ok && enc) ok = EVP_CIPHER_CTX_ctrl (c, EVP_CTRL_GCM_GET_TAG, 16, tag) == 1;
	EVP_CIPHER_CTX_free (c);
	return ok;
}
static bool sec_encrypt (const std::string &plain, const std::string &pw, const std::string &id, Secret &k)
{
	unsigned char salt[16], nonce[12], key[32];
	if (getrandom (salt, 16, 0) != 16 || getrandom (nonce, 12, 0) != 12) return false;
	if (!sec_kdf (pw, salt, SEC_MKIB, SEC_ITER, key)) return false;
	std::string out (plain.size () + 16, '\0');
	bool ok = sec_gcm (true, key, nonce, id, (const unsigned char *) plain.data (), (int) plain.size (), (unsigned char *) &out[0],
	                   (unsigned char *) &out[plain.size ()]);
	OPENSSL_cleanse (key, sizeof key);
	if (!ok) return false;
	k.salt = b64_encode (salt, 16); k.nonce = b64_encode (nonce, 12); k.ct = b64_encode ((const unsigned char *) out.data (), out.size ());
	k.mkib = SEC_MKIB; k.iter = SEC_ITER;
	return true;
}
static bool sec_decrypt (const Secret &k, const std::string &pw, const std::string &id, std::string &plain)
{
	std::string salt = b64_decode (k.salt), nonce = b64_decode (k.nonce), ct = b64_decode (k.ct);
	if (salt.size () != 16 || nonce.size () != 12 || ct.size () < 16) return false;
	unsigned char key[32];
	if (!sec_kdf (pw, (const unsigned char *) salt.data (), (unsigned) k.mkib, (unsigned) k.iter, key)) return false;
	size_t n = ct.size () - 16;
	std::string out (n, '\0');
	bool ok = sec_gcm (false, key, (const unsigned char *) nonce.data (), id, (const unsigned char *) ct.data (), (int) n,
	                   (unsigned char *) (n ? &out[0] : 0), (unsigned char *) &ct[n]);
	OPENSSL_cleanse (key, sizeof key);
	if (!ok) { wipe (out); return false; }
	plain.swap (out);
	return true;
}

// ---- the passage in the text (Letters' FK_APP field) --------------------------------------------------------------
static int sec_dots (const char *id)
{
	if (!g_page) return 6;
	auto it = g_page->secrets.find (id);
	if (it == g_page->secrets.end ()) return 3;
	int n = (int) (it->second.ct.size () * 3 / 4) - 16;
	return wclamp (n, 4, 10);
}
// Its text: three en spaces (the padlock's room), then its text in clear (shown) or dots, then a thin space.
static int app_field (const Field &f, unsigned *out, int cap)
{
	int n = 0;
	if (cap < 4) return 0;
	out[n++] = 0x2002; out[n++] = 0x2002; out[n++] = 0x2002;
	auto it = g_revealed.find (f.arg);
	if (!g_maskAll && it != g_revealed.end ())
	{
		unsigned *u = new unsigned[it->second.text.size () + 1];
		int m = utf8_cps (it->second.text, u, (int) it->second.text.size () + 1);
		for (int i = 0; i < m && n < cap - 2; i++) out[n++] = u[i] == 0x0B || u[i] == '\t' ? ' ' : u[i];
		if (m > cap - 4) out[n - 1] = 0x2026;
		memset (u, 0, (size_t) (m + 1) * 4);
		delete[] u;
	}
	else for (int i = 0, d = sec_dots (f.arg); i < d && n < cap - 1; i++) out[n++] = 0x2022;
	out[n++] = 0x2009;
	return n;
}
static bool is_secure (const Doc *d, const Para *q, int i)
{
	if (i < 0 || i >= q->len || q->ch[i] != FIELD_CHAR) return false;
	int fl = d->fmt[q->cf[i]].fld;
	return fl > 0 && fl <= d->nfld && d->fld[fl - 1].kind == FK_APP;
}
// Every box laid out again (a passage shown or masked changes its width).
static void relayout_all ()
{
	if (!g_page) return;
	for (Box *b : g_page->boxes) if (b->kind == BK_TEXT) doc_dirty_all (*box_doc (b));
	ui_view_dirty (g_pview);
}
static void mask_all ()
{
	if (g_revealed.empty ()) return;
	for (auto &e : g_revealed) wipe (e.second.text);
	g_revealed.clear ();
	relayout_all ();
}
// The place of a passage in the page: its box and position (false: gone).
static bool secure_find (const std::string &id, Box **ob, Pos *op)
{
	if (!g_page) return false;
	for (Box *b : g_page->boxes)
	{
		if (b->kind != BK_TEXT) continue;
		Doc *d = box_doc (b);
		for (int p = 0; p < d->n; p++)
			for (int i = 0; i < d->p[p]->len; i++)
				if (is_secure (d, d->p[p], i) && id == d->fld[d->fmt[d->p[p]->cf[i]].fld - 1].arg) { *ob = b; *op = mkpos (p, i); return true; }
	}
	return false;
}

// Entrée in one of the dialog's fields: its first button (UIKit's dialogs leave a field's Entrée to the program).
static long s_dlgFields[4];
static long dlg_fn (long d, long w, long code)
{
	if (code == UN_ACTIVATE) for (long f : s_dlgFields) if (f && f == w) { ui_dialog_close (d, 1); break; }
	return 0;
}
static void dlg_title (const char *t) { ui_label (20, 16, 440, 26, (long) t, ULB_TITLE); }

// ---- the dialogs -----------------------------------------------------------------------------------------------------
// The password asked (the hint shown, a wrong one said): the text in clear, or false.
static bool ask_and_decrypt (const std::string &id, std::string &plain, const char *title)
{
	auto it = g_page ? g_page->secrets.find (id) : std::map<std::string, Secret>::iterator ();
	if (!g_page || it == g_page->secrets.end ())
	{
		ui_message ((long) TR (title), (long) TR ("Le texte chiffré de ce passage est introuvable."), UM_OK);
		return false;
	}
	const Secret k = it->second;
	if (!g_pwCache.empty () && ticks () < g_pwUntil)
	{
		ui_cursor (UC_WAIT);
		bool ok = sec_decrypt (k, g_pwCache, id, plain);
		ui_cursor (UC_ARROW);
		if (ok) { g_pwUntil = ticks () + SEC_REMEMBER; return true; }
	}
	std::string err;
	for (;;)
	{
		if (g_fails >= 5 && ticks () < g_failsUntil)
		{
			ui_message ((long) TR (title), (long) TR ("Trop d'essais : attendez 30 secondes."), UM_OK);
			return false;
		}
		long d = ui_dialog_begin (480, 300, (long) TR (title));
		dlg_title (TR (title));
		ui_label (20, 52, 440, 20, (long) TR ("Mot de passe"), ULB_DIM);
		long pw = ui_textbox (20, 74, 440, 32, UTF_PASSWORD | (err.empty () ? 0 : UTF_ERROR));
		if (!err.empty ()) ui_label (20, 112, 440, 22, (long) err.c_str (), 0);
		std::string hint = k.hint.empty () ? std::string () : fmt_s (TR ("Indice : %s"), k.hint.c_str ());
		if (!hint.empty ()) ui_label (20, 138, 440, 22, (long) hint.c_str (), ULB_DIM);
		ui_label (20, 172, 440, 40, (long) TR ("Le texte s'affiche une minute, puis se masque de lui-même."), ULB_DIM | ULB_WRAP);
		long e = ui_dialog_button (d, 0, (long) TR ("Afficher"), 1, UB_DEFAULT, 480 - 20);
		ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
		ui_dialog_cancel (d, 0);
		ui_w_focus (pw);
		s_dlgFields[0] = pw; s_dlgFields[1] = s_dlgFields[2] = s_dlgFields[3] = 0;
		long r = ui_dialog_run (d, (long) dlg_fn, 0);
		std::string p = (const char *) ui_w_get_text (pw);
		ui_w_set_text (pw, (long) "");
		ui_dialog_end (d);
		if (r != 1) { wipe (p); return false; }
		ui_cursor (UC_WAIT);
		bool ok = sec_decrypt (k, p, id, plain);
		ui_cursor (UC_ARROW);
		if (ok)
		{
			g_fails = 0;
			wipe (g_pwCache); g_pwCache = p; g_pwUntil = ticks () + SEC_REMEMBER;
			wipe (p);
			return true;
		}
		wipe (p);
		if (++g_fails >= 5) g_failsUntil = ticks () + 3000;
		char t[96]; snprintf (t, sizeof t, TR ("Mot de passe incorrect (essai %d)."), g_fails);
		err = t;
	}
}

// The selection of the box edited secured (Edit › Secure the selection, Ctrl+Shift+L).
static void secure_selection ()
{
	if (!g_page || !g_act || g_act->title || !has_sel ())
	{
		ui_message ((long) TR ("S\xC3\xA9" "curiser"), (long) TR ("Choisissez d'abord le texte à protéger, dans une note."), UM_OK);
		return;
	}
	Pos a = sel_a (), b = sel_b ();
	for (int p = a.p; p <= b.p; p++)
	{
		const Para *q = g_doc.p[p];
		for (int i = p == a.p ? a.o : 0; i < (p == b.p ? b.o : q->len); i++)
			if (q->ch[i] == FIELD_CHAR || q->ch[i] == OBJ_CHAR)
			{ ui_message ((long) TR ("S\xC3\xA9" "curiser"), (long) TR ("Le texte choisi contient déjà un passage protégé."), UM_OK); return; }
	}
	int n = doc_text_len (g_doc, a, b);
	unsigned *u = new unsigned[(size_t) n + 1];
	n = doc_text (g_doc, a, b, u, n);
	std::string plain;
	for (int i = 0; i < n; i++) { char c8[8]; int l = tf_utf8 (u[i], c8); plain.append (c8, (size_t) l); }
	memset (u, 0, (size_t) (n + 1) * 4);
	delete[] u;
	std::string pw, err;
	std::string hint;
	for (;;)
	{
		long d = ui_dialog_begin (520, 420, (long) TR ("S\xC3\xA9" "curiser le texte choisi"));
		dlg_title (TR ("S\xC3\xA9" "curiser le texte choisi"));
		char info[160]; snprintf (info, sizeof info, TR ("Texte choisi : %d caractères."), n);
		ui_label (20, 50, 480, 22, (long) info, ULB_DIM);
		ui_label (20, 80, 480, 20, (long) TR ("Mot de passe"), ULB_DIM);
		long p1 = ui_textbox (20, 102, 480, 32, UTF_PASSWORD | (err.empty () ? 0 : UTF_ERROR));
		ui_label (20, 142, 480, 20, (long) TR ("Encore une fois"), ULB_DIM);
		long p2 = ui_textbox (20, 164, 480, 32, UTF_PASSWORD | (err.empty () ? 0 : UTF_ERROR));
		ui_label (20, 204, 480, 20, (long) TR ("Indice (facultatif, visible de tous)"), ULB_DIM);
		long h = ui_textbox (20, 226, 480, 32, 0);
		ui_w_set_text (h, (long) hint.c_str ());
		ui_label (20, 270, 480, 64, (long) (err.empty () ? TR ("Sans ce mot de passe, personne ne pourra relire ce texte, pas même Folio. "
		                                                       "Le texte protégé n'est ni cherché, ni exporté, ni imprimé en clair.") : err.c_str ()),
		          ULB_WRAP | (err.empty () ? ULB_DIM : 0));
		long e = ui_dialog_button (d, 0, (long) TR ("S\xC3\xA9" "curiser"), 1, UB_DEFAULT, 520 - 20);
		ui_dialog_button (d, 1, (long) TR ("Annuler"), 0, 0, e);
		ui_dialog_cancel (d, 0);
		ui_w_focus (p1);
		s_dlgFields[0] = p1; s_dlgFields[1] = p2; s_dlgFields[2] = h; s_dlgFields[3] = 0;
		long r = ui_dialog_run (d, (long) dlg_fn, 0);
		std::string s1 = (const char *) ui_w_get_text (p1), s2 = (const char *) ui_w_get_text (p2);
		hint = (const char *) ui_w_get_text (h);
		ui_w_set_text (p1, (long) ""); ui_w_set_text (p2, (long) "");
		ui_dialog_end (d);
		if (r != 1) { wipe (s1); wipe (s2); wipe (plain); return; }
		if (s1.empty ()) err = TR ("Donnez un mot de passe.");
		else if (s1 != s2) err = TR ("Les deux mots de passe ne sont pas les mêmes.");
		else { pw = s1; wipe (s1); wipe (s2); break; }
		wipe (s1); wipe (s2);
	}
	char id[12]; new_id (id);
	Secret k; k.hint = hint;
	ui_cursor (UC_WAIT);
	bool ok = sec_encrypt (plain, pw, id, k);
	ui_cursor (UC_ARROW);
	wipe (plain);
	if (!ok) { wipe (pw); ui_message ((long) TR ("S\xC3\xA9" "curiser"), (long) TR ("Le chiffrement a échoué."), UM_OK); return; }
	wipe (g_pwCache); g_pwCache = pw; g_pwUntil = ticks () + SEC_REMEMBER;	// (kept 15 minutes, in memory only)
	wipe (pw);
	g_page->secrets[id] = k;
	CharFmt f = caret_fmt (); f.fld = doc_field (g_doc, FK_APP, id);
	unsigned fc = FIELD_CHAR;
	ed_type (&fc, 1, ED_OTHER, doc_fmt (g_doc, f));
	for (int i = 0; i < g_doc.nundo; i++) undo_free (g_doc.undo[i]);	// (the undo history held the text in clear)
	g_doc.nundo = g_doc.uptr = 0;
	if (g_page->sec >= 0 && g_page->sec < (int) g_page->nb->secs.size ())		// (the page's versions too: gone)
		rm_rf (versions_dir (*g_page->nb, g_page->nb->secs[(size_t) g_page->sec], g_page->id));
	g_versionTaken = true;							// (and the page before it: not kept as one)
	page_touch ();
	wake ();
}

// A passage shown in clear for a minute.
static void secure_reveal (const std::string &id)
{
	auto it = g_revealed.find (id);
	if (it != g_revealed.end ()) { it->second.until = ticks () + SEC_SHOW; return; }
	std::string plain;
	if (!ask_and_decrypt (id, plain, "Afficher le texte prot\xC3\xA9g\xC3\xA9")) return;
	g_revealed[id] = { plain, ticks () + SEC_SHOW };
	wipe (plain);
	relayout_all ();
}
// Its text in clear copied, without showing it; the copy taken back 30 s later (if it is still the last one).
static void secure_copy (const std::string &id)
{
	std::string plain;
	if (!ask_and_decrypt (id, plain, "Copier le texte en clair")) return;
	ui_clip_set ((long) plain.c_str (), (long) plain.size ());
	g_clipHash = str_hash (plain.data (), plain.size ()); g_clipN = (int) plain.size ();
	g_clipWipeAt = ticks () + SEC_CLIPWIPE;
	wipe (plain);
}
static void secure_unprotect (const std::string &id)
{
	Box *b; Pos p;
	if (!secure_find (id, &b, &p)) return;
	std::string plain;
	if (!ask_and_decrypt (id, plain, "Retirer la protection")) return;
	act_enter (b);
	set_caret (p, false); set_caret (mkpos (p.p, p.o + 1), true);
	unsigned *u = new unsigned[plain.size () + 1];
	int n = utf8_cps (plain, u, (int) plain.size () + 1);
	for (int i = 0; i < n; i++) if (u[i] == 0x0B) u[i] = '\n';
	ed_type (u, n);
	memset (u, 0, (size_t) (n + 1) * 4);
	delete[] u;
	wipe (plain);
	auto r = g_revealed.find (id);
	if (r != g_revealed.end ()) { wipe (r->second.text); g_revealed.erase (r); }
	g_page->secrets.erase (id);
	page_touch ();
	wake ();
}
static void secure_delete (const std::string &id)
{
	Box *b; Pos p;
	if (!secure_find (id, &b, &p)) return;
	act_enter (b);
	set_caret (p, false); set_caret (mkpos (p.p, p.o + 1), true);
	ed_delete (false, false);
	page_touch ();
	wake ();
}
// A passage clicked (twice: shown) or its menu (the right button).
static void on_secure (const char *idc, bool menu, int mx, int my)
{
	std::string id = idc;
	if (!menu) { secure_reveal (id); return; }
	static const char ITEMS[] = "Afficher\xE2\x80\xA6\0Copier le texte en clair\0-\0Retirer la protection\xE2\x80\xA6\0-\0Supprimer\0";
	char t[256]; int n = 0;
	for (const char *p = ITEMS; *p; p += strlen (p) + 1) { const char *s = TR (p); size_t l = strlen (s); memcpy (t + n, s, l + 1); n += (int) l + 1; }
	t[n] = 0;
	long k = ui_popup_local (mx + g_pvx, my + g_pvy, (long) t, 280);	// (the view's point, in the window)
	if (k == 0) secure_reveal (id);
	else if (k == 1) secure_copy (id);
	else if (k == 3) secure_unprotect (id);
	else if (k == 5) secure_delete (id);
}

// Each turn of the loop: the passages shown are masked again after their minute; the text copied in clear goes.
static void secure_tick ()
{
	unsigned now = ticks ();
	bool any = false;
	for (auto it = g_revealed.begin (); it != g_revealed.end (); )
		if ((int) (now - it->second.until) >= 0) { wipe (it->second.text); it = g_revealed.erase (it); any = true; } else ++it;
	if (any) relayout_all ();
	if (g_clipWipeAt && (int) (now - g_clipWipeAt) >= 0)
	{
		g_clipWipeAt = 0;
		char *b = new char[(size_t) g_clipN + 2];
		long n = ui_clip_get ((long) b, g_clipN + 2);
		if (n == g_clipN && str_hash (b, (size_t) n) == g_clipHash) ui_clip_set ((long) "", 0);
		memset (b, 0, (size_t) g_clipN + 2);
		delete[] b;
	}
	if (!g_pwCache.empty () && (int) (now - g_pwUntil) >= 0) wipe (g_pwCache);
}
static int secure_shown_seconds ()
{
	unsigned now = ticks (); int s = 0;
	for (auto &e : g_revealed) s = wmax (s, (int) (e.second.until - now) / 100);
	return g_revealed.empty () ? -1 : s;
}

} // namespace fo

#endif
