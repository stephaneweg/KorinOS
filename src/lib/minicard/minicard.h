//
// minicard.h -- la fenêtre d'un lecteur réduite en carte, en bas à droite, au-dessus des autres, et rendue ensuite
// comme elle était : sa place, sa taille, agrandie si elle l'était. Commun à Musique (src/apps/media), à Jamendo et
// aux apps web (Spotify : src/extra/onyxports/jet/webapp.cpp).
//
// Le bouton agrandir du cadre (un double-clic sur son haut, un glisser contre le haut de l'écran) est traité par
// Elegant, qui agrandit la carte et l'annonce par WEV_RESIZE. Sur une carte, il veut dire « la fenêtre » : l'app donne
// chaque WEV_RESIZE à resized () avant UIKit.
//
// Elegant garde pour chaque fenêtre un état « agrandie » et sa place d'avant, qu'aucun appel ne dit : une fenêtre
// agrandie qu'on réduirait telle quelle donnerait une carte « agrandie », dont le bouton rend l'ancienne taille.
// enter () la rend d'abord à sa place d'avant (deviné à sa géométrie, confirmé par la taille qu'Elegant annonce),
// leave () l'agrandit de nouveau. Chaque ui_maximize () envoie un WEV_RESIZE, compté dans m_skip pour l'écarter.
//
#ifndef KORIN_MINICARD_H
#define KORIN_MINICARD_H

#include <uikit.h>
#include <time.h>

class MiniCard
{
public:
	enum Answer { PASS, IGNORE, LEAVE };	// à UIKit ; rien à faire ; l'app quitte la carte (leave () et sa disposition)

	MiniCard (int w, int h) : m_w (w), m_h (h) {}
	bool on () const { return m_on; }

	// la fenêtre (u : ses variables) devient la carte
	void enter (const struct ui_vars *u)
	{
		if (m_on) return;
		m_on = true;
		m_size[0] = u->w;
		m_size[1] = u->h;
		m_placed = ui_window_pos ((long) m_pos) >= 0;
		m_full = m_wait = false;
		Area a = area ();
		if (m_placed && a.w > 0 && m_pos[1] == a.y && m_size[1] == a.h)
		{
			if (m_size[0] == a.w && m_pos[0] == 0)
			{
				toggle ();
				m_wait = true;		// (sa taille d'avant : le WEV_RESIZE qui suit)
				ui_window_pos ((long) m_normPos);
			}
			else if (m_size[0] == a.w / 2 && (m_pos[0] == 0 || m_pos[0] == a.w - a.w / 2))
				unsnap ();
		}
		ui_min_size (m_w, m_h);
		ui_resize (m_w, m_h);
		corner ();
		ui_window_top (1);
	}

	// la carte redevient la fenêtre (minw, minh : sa taille minimale) ; agrandie, elle reçoit ensuite son WEV_RESIZE
	void leave (int minw, int minh)
	{
		if (!m_on) return;
		m_on = false;
		ui_window_top (0);
		ui_min_size (minw, minh);
		const long *s = m_full ? m_norm : m_size, *p = m_full ? m_normPos : m_pos;
		ui_resize (s[0], s[1]);
		if (m_placed) ui_window_place (p[0], p[1]);
		if (m_full) ui_maximize ();
	}

	// un WEV_RESIZE de la fenêtre : w, h demandées par Elegant
	Answer resized (long w, long h)
	{
		if (m_wait)
		{
			m_wait = false;
			if (w == m_size[0] && h == m_size[1])
			{				// (elle n'était pas agrandie, juste à la taille de l'écran : on vient de le faire)
				toggle ();
				m_skip++;
				if (m_on) corner ();
			}
			else
			{
				m_norm[0] = w;
				m_norm[1] = h;
				m_full = m_on;
			}
			return IGNORE;
		}
		if (m_skip > 0) { m_skip--; return IGNORE; }
		if (!m_on) return PASS;
		Area a = area ();
		if (w == a.w && h == a.h)		// le bouton agrandir : l'état de la carte défait, puis la fenêtre
		{
			toggle ();
			m_skip++;
			return LEAVE;
		}
		if (w == a.w / 2 && h == a.h)		// glissée contre un côté : de nouveau dans son coin
		{
			unsnap ();
			corner ();
		}
		return IGNORE;				// (un bord tiré : la carte garde sa taille)
	}

	// un appui sur la carte, hors de ses boutons -> true au deuxième d'un double-clic : l'app quitte la carte
	bool pressed (long x, long y)
	{
		struct timespec ts;
		clock_gettime (CLOCK_MONOTONIC, &ts);
		long t = ts.tv_sec * 1000L + ts.tv_nsec / 1000000, dx = x - m_tapX, dy = y - m_tapY;
		bool twice = m_tap && t - m_tap < 450 && dx > -6 && dx < 6 && dy > -6 && dy < 6;	// (comme UIKit)
		m_tap = twice ? 0 : t;
		m_tapX = x;
		m_tapY = y;
		return m_on && twice;
	}

private:
	struct Area { long w, h, y; };

	static Area area ()				// la place d'une fenêtre agrandie
	{
		long s[4] = { 0, 0, 0, 0 };		// largeur, hauteur, réserves en bas et en haut
		if (ui_screen ((long) s) < 0) return { 0, 0, 0 };
		return { s[0], s[1] - s[2] - s[3], s[3] };
	}
	void toggle () { ui_maximize (); }
	void unsnap () { toggle (); toggle (); m_skip += 2; }	// (une moitié : agrandie, puis rendue)
	void corner ()
	{
		Area a = area ();
		if (a.w > 0) ui_window_place (a.w - m_w - FRAME_BORDER - 16, a.y + a.h - m_h - FRAME_BORDER - 16);
	}

	int m_w, m_h, m_skip = 0;
	long m_tap = 0, m_tapX = 0, m_tapY = 0;		// le dernier appui
	bool m_on = false, m_placed = false;
	bool m_full = false, m_wait = false;		// elle était agrandie ; sa taille d'avant est attendue
	long m_size[2] = { 0, 0 }, m_pos[2] = { 0, 0 };		// la fenêtre quand on l'a réduite
	long m_norm[2] = { 0, 0 }, m_normPos[2] = { 0, 0 };	// agrandie : sa place d'avant
};

#endif
