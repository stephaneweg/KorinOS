/*
 * korin-uikit.h : ce que l'affichage korin de QEMU (ui/korin.c) prend à UIKit, le kit des fenêtres de Korin OS.
 * Seul korin-uikit.c voit les en-têtes d'UIKit (uikit.h, uikit_abi.h : des centaines de ui_* et de constantes) ;
 * korin.c ne voit que ces fonctions. Même montage que la QPA korin de Qt (tools/qt/qpa/korin_ui.h du dépôt de
 * Korin). Tout se fait sur le fil principal de QEMU (celui de la boucle, avec le BQL).
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef UI_KORIN_UIKIT_H
#define UI_KORIN_UIKIT_H

#include <stdint.h>

/* types d'événements (WEV_* de src/inc/armpi.inc et ws_ext.inc) */
#define KUI_EV_KEY      1   /* kind 1 appui / 0 relâche ; code = touche HID, ch = caractère, mods */
#define KUI_EV_MOUSE    2   /* kind 0 déplacement, 1 appui, 2 relâche, 3 relatif ; x, y ; code = boutons */
#define KUI_EV_CLOSE    3
#define KUI_EV_WHEEL    4   /* y = crans, positif vers le haut */
#define KUI_EV_FOCUS    5   /* kind 1 gagné / 0 perdu */
#define KUI_EV_MENU     7   /* code = id de l'entrée choisie */
#define KUI_EV_RESIZE   8   /* x, y = largeur, hauteur demandées */
#define KUI_EV_SCREEN   12  /* x, y = taille de l'écran */
#define KUI_EV_THEME    14  /* le thème du bureau a changé */

#define KUI_M_REL       3

/* EV_MODS : l'octet des modificateurs du HID */
#define KUI_MOD_CTRL    0x11
#define KUI_MOD_SHIFT   0x22
#define KUI_MOD_ALT     0x44

/* les jetons du thème dont l'affichage se sert */
#define KUI_TOK_FACE    0
#define KUI_TOK_SUNKEN  1
#define KUI_TOK_TEXT2   2

typedef struct KuiEvent {
    int type, kind, x, y, code, ch, mods;
    long win;
} KuiEvent;

/* UIKit ouvert, polices chargées -> 1 ; 0 : pas d'UIKit (pas de bureau) */
int kui_open(void);
/* largeur, hauteur de l'écran, bandes réservées en bas et en haut (panneau, barre de menus) */
void kui_screen(int *w, int *h, int *bottom, int *top);
/* -> poignée de la fenêtre (<= 0 : refusée) ; fenêtre à cadre, redimensionnable */
long kui_window(int x, int y, int w, int h, const char *title);
void kui_window_close(long win);
void kui_title(long win, const char *title);
/* la fenêtre prend la taille demandée ; ses pixels changent d'adresse */
void kui_resize(long win, int w, int h);
void kui_maximize(long win);
/* au premier plan (et rendue si elle était réduite) */
void kui_raise(long win);
/* les pixels du contenu (0x00RRGGBB, pas = w * 4) et sa taille */
uint32_t *kui_pixels(long win, int *w, int *h);
/* montre un rectangle du contenu */
void kui_update(long win, int x, int y, int w, int h);
/* la bande du haut (band px : le cadre la prend pour déplacer la fenêtre), aux couleurs du thème, avec le
 * titre centré et un texte à gauche (état de la machine) */
void kui_band(long win, int band, const char *title, const char *status);
/* une couleur du thème (KUI_TOK_*), 0x00RRGGBB */
uint32_t kui_token(int which);
/* -> type de l'événement (0 : aucun) */
int kui_poll(KuiEvent *ev, int wait_ms);
/* les menus de l'app dans la barre de menus globale (texte de ui_menu) */
void kui_menu(long win, const char *text);
/* une entrée cochée (1) ou non (0) */
void kui_menu_check(long id, int on);
/* la fenêtre prend le pointeur (1 : les déplacements arrivent en relatif, KUI_M_REL) ou le rend (0) */
void kui_pointer_lock(long win, int on);

#endif
