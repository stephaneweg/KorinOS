/*
 * QEMU : l'affichage korin (-display korin), une fenêtre de Korin OS par UIKit.
 *
 * La console 0 de QEMU (la carte graphique de l'invité) est une fenêtre d'UIKit : cadre et couleurs du thème du
 * bureau, titre = -name. Le haut du contenu (KORIN_BAND px) est la bande que le cadre prend pour déplacer la
 * fenêtre (Korin n'a pas de barre de titre) : on y écrit le titre et l'état de la machine ; l'image de l'invité
 * est dessous, à sa taille quand elle tient dans l'écran, réduite sinon (pixman, filtre bilinéaire), et suit la
 * fenêtre quand on la redimensionne.
 *
 * Les rectangles changés (dpy_gfx_update) sont réunis, puis recopiés et montrés une fois par tour de
 * rafraîchissement (dpy_refresh, toutes les 30 ms), qui lit aussi les événements d'UIKit :
 *   - clavier : les codes de touche de Korin sont ceux du HID (la place de la touche, pas son caractère) ;
 *     qemu_input_map_usb_to_qcode les donne à QEMU, et le système de l'invité applique sa propre disposition
 *     (AZERTY, US…), comme sur une vraie machine ;
 *   - souris : absolue si l'invité a une tablette (-device usb-tablet) ; relative sinon : un clic dans l'image
 *     prend le pointeur (ui_pointer_lock), Ctrl+Alt+G le rend ; molette ;
 *   - fermer la fenêtre : la machine s'arrête (comme -display sdl) ; menus Machine et Affichage dans la barre.
 *
 * -display korin,show=off (le front end « Machines virtuelles », comme VMConnect d'Hyper-V) : pas de fenêtre au
 * départ ; la console est tenue quand même (QEMU dessine, le screendump de QMP marche). SIGUSR2 envoyé au process
 * demande « montre-toi » : la fenêtre s'ouvre (à la taille de l'image, réduite à l'écran, centrée) ou revient
 * devant. Le bouton fermer la ferme sans arrêter la machine ; un autre SIGUSR2 la rouvre. Sans show=off, SIGUSR2
 * ramène aussi la fenêtre devant, et fermer arrête la machine comme avant.
 *
 * Tout se fait sur le fil principal de QEMU (BQL tenu), le seul qui parle à UIKit (korin-uikit.c) ; le gestionnaire
 * de SIGUSR2 ne fait que poser un drapeau, lu au tour de rafraîchissement suivant.
 *
 * Copyright (c) 2026 Stéphane Wegener and the Korin OS contributors.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "qemu/osdep.h"
#include "qemu/module.h"
#include "qemu/main-loop.h"
#include "qemu/error-report.h"
#include "qapi/qapi-commands-misc.h"
#include "ui/console.h"
#include "ui/input.h"
#include "ui/kbd-state.h"
#include "system/runstate.h"
#include "system/system.h"

#include "korin-uikit.h"

#define KORIN_BAND 36
/* le tour de rafraîchissement quand la fenêtre est fermée (le délai de réponse à SIGUSR2), en ms */
#define KORIN_HIDDEN_INTERVAL 200

/* SIGUSR2 reçu : « montre-toi » (posé par le gestionnaire, sur n'importe quel fil) */
static volatile sig_atomic_t korin_show_request;

enum {
    MENU_PAUSE = 1,
    MENU_RESET = 2,
    MENU_POWERDOWN = 3,
    MENU_QUIT = 4,
    MENU_MAXIMIZE = 10,
    MENU_REAL_SIZE = 11,
};

typedef struct KorinConsole {
    DisplayChangeListener dcl;
    DisplayOptions *opts;
    DisplaySurface *surface;
    QKbdState *kbd;
    long win;
    bool show_off;          /* -display korin,show=off : fermer cache, SIGUSR2 montre */
    bool visible;           /* une fenêtre est voulue */
    char title[256];
    /* la fenêtre : ses pixels, vus par pixman */
    int ww, wh;
    uint32_t *pix;
    pixman_image_t *dst;
    /* l'image de l'invité (une vue à soi des pixels de la surface, pour la mise à l'échelle) */
    pixman_image_t *src;
    int sw, sh;
    /* la place de l'image dans la fenêtre */
    int ox, oy, dw, dh;
    bool scaled;
    /* la zone changée depuis le dernier tour, en pixels de l'invité */
    bool dirty;
    int dx0, dy0, dx1, dy1;
    bool evlog;             /* KORIN_QEMU_EVLOG=1 : les événements d'UIKit sur stderr */
    /* la souris */
    bool grabbed;
    bool press_in_image;    /* un appui dans l'image, souris relative non prise */
    bool grab_pending;      /* l'appui et le relâchement y sont : prendre le pointeur à la fin du tour */
    uint32_t buttons;
    bool have_last;
    int last_x, last_y;
} KorinConsole;

static Notifier mouse_mode_notifier;

static KorinConsole kc;

static const char *state_text(void)
{
    if (kc.grabbed) {
        return "Ctrl+Alt+G : rendre la souris";
    }
    return runstate_is_running() ? "" : "En pause";
}

static void band(KorinConsole *k)
{
    kui_band(k->win, KORIN_BAND, k->title, state_text());
}

/* la place de l'image : à sa taille, centrée, si elle tient ; réduite à la fenêtre (proportions gardées) sinon */
static void layout(KorinConsole *k)
{
    int aw = k->ww, ah = k->wh - KORIN_BAND;

    k->scaled = false;
    k->dw = k->sw;
    k->dh = k->sh;
    if (aw <= 0 || ah <= 0 || k->sw <= 0 || k->sh <= 0) {
        k->ox = 0;
        k->oy = KORIN_BAND;
        k->dw = k->dh = 0;
        return;
    }
    if (k->sw > aw || k->sh > ah) {
        if ((int64_t)aw * k->sh <= (int64_t)ah * k->sw) {
            k->dw = aw;
            k->dh = MAX(1, (int)((int64_t)aw * k->sh / k->sw));
        } else {
            k->dh = ah;
            k->dw = MAX(1, (int)((int64_t)ah * k->sw / k->sh));
        }
        k->scaled = true;
    }
    k->ox = (aw - k->dw) / 2;
    k->oy = KORIN_BAND + (ah - k->dh) / 2;
    if (k->src) {
        pixman_transform_t t;
        pixman_transform_init_identity(&t);
        if (k->scaled) {
            pixman_transform_init_scale(&t, pixman_double_to_fixed((double)k->sw / k->dw),
                                        pixman_double_to_fixed((double)k->sh / k->dh));
        }
        pixman_image_set_transform(k->src, &t);
        pixman_image_set_filter(k->src, k->scaled ? PIXMAN_FILTER_BILINEAR : PIXMAN_FILTER_NEAREST, NULL, 0);
        pixman_image_set_repeat(k->src, PIXMAN_REPEAT_PAD);
    }
}

/* les pixels de la fenêtre (après une création ou un changement de taille : ils changent d'adresse) */
static void bind_window(KorinConsole *k)
{
    if (k->dst) {
        pixman_image_unref(k->dst);
        k->dst = NULL;
    }
    k->pix = kui_pixels(k->win, &k->ww, &k->wh);
    if (k->pix && k->ww > 0 && k->wh > 0) {
        k->dst = pixman_image_create_bits(PIXMAN_x8r8g8b8, k->ww, k->wh, k->pix, k->ww * 4);
    }
    layout(k);
}

/* un rectangle de l'invité vers la fenêtre, puis montré */
static void paint(KorinConsole *k, int x, int y, int w, int h)
{
    int x0, y0, x1, y1;

    if (!k->dst || !k->src || w <= 0 || h <= 0 || k->dw <= 0) {
        return;
    }
    if (k->scaled) {
        /* (un pixel de plus autour : le filtre bilinéaire mélange les voisins) */
        x0 = (int)((int64_t)MAX(x - 1, 0) * k->dw / k->sw);
        y0 = (int)((int64_t)MAX(y - 1, 0) * k->dh / k->sh);
        x1 = (int)(((int64_t)MIN(x + w + 1, k->sw) * k->dw + k->sw - 1) / k->sw);
        y1 = (int)(((int64_t)MIN(y + h + 1, k->sh) * k->dh + k->sh - 1) / k->sh);
    } else {
        x0 = x;
        y0 = y;
        x1 = x + w;
        y1 = y + h;
    }
    x1 = MIN(x1, k->dw);
    y1 = MIN(y1, k->dh);
    if (x1 <= x0 || y1 <= y0) {
        return;
    }
    pixman_image_composite32(PIXMAN_OP_SRC, k->src, NULL, k->dst, x0, y0, 0, 0,
                             k->ox + x0, k->oy + y0, x1 - x0, y1 - y0);
    kui_update(k->win, k->ox + x0, k->oy + y0, x1 - x0, y1 - y0);
}

/* toute la fenêtre : bande, marges (couleur du thème), image */
static void redraw(KorinConsole *k)
{
    uint32_t edge;
    pixman_color_t c;
    pixman_image_t *fill;
    int ah;

    if (!k->dst) {
        return;
    }
    band(k);
    edge = kui_token(KUI_TOK_SUNKEN);
    c.red = ((edge >> 16) & 255) * 0x101;
    c.green = ((edge >> 8) & 255) * 0x101;
    c.blue = (edge & 255) * 0x101;
    c.alpha = 0xffff;
    fill = pixman_image_create_solid_fill(&c);
    ah = k->wh - KORIN_BAND;
    if (ah > 0) {
        /* (les quatre bandes autour de l'image) */
        pixman_image_composite32(PIXMAN_OP_SRC, fill, NULL, k->dst, 0, 0, 0, 0, 0, KORIN_BAND,
                                 k->ww, k->oy - KORIN_BAND);
        pixman_image_composite32(PIXMAN_OP_SRC, fill, NULL, k->dst, 0, 0, 0, 0, 0, k->oy + k->dh,
                                 k->ww, k->wh - k->oy - k->dh);
        pixman_image_composite32(PIXMAN_OP_SRC, fill, NULL, k->dst, 0, 0, 0, 0, 0, k->oy, k->ox, k->dh);
        pixman_image_composite32(PIXMAN_OP_SRC, fill, NULL, k->dst, 0, 0, 0, 0, k->ox + k->dw, k->oy,
                                 k->ww - k->ox - k->dw, k->dh);
        kui_update(k->win, 0, KORIN_BAND, k->ww, ah);
    }
    pixman_image_unref(fill);
    paint(k, 0, 0, k->sw, k->sh);
    k->dirty = false;
}

/* la taille de fenêtre pour une image sw x sh : la sienne, réduite pour tenir dans l'écran */
static void window_size_for(int sw, int sh, int *w, int *h)
{
    int scw, sch, bottom, top, aw, ah;

    kui_screen(&scw, &sch, &bottom, &top);
    aw = scw > 0 ? scw - 16 : sw;
    ah = sch > 0 ? sch - bottom - top - KORIN_BAND - 16 : sh;
    *w = sw;
    *h = sh;
    if (aw > 0 && ah > 0 && (sw > aw || sh > ah)) {
        if ((int64_t)aw * sh <= (int64_t)ah * sw) {
            *w = aw;
            *h = (int)((int64_t)aw * sh / sw);
        } else {
            *h = ah;
            *w = (int)((int64_t)ah * sw / sh);
        }
    }
    *w = MAX(*w, 320);
    *h = MAX(*h, 200) + KORIN_BAND;
}

static void create_window(KorinConsole *k)
{
    int w, h, scw, sch, bottom, top;

    window_size_for(k->sw, k->sh, &w, &h);
    kui_screen(&scw, &sch, &bottom, &top);
    k->win = kui_window(MAX((scw - w) / 2, 0), MAX(top + (sch - bottom - top - h) / 2, top), w, h, k->title);
    if (k->win <= 0) {
        error_report("korin: UIKit refuse la fenêtre");
        exit(1);
    }
    kui_menu(k->win,
             "MMachine\n"
             "I1\tPause\tCtrl+Alt+P\n"
             "-\n"
             "I2\tRéinitialiser\n"
             "I3\tÉteindre (ACPI)\n"
             "-\n"
             "I4\tArrêter tout de suite\n"
             "MAffichage\n"
             "I10\tAgrandir la fenêtre\n"
             "I11\tTaille réelle\n");
    kui_menu_check(MENU_PAUSE, !runstate_is_running());
    bind_window(k);
}

/* ---- les opérations de la console ---------------------------------------------------------------------- */

static void korin_update(DisplayChangeListener *dcl, int x, int y, int w, int h)
{
    KorinConsole *k = container_of(dcl, KorinConsole, dcl);

    x = MAX(x, 0);
    y = MAX(y, 0);
    w = MIN(x + w, k->sw) - x;
    h = MIN(y + h, k->sh) - y;
    if (w <= 0 || h <= 0) {
        return;
    }
    if (!k->dirty) {
        k->dx0 = x;
        k->dy0 = y;
        k->dx1 = x + w;
        k->dy1 = y + h;
        k->dirty = true;
    } else {
        k->dx0 = MIN(k->dx0, x);
        k->dy0 = MIN(k->dy0, y);
        k->dx1 = MAX(k->dx1, x + w);
        k->dy1 = MAX(k->dy1, y + h);
    }
}

static void korin_switch(DisplayChangeListener *dcl, DisplaySurface *s)
{
    KorinConsole *k = container_of(dcl, KorinConsole, dcl);
    int old_w = k->sw, old_h = k->sh;

    k->surface = s;
    if (k->src) {
        pixman_image_unref(k->src);
        k->src = NULL;
    }
    if (!s) {
        k->sw = k->sh = 0;
        return;
    }
    k->sw = surface_width(s);
    k->sh = surface_height(s);
    k->src = pixman_image_create_bits(surface_format(s), k->sw, k->sh, surface_data(s), surface_stride(s));
    if (!k->win) {
        if (!k->visible) {
            return;             /* (show=off : la fenêtre viendra avec SIGUSR2) */
        }
        create_window(k);
    } else if (k->sw != old_w || k->sh != old_h) {
        int w, h;
        window_size_for(k->sw, k->sh, &w, &h);
        kui_resize(k->win, w, h);
        bind_window(k);
    } else {
        layout(k);
    }
    redraw(k);
}

static bool korin_check_format(DisplayChangeListener *dcl, pixman_format_code_t format)
{
    /* (le format de la fenêtre ; pixman convertit les autres, mais celui-ci se recopie tel quel) */
    return format == PIXMAN_x8r8g8b8 || format == PIXMAN_a8r8g8b8;
}

/* ---- les événements ------------------------------------------------------------------------------------- */

static void grab(KorinConsole *k, bool on)
{
    if (k->grabbed == on || !k->win) {
        return;
    }
    k->grabbed = on;
    kui_pointer_lock(k->win, on);
    band(k);
}

static void on_key(KorinConsole *k, const KuiEvent *ev)
{
    QemuConsole *con = k->dcl.con;
    int hid = ev->code & 0xff;
    bool down = ev->kind != 0;
    QKeyCode q = hid < qemu_input_map_usb_to_qcode_len ? qemu_input_map_usb_to_qcode[hid] : Q_KEY_CODE_UNMAPPED;

    /* Ctrl+Alt+G : rend la souris prise */
    if (down && hid == 0x0a && (ev->mods & KUI_MOD_CTRL) && (ev->mods & KUI_MOD_ALT)) {
        grab(k, false);
        return;
    }
    /* Ctrl+Alt+P : pause / reprise, comme le menu */
    if (down && hid == 0x13 && (ev->mods & KUI_MOD_CTRL) && (ev->mods & KUI_MOD_ALT)) {
        if (runstate_is_running()) {
            qmp_stop(NULL);
        } else {
            qmp_cont(NULL);
        }
        return;
    }
    if (q == Q_KEY_CODE_UNMAPPED) {
        return;
    }
    if (qemu_console_is_graphic(con)) {
        qkbd_state_key_event(k->kbd, q, down);
    } else if (down && QEMU_IS_TEXT_CONSOLE(con)) {
        if (ev->ch >= 32 && ev->ch != 127) {
            char utf8[8];
            int n = g_unichar_to_utf8(ev->ch, utf8);
            qemu_text_console_put_string(QEMU_TEXT_CONSOLE(con), utf8, n);
        } else {
            qemu_text_console_put_qcode(QEMU_TEXT_CONSOLE(con), q, (ev->mods & KUI_MOD_CTRL) != 0);
        }
    }
}

static void on_mouse(KorinConsole *k, const KuiEvent *ev)
{
    static uint32_t bmap[INPUT_BUTTON__MAX] = {
        [INPUT_BUTTON_LEFT] = 1,
        [INPUT_BUTTON_RIGHT] = 2,
        [INPUT_BUTTON_MIDDLE] = 4,
    };
    QemuConsole *con = k->dcl.con;
    uint32_t b = ev->code & 7;
    int gx, gy;

    if (!k->surface || k->dw <= 0 || k->dh <= 0) {
        return;
    }
    if (ev->kind == KUI_M_REL) {
        /* (un déplacement relatif : les points de l'invité, à l'échelle de l'image) */
        qemu_input_queue_rel(con, INPUT_AXIS_X, (int)((int64_t)ev->x * k->sw / k->dw));
        qemu_input_queue_rel(con, INPUT_AXIS_Y, (int)((int64_t)ev->y * k->sh / k->dh));
    } else {
        /* (la bande du haut est au cadre : rien n'en sort vers l'invité, sauf un relâchement) */
        if (ev->y < KORIN_BAND && !k->buttons) {
            return;
        }
        /* Une souris relative (PS/2, sans tablette) : un clic dans l'image (appui puis relâchement) prend le
         * pointeur, à la fin du tour d'événements. Pas à l'appui : Elegant donne à la fenêtre l'appui sur un
         * bouton du cadre avec la dernière position vue dans le contenu (vu avec KORIN_QEMU_EVLOG : appui sur
         * « fermer » rendu en 320, 243) ; prendre le pointeur là empêchait le cadre de recevoir le clic. */
        if (!qemu_input_is_absolute(con) && !k->grabbed) {
            bool in = ev->x >= k->ox && ev->x < k->ox + k->dw && ev->y >= k->oy && ev->y < k->oy + k->dh;
            if (ev->kind == 1) {
                k->press_in_image = in;
            } else if (ev->kind == 2) {
                k->grab_pending = k->press_in_image && in;
                k->press_in_image = false;
            }
            return;
        }
        gx = (int)((int64_t)(ev->x - k->ox) * k->sw / k->dw);
        gy = (int)((int64_t)(ev->y - k->oy) * k->sh / k->dh);
        gx = MAX(0, MIN(gx, k->sw - 1));
        gy = MAX(0, MIN(gy, k->sh - 1));
        if (qemu_input_is_absolute(con)) {
            qemu_input_queue_abs(con, INPUT_AXIS_X, gx, 0, k->sw);
            qemu_input_queue_abs(con, INPUT_AXIS_Y, gy, 0, k->sh);
        } else if (k->have_last) {
            /* (pas de capture de la souris sous Korin : les écarts de la flèche du bureau) */
            qemu_input_queue_rel(con, INPUT_AXIS_X, gx - k->last_x);
            qemu_input_queue_rel(con, INPUT_AXIS_Y, gy - k->last_y);
        }
        k->last_x = gx;
        k->last_y = gy;
        k->have_last = true;
    }
    if (b != k->buttons) {
        qemu_input_update_buttons(con, bmap, k->buttons, b);
        k->buttons = b;
    }
    qemu_input_event_sync();
}

static void on_wheel(KorinConsole *k, const KuiEvent *ev)
{
    QemuConsole *con = k->dcl.con;
    int n = ev->y;
    InputButton btn = n > 0 ? INPUT_BUTTON_WHEEL_UP : INPUT_BUTTON_WHEEL_DOWN;

    for (n = MIN(abs(n), 10); n > 0; n--) {
        qemu_input_queue_btn(con, btn, true);
        qemu_input_event_sync();
        qemu_input_queue_btn(con, btn, false);
        qemu_input_event_sync();
    }
}

static void on_menu(KorinConsole *k, int id)
{
    switch (id) {
    case MENU_PAUSE:
        if (runstate_is_running()) {
            qmp_stop(NULL);
        } else {
            qmp_cont(NULL);
        }
        break;
    case MENU_RESET:
        qemu_system_reset_request(SHUTDOWN_CAUSE_HOST_UI);
        break;
    case MENU_POWERDOWN:
        qemu_system_powerdown_request();
        break;
    case MENU_QUIT:
        qemu_system_shutdown_request(SHUTDOWN_CAUSE_HOST_UI);
        break;
    case MENU_MAXIMIZE:
        kui_maximize(k->win);       /* (Elegant répond par KUI_EV_RESIZE) */
        break;
    case MENU_REAL_SIZE:
        if (k->sw > 0) {
            int w, h;
            window_size_for(k->sw, k->sh, &w, &h);
            kui_resize(k->win, w, h);
            bind_window(k);
            redraw(k);
        }
        break;
    }
}

/* show=off : la fenêtre est fermée, la machine continue ; un SIGUSR2 la rouvre */
static void hide_window(KorinConsole *k)
{
    if (!k->win) {
        return;
    }
    grab(k, false);
    qkbd_state_lift_all_keys(k->kbd);
    kui_window_close(k->win);
    k->win = 0;
    if (k->dst) {
        pixman_image_unref(k->dst);
        k->dst = NULL;
    }
    k->pix = NULL;
    k->dirty = false;
    k->visible = false;
    k->buttons = 0;
    k->have_last = false;
    k->press_in_image = k->grab_pending = false;
    update_displaychangelistener(&k->dcl, KORIN_HIDDEN_INTERVAL);
}

/* SIGUSR2 : la fenêtre s'ouvre, ou revient devant */
static void show_window(KorinConsole *k)
{
    k->visible = true;
    update_displaychangelistener(&k->dcl, 0);
    if (k->win) {
        kui_raise(k->win);
        return;
    }
    if (!k->surface) {
        return;                 /* (pas encore d'image : la fenêtre viendra avec elle, korin_switch) */
    }
    create_window(k);
    graphic_hw_update(k->dcl.con);
    redraw(k);
    kui_raise(k->win);
}

static void poll_events(KorinConsole *k)
{
    KuiEvent ev;
    int t;
    bool closing = false;

    while ((t = kui_poll(&ev, 0)) > 0) {
        if (k->evlog) {
            fprintf(stderr, "korin: événement %d sorte %d x %d y %d code %d car %d mods %x\n", t, ev.kind, ev.x,
                    ev.y, ev.code, ev.ch, ev.mods);
        }
        switch (t) {
        case KUI_EV_KEY:
            on_key(k, &ev);
            break;
        case KUI_EV_MOUSE:
            on_mouse(k, &ev);
            break;
        case KUI_EV_WHEEL:
            on_wheel(k, &ev);
            break;
        case KUI_EV_CLOSE:
            closing = true;
            k->grab_pending = false;
            if (k->show_off) {
                hide_window(k);
                return;         /* (plus de fenêtre : plus d'événements à lire) */
            }
            if (!k->opts->has_window_close || k->opts->window_close) {
                qemu_system_shutdown_request(SHUTDOWN_CAUSE_HOST_UI);
            }
            break;
        case KUI_EV_FOCUS:
            if (!ev.kind) {
                qkbd_state_lift_all_keys(k->kbd);
                grab(k, false);
            }
            break;
        case KUI_EV_MENU:
            on_menu(k, ev.code);
            break;
        case KUI_EV_RESIZE:
            if (ev.x > 0 && ev.y > 0) {
                kui_resize(k->win, ev.x, ev.y);
                bind_window(k);
                redraw(k);
            }
            break;
        case KUI_EV_THEME:
            redraw(k);
            break;
        default:
            break;
        }
    }
    if (k->grab_pending && !closing && k->win) {
        k->grab_pending = false;
        grab(k, true);
    }
}

static void korin_refresh(DisplayChangeListener *dcl)
{
    KorinConsole *k = container_of(dcl, KorinConsole, dcl);

    if (korin_show_request) {
        korin_show_request = 0;
        show_window(k);
    }
    if (!k->win) {
        return;                 /* (fenêtre fermée : rien à montrer ; screendump fait sa propre mise à jour) */
    }
    graphic_hw_update(dcl->con);
    if (k->dirty) {
        k->dirty = false;
        paint(k, k->dx0, k->dy0, k->dx1 - k->dx0, k->dy1 - k->dy0);
    }
    if (k->win) {
        poll_events(k);
    }
}

static const DisplayChangeListenerOps korin_ops = {
    .dpy_name = "korin",
    .dpy_gfx_update = korin_update,
    .dpy_gfx_switch = korin_switch,
    .dpy_gfx_check_format = korin_check_format,
    .dpy_refresh = korin_refresh,
};

static void korin_runstate(void *opaque, bool running, RunState state)
{
    KorinConsole *k = opaque;

    if (k->win) {
        band(k);
        kui_menu_check(MENU_PAUSE, !running);
    }
}

static void korin_mouse_mode(Notifier *n, void *data)
{
    kc.have_last = false;
    if (qemu_input_is_absolute(kc.dcl.con)) {
        grab(&kc, false);
    }
}

static void korin_sigusr2(int sig)
{
    korin_show_request = 1;
}

/* tôt (avant la machine) : un SIGUSR2 qui arrive pendant le démarrage ne tue pas QEMU (action par défaut) */
static void korin_display_early_init(DisplayOptions *o)
{
    struct sigaction sa;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = korin_sigusr2;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR2, &sa, NULL);
}

static void korin_display_init(DisplayState *ds, DisplayOptions *o)
{
    QemuConsole *con = qemu_console_lookup_by_index(0);

    assert(o->type == DISPLAY_TYPE_KORIN);
    if (!kui_open()) {
        error_report("korin: pas d'UIKit (pas de bureau, ou pas de polices) ; -display none ou -vnc");
        exit(1);
    }
    if (!con) {
        return;
    }
    kc.opts = o;
    kc.show_off = o->u.korin.has_show && !o->u.korin.show;
    kc.visible = !kc.show_off || korin_show_request;
    korin_show_request = 0;
    kc.evlog = getenv("KORIN_QEMU_EVLOG") != NULL;
    if (qemu_name && *qemu_name) {
        g_strlcpy(kc.title, qemu_name, sizeof(kc.title));
    } else {
        g_strlcpy(kc.title, "QEMU", sizeof(kc.title));
    }
    kc.dcl.ops = &korin_ops;
    kc.dcl.con = con;
    kc.kbd = qkbd_state_init(con);
    register_displaychangelistener(&kc.dcl);
    if (!kc.visible) {
        update_displaychangelistener(&kc.dcl, KORIN_HIDDEN_INTERVAL);
    }
    mouse_mode_notifier.notify = korin_mouse_mode;
    qemu_add_mouse_mode_change_notifier(&mouse_mode_notifier);
    qemu_add_vm_change_state_handler(korin_runstate, &kc);
}

static QemuDisplay qemu_display_korin = {
    .type = DISPLAY_TYPE_KORIN,
    .early_init = korin_display_early_init,
    .init = korin_display_init,
};

static void register_korin(void)
{
    qemu_display_register(&qemu_display_korin);
}

type_init(register_korin);
