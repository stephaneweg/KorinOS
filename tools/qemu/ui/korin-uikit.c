/*
 * korin-uikit.c : UIKit pour l'affichage korin de QEMU (korin-uikit.h). Repris de la QPA korin de Qt
 * (tools/qt/qpa/korin_ui.c du dépôt de Korin) : une console graphique de QEMU est une fenêtre d'UIKit (cadre et
 * couleurs du thème) ; korin.c recopie l'image de l'invité dans les pixels de la fenêtre (ui.surf) et les montre
 * (ui_update).
 *
 * UIKit garde une « fenêtre courante » (ui.win, ui.surf, ui.w, ui.h) : chaque fonction qui vise une fenêtre la
 * choisit d'abord par ui_window_use.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <string.h>
#include <uikit.h>

#include "korin-uikit.h"

static struct ui_vars ui;

int kui_open(void)
{
    return uikit_open(&ui);
}

void kui_screen(int *w, int *h, int *bottom, int *top)
{
    long scr[4] = { 0, 0, 0, 0 };

    ui_screen((long)scr);
    *w = (int)scr[0];
    *h = (int)scr[1];
    *bottom = (int)scr[2];
    *top = (int)scr[3];
}

long kui_window(int x, int y, int w, int h, const char *title)
{
    /* (contenu foncé, comme un jeu : les boutons du cadre en clair) */
    return ui_window_ex(x, y, w, h, (long)(title ? title : "QEMU"), WF_RESIZABLE);
}

void kui_window_close(long win)
{
    if (win > 0) {
        ui_window_close(win);
    }
}

void kui_title(long win, const char *title)
{
    ui_window_use(win);
    ui_title((long)(title ? title : ""));
}

void kui_resize(long win, int w, int h)
{
    long pos[2];
    int scw, sch, bottom, top;

    ui_window_use(win);
    ui_resize(w, h);
    /* l'invité change de résolution (640 x 480 puis 1280 x 800…) : la fenêtre, placée pour l'ancienne taille,
     * débordait de l'écran ; elle est recentrée si elle n'y tient plus */
    if (ui_window_pos((long)pos) < 0) {
        return;
    }
    kui_screen(&scw, &sch, &bottom, &top);
    if (scw > 0 && sch > 0 && (pos[0] + w > scw || pos[1] + h > sch - bottom)) {
        int x = (scw - w) / 2, y = top + (sch - bottom - top - h) / 2;
        ui_window_place(x < 0 ? 0 : x, y < top ? top : y);
    }
}

void kui_raise(long win)
{
    if (win > 0) {
        ui_raise(win);
    }
}

void kui_maximize(long win)
{
    ui_window_use(win);
    ui_maximize();
}

uint32_t *kui_pixels(long win, int *w, int *h)
{
    ui_window_use(win);
    *w = (int)ui.w;
    *h = (int)ui.h;
    return ui.surf;
}

void kui_update(long win, int x, int y, int w, int h)
{
    ui_window_use(win);
    ui_update(x, y, w, h);
}

static const unsigned *tokens(void)
{
    return (const unsigned *)ui_tokens();
}

uint32_t kui_token(int which)
{
    static const int map[] = { TJ_FACE, TJ_SUNKEN, TJ_TEXT2 };

    return tokens()[map[which] / 4] & 0xFFFFFF;
}

/* clair (0) ou foncé (1) : la luminance d'une couleur 0x00RRGGBB */
static int is_dark(unsigned rgb)
{
    unsigned r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;

    return (r * 299 + g * 587 + b * 114) / 1000 < 128;
}

void kui_band(long win, int band, const char *title, const char *status)
{
    const unsigned *tok;
    unsigned face;
    long w, px = 14, room;

    if (win <= 0) {
        return;
    }
    ui_window_use(win);
    tok = tokens();
    w = ui.w;
    if (w <= 0 || ui.h < band) {
        return;
    }
    face = tok[TJ_FACE / 4] & 0xFFFFFF;
    ui_fill(0, 0, w, band, face);
    ui_fill(0, band - 1, w, 1, tok[TJ_LINE / 4] & 0xFFFFFF);
    ui_frame_glyphs(is_dark(face) ? 1 : 0);
    /* le titre centré, sans empiéter sur les boutons du cadre (à droite, FRAME_CAP_W) */
    room = w - 2 * (FRAME_CAP_W + 8);
    if (title && *title && room > 40) {
        long tw = ui_text_width((long)title, px, (long)ui.font);
        if (tw > room) {
            tw = room;
        }
        ui_text_fit((long)title, (w - tw) / 2, (band + px) / 2 - 1, tok[TJ_TEXT1 / 4] & 0xFFFFFF, px,
                    (long)ui.font, room);
    }
    /* l'état (« en pause »…) à gauche, plus discret */
    if (status && *status && w > 2 * FRAME_CAP_W + 360) {
        ui_text_fit((long)status, 12, (band + 12) / 2 - 1, tok[TJ_TEXT2 / 4] & 0xFFFFFF, 12, (long)ui.font, 150);
    }
    ui_update(0, 0, w, band);
}

int kui_poll(KuiEvent *ev, int wait_ms)
{
    long t = ui_event(wait_ms);

    if (t <= 0) {
        return 0;
    }
    memset(ev, 0, sizeof(*ev));
    ev->type = (int)t;
    ev->kind = ui_ev_field(&ui, EV_KIND);
    ev->x = ui_ev_field(&ui, EV_X);
    ev->y = ui_ev_field(&ui, EV_Y);
    ev->code = ui_ev_field(&ui, EV_CODE);
    ev->ch = ui_ev_field(&ui, EV_CHAR);
    ev->mods = ui_ev_field(&ui, EV_MODS);
    ev->win = ui_ev_field(&ui, EV_WIN);
    return (int)t;
}

void kui_menu(long win, const char *text)
{
    ui_window_use(win);
    ui_menu((long)text);
}

void kui_menu_check(long id, int on)
{
    ui_menu_state(id, on ? UMS_CHECKED : 0);
}

void kui_pointer_lock(long win, int on)
{
    ui_window_use(win);
    ui_pointer_lock(on ? 1 : 0);
}
