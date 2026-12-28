# art.py -- les dessins des icones d'ARMPI. Repere 0..100 sur la tuile ; le symbole tient dans 14..86.
#
# @icon(nom, haut, bas) : couleurs de la tuile. Palette par famille, voisines differentes dans la liste des
# applications triee : systeme en ardoises, internet en bleus et sarcelles, bureautique franche, creation en
# magentas et violets, jeux vifs chacun le sien. Aucun logo de marque, aucun texte hors du « 2 » de 2048 et du « # »
# d'IRC, qui sont le sens meme de ces programmes.
import math
import numpy as np
from PIL import Image, ImageChops
from iconlib import Ic, Grad, Rad, tone, mix, light, dark, sub, add, inter, rgb, M

ICONS = {}
GLYPHS = {}
FREE = set()    # les icônes dessinées en objet libre, à la manière d'Adwaita (sans plaque)

WHITE = Grad(0xFFFFFF, 0xDDE4EE, 100)
PAPER = Grad(0xFFFFFF, 0xE9EDF3, 100)
INK = 0x2A3342


def icon(name, top, bottom, free=False):
    def deco(f):
        ICONS[name] = (top, bottom, f)
        if free:
            FREE.add(name)
        return f
    return deco


def obj(ic, m, face, side, depth=5.0, sh=.22):
    """Un objet à la manière d'Adwaita : sa face, et dessous son épaisseur (la même forme, plus sombre, descendue de
    depth), posé sur une ombre douce."""
    if ic.small:
        depth *= .7
    n = max(1, int(ic.u(depth)))
    step = max(1, n // 8)
    body = add(*[ImageChops.offset(m, 0, k) for k in range(0, n + 1, step)] + [ImageChops.offset(m, 0, n)])
    if not ic.small and sh:
        ic.shadow(body, dy=1.2, blur=1.6, op=sh, dx=0)
    ic.fill(body, side)
    ic.fill(m, face)
    return body


# --- objets à la manière d'Adwaita (palette de GNOME) -------------------------------------------------------------
def adw_doc(ic, x, y, w, h, fold=14, r=4, face=None, side=0xC0BFBC, depth=4):
    """Une feuille en objet : son coin replié, son épaisseur."""
    m = sub(ic.rr(x, y, w, h, r), ic.poly([(x + w - fold, y - 3), (x + w + 3, y - 3), (x + w + 3, y + fold)]))
    obj(ic, m, face if face else Grad(0xFFFFFF, 0xF6F5F4, 90), side, depth)
    ic.fill(ic.poly([(x + w - fold, y), (x + w, y + fold), (x + w - fold + 2, y + fold - 1)]), 0xDEDDDA)
    return m


def adw_screen(ic, x, y, w, h, face, body=0x3D3846, side=0x241F31, r=6, b=3.4):
    """Un écran en objet : le cadre sombre et son épaisseur ; rend le masque de la surface."""
    obj(ic, ic.rr(x, y, w, h, r), body, side, 4)
    f = ic.rr(x + b, y + b, w - 2 * b, h - 2 * b, max(1, r - b * .7))
    ic.fill(f, face)
    return f


def adw_stand(ic, y, w=30):
    """Le pied d'un écran : le col, le socle et son épaisseur."""
    ic.fill(ic.rr(44, y - 1, 12, 9, 0), Grad(0x9A9996, 0x77767B, 90))
    obj(ic, ic.rr(50 - w / 2, y + 7, w, 5, 2.5), 0xDEDDDA, 0x9A9996, 2.5, sh=.15)


# --- morceaux communs ---------------------------------------------------------------------------------------------
def doc(ic, x, y, w, h, fold=13, r=2.6, paint=PAPER):
    """Une feuille au coin replie."""
    p = ic.rr_pts(x, y, w, h, r)
    m = ic.rr(x, y, w, h, r)
    cut = ic.poly([(x + w - fold, y - 2), (x + w + 2, y - 2), (x + w + 2, y + fold)])
    m = sub(m, cut)
    ic.raised(m, paint)
    tri = ic.poly([(x + w - fold, y), (x + w, y + fold), (x + w - fold, y + fold)])
    ic.fill(tri, Grad(0xD3DBE6, 0xB5C0CF, 45))
    return m


def lines(ic, x, y, w, n, step, h=3.2, c=0xB9C4D2, last=.6):
    for i in range(n):
        ic.fill(ic.rr(x, y + i * step, w * (last if i == n - 1 else 1), h, h / 2), c)


def screen(ic, x, y, w, h, body=None, face=None, r=4, b=3):
    """Un cadre et sa surface ; rend le masque de la surface."""
    m = ic.rr(x, y, w, h, r)
    ic.raised(m, body if body else tone(0xE6EBF2, .3, .1))
    f = ic.rr(x + b, y + b, w - 2 * b, h - 2 * b, max(1, r - b * .6))
    ic.fill(f, face if face else 0x1E2632)
    return f


def stand(ic, y, h=6, w=22):
    ic.fill(ic.rr(50 - 4.5, y, 9, h + 1, 0), Grad(0xC7D0DC, 0x95A2B3, 90))
    ic.raised(ic.rr(50 - w / 2, y + h, w, 4, 2), WHITE)


def bolt(ic, cx, cy, s=1.0):
    p = [(4, -22), (-12, 4), (-1, 4), (-5, 22), (13, -6), (2, -6), (8, -22)]
    return ic.poly([(cx + a * s, cy + b * s) for a, b in p])


def play_tri(ic, cx, cy, r):
    p = [(cx - r * .62, cy - r), (cx + r * 1.02, cy), (cx - r * .62, cy + r)]
    return ic.soften(ic.poly(p), r * .05 + .4)


def tilted(ic, x, y, rx, ry, rot):
    """Une ellipse penchee."""
    ic.push(0, 0, 1, rot, (x, y))
    m = ic.ell(x, y, rx, ry)
    ic.pop()
    return m


def block(ic, x, y, s, c, r=None):
    """Un bloc biseaute (Tetris, briques)."""
    r = s * .14 if r is None else r
    ic.raised(ic.rr(x, y, s, s, r), Grad(light(c, .22), dark(c, .1), 110), sh=False, rim=.5, dk=.3, e=1.0)
    if not ic.small:
        ic.fill(ic.rr(x + s * .24, y + s * .24, s * .52, s * .52, r * .6), light(c, .18), .55)


def gamepad_body(ic, paint):
    """Manette arrondie generique : deux poignees."""
    m = add(ic.rr(17, 33, 66, 30, 15),
            ic.poly([(19, 50), (14, 68), (17, 75), (24, 76), (32, 66), (36, 58)]),
            ic.poly([(81, 50), (86, 68), (83, 75), (76, 76), (68, 66), (64, 58)]))
    m = ic.soften(m, 1.6)
    ic.raised(m, paint)
    return m


def cross_pad(ic, cx, cy, s, c):
    w = s * .36
    ic.fill(add(ic.rr(cx - s / 2, cy - w / 2, s, w, w * .25), ic.rr(cx - w / 2, cy - s / 2, w, s, w * .25)), c)


def card(ic, x, y, w, h, rot, suit, col, pipc=None):
    ic.push(0, 0, 1, rot, (x + w / 2, y + h / 2))
    m = ic.rr(x, y, w, h, 4)
    ic.raised(m, Grad(0xFFFFFF, 0xEEF1F5, 100))
    suit(ic, x + w / 2, y + h / 2, w * .3, col)
    ic.pop()


def heart(ic, cx, cy, r, c):
    p = []
    for i in range(121):
        t = i / 120 * 2 * math.pi
        x = 16 * math.sin(t) ** 3
        y = 13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)
        p.append((cx + x / 16 * r, cy - y / 16 * r - r * .02))
    ic.fill(ic.poly(p), Grad(light(c, .1), dark(c, .1), 100))


def spade(ic, cx, cy, r, c):
    p = []
    for i in range(121):
        t = i / 120 * 2 * math.pi
        x = 16 * math.sin(t) ** 3
        y = 13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)
        p.append((cx + x / 16 * r, cy + y / 16 * r - r * .12))
    m = add(ic.poly(p), ic.poly([(cx, cy + r * .1), (cx - r * .36, cy + r * 1.02), (cx + r * .36, cy + r * 1.02)]))
    ic.fill(m, Grad(light(c, .15), c, 100))


def diamond(ic, cx, cy, r, c):
    ic.fill(ic.poly([(cx, cy - r * 1.15), (cx + r * .82, cy), (cx, cy + r * 1.15), (cx - r * .82, cy)]), Grad(light(c, .1), dark(c, .1), 100))


# --- systeme ------------------------------------------------------------------------------------------------------
@icon('control', 0x7E8A9C, 0x434C5C, free=True)
def control(ic):
    """Un engrenage en objet (Adwaita) : gris clair, son épaisseur, le moyeu creusé."""
    g = sub(ic.gear(50, 47, 38, 28, 9), ic.circ(50, 47, 12))
    obj(ic, g, Grad(0xF6F5F4, 0xD8D6D3, 90), 0x8D8A86, 6)
    ic.fill(ic.circ(50, 47, 12), 0x5E5C64)
    ic.fill(ic.circ(50, 49.5, 9.5), 0x77767B)


@icon('files', 0x3CC1F2, 0x0C79C8, free=True)
def files(ic):
    """Un classeur à tiroirs fermés, en objet (Adwaita) : le corps clair, les tiroirs ambre, poignées et étiquettes."""
    obj(ic, ic.rr(14, 10, 72, 74, 8), Grad(0xFAFBFC, 0xDEE2E8, 90), 0xA9B1BD, 6)
    drawer = Grad(0xFFC94A, 0xF6A623, 90)
    for y in (16, 39, 62):
        obj(ic, ic.rr(20, y, 60, 18.5, 4), drawer, 0xC77712, 2.4, sh=0)
        if not ic.small:
            ic.fill(ic.rr(40, y + 3.4, 20, 5.2, 1.2), 0xFFFFFF, .9)
        ic.fill(ic.rr(37, y + 10.8, 26, 4.6, 2.3), 0x7A4A0E)


@icon('terminal', 0x3A404B, 0x14171D)
def terminal(ic):
    c = Grad(0x9DF7B8, 0x4CD988, 100)
    ic.shadow(ic.line([(24, 34), (43, 50), (24, 66)], 8), op=.4)
    ic.fill(ic.line([(24, 34), (43, 50), (24, 66)], 8), c)
    ic.fill(ic.rr(50, 62, 27, 8, 2.4), c)


@icon('claude', 0x5B4E8C, 0x2A2246)
def claude(ic):
    # l'agent de code : une bulle de conversation, une invite de terminal dedans, une etincelle
    p = ic.rr(14, 20, 66, 48, 12)
    tail = ic.poly([(26, 64), (24, 82), (42, 66)])
    ic.raised(add(p, tail), WHITE)
    c = Grad(0x7A5CE0, 0x4B33A8, 100)
    ic.fill(ic.line([(28, 34), (40, 44), (28, 54)], 6.5), c)
    ic.fill(ic.rr(45, 50, 20, 6, 2), c)
    s = ic.star(76, 22, 12, 4.2, 4, -90)
    ic.shadow(s, op=.35)
    ic.fill(s, Grad(0xFFE9A8, 0xF6B73C, 100))


@icon('mai', 0x2E86D6, 0x103E78)
def mai(ic):
    # l'agent de code MAI : la bulle de conversation de Claude, des chevrons de code dedans, une etincelle cyan
    p = ic.rr(14, 20, 66, 48, 12)
    tail = ic.poly([(26, 64), (24, 82), (42, 66)])
    ic.raised(add(p, tail), WHITE)
    c = Grad(0x2F8FE8, 0x1655A8, 100)
    ic.fill(ic.line([(36, 32), (26, 44), (36, 56)], 6), c)
    ic.fill(ic.line([(56, 32), (66, 44), (56, 56)], 6), c)
    ic.fill(ic.line([(49, 30), (43, 58)], 5), c)
    s = ic.star(76, 22, 12, 4.2, 4, -90)
    ic.shadow(s, op=.35)
    ic.fill(s, Grad(0xC8F6FF, 0x3CC8F0, 100))


@icon('taskman', 0x25B089, 0x0B6657, free=True)
def taskman(ic):
    """Le gestionnaire de tâches : un écran en objet, une courbe d'activité."""
    f = adw_screen(ic, 8, 14, 84, 66, Grad(0x1F3B3A, 0x14292A, 90))
    if not ic.small:
        for i in range(1, 4):
            ic.fill(ic.rr(11, 17 + i * 15, 78, .9), 0x8FF0A4, .16)
        for i in range(1, 5):
            ic.fill(ic.rr(11 + i * 15.6, 17, .9, 60), 0x8FF0A4, .16)
    p = [(11, 50), (32, 50), (40, 30), (50, 68), (59, 40), (65, 50), (89, 50)]
    ic.fill(ic.line(p, 9), 0x57E389, .16)
    ic.fill(ic.line(p, 4.8), Grad(0xC8FFD8, 0x57E389, 90))


@icon('disks', 0x66748A, 0x323A49, free=True)
def disks(ic):
    """Un disque dur ouvert, en objet : le boîtier, le plateau, le bras."""
    obj(ic, ic.rr(14, 10, 72, 76, 8), Grad(0xDEDDDA, 0xC0BFBC, 90), 0x77767B, 6)
    d = ic.circ(47, 44, 27)
    ic.fill(d, Rad(0xFFFFFF, 0xB4B2AF, .38, .32, .95))
    if not ic.small:
        for rr in (11, 15.5, 20, 24):
            ic.fill(ic.ring(47, 44, rr, .5), 0x77767B, .3)
    ic.fill(ic.circ(47, 44, 6.5), 0x5E5C64)
    ic.fill(ic.line([(76, 72), (70, 74), (52, 54)], 4.4), 0xE5A50A)
    ic.fill(ic.circ(75, 72, 5.2), 0xF5C211)
    if not ic.small:
        for x in (22, 78):
            ic.fill(ic.circ(x, 16.5, 2), 0x9A9996)


@icon('imgmount', 0x3584E4, 0x1A5FB4, free=True)
def imgmount(ic):
    """Images disque : une disquette de 3,5 pouces en objet (son coin coupé, le volet de métal, l'étiquette), et
    devant elle la flèche qui la monte."""
    body = sub(ic.rr(14, 12, 68, 72, 6), ic.poly([(68, 4), (90, 4), (90, 26)]))
    obj(ic, body, Grad(0x3584E4, 0x1C71D8, 90), 0x1A5FB4, 5)
    ic.fill(ic.rr(30, 12, 36, 24, 2), Grad(0xDEDDDA, 0xC0BFBC, 90))   # le volet
    ic.fill(ic.rr(52, 16, 8, 16, 1.5), 0x5E5C64)                       # sa fenêtre
    ic.fill(ic.rr(24, 46, 48, 34, 3), Grad(0xFFFFFF, 0xF6F5F4, 90))    # l'étiquette
    if not ic.small:
        for y in (54, 62, 70):
            ic.fill(ic.rr(30, y, 36, 2.2, 1.1), 0xC0BFBC)
    # la flèche vers le bas, dans une pastille verte
    obj(ic, ic.circ(74, 74, 15), Grad(0x57E389, 0x2EC27E, 90), 0x26A269, 3, sh=.2)
    ic.fill(ic.line([(74, 65), (74, 81)], 4.4), 0xFFFFFF)
    ic.fill(ic.line([(67, 75), (74, 82), (81, 75)], 4.4), 0xFFFFFF)


@icon('vmmanager', 0x3A6FD8, 0x1C3E8C, free=True)
def vmmanager(ic):
    """Machines virtuelles : un écran en objet, et dedans un autre ordinateur (une fenêtre qui a son propre écran)."""
    f = adw_screen(ic, 8, 12, 84, 58, Grad(0x3584E4, 0x1A5FB4, 90))
    # la fenêtre de la machine : son cadre clair, sa barre, son écran à elle
    ic.fill(inter(f, ic.rr(20, 21, 60, 42, 3.5)), Grad(0xFFFFFF, 0xDEDDDA, 90))
    ic.fill(inter(f, ic.rr(20, 21, 60, 8, 3.5)), 0x99C1F1)
    if not ic.small:
        for i, c in enumerate((0xED333B, 0xF6D32D, 0x57E389)):
            ic.fill(ic.circ(25.5 + i * 5.5, 25, 1.7), c)
    ic.fill(ic.rr(25, 33, 50, 25, 2), Grad(0x241F31, 0x3D3846, 90))
    ic.fill(ic.line([(30, 40), (36, 45.5), (30, 51)], 3.2), 0x8FF0A4)
    ic.fill(ic.rr(39, 49.5, 14, 3.2, 1.6), 0x8FF0A4)
    adw_stand(ic, 74)


@icon('pkgman', 0x7A69F0, 0x3E2DB5, free=True)
def pkgman(ic):
    """Le colis, vu de trois quarts : déjà un objet, plus grand, la bande d'adhésif."""
    top = [(50, 10), (88, 28), (50, 46), (12, 28)]
    left = [(12, 28), (50, 46), (50, 90), (12, 72)]
    right = [(88, 28), (50, 46), (50, 90), (88, 72)]
    if not ic.small:
        ic.shadow(ic.poly([(12, 28), (50, 10), (88, 28), (88, 72), (50, 90), (12, 72)]), dy=1.2, blur=1.6, op=.22, dx=0)
    ic.fill(ic.poly(left), Grad(0xCDAB8F, 0xB5835A, 90))
    ic.fill(ic.poly(right), Grad(0xB5835A, 0x986A44, 90))
    ic.fill(ic.poly(top), Grad(0xE9D2BC, 0xDCBFA2, 90))
    ic.fill(ic.poly([(28, 20.5), (66, 38.5), (66, 46), (75, 41.5), (75, 34), (37, 16)]), 0xF6F5F4, .95)
    if not ic.small:
        ic.fill(ic.line([(50, 46), (50, 90)], .9), 0x63452C, .35)


@icon('welcome', 0x6371F2, 0x3323A8, free=True)
def welcome(ic):
    """Une pierre taillée (le losange de Korin), plus grande, posée sur son ombre."""
    tl, tr, l, r = (30, 18), (70, 18), (8, 38), (92, 38)
    b = (50, 90)
    if not ic.small:
        ic.shadow(ic.poly([tl, tr, r, b, l]), dy=1.2, blur=1.6, op=.22, dx=0)
    a, c, t = (34, 38), (66, 38), (50, 18)
    ic.fill(ic.poly([tl, t, a]), 0xDCE8FB)
    ic.fill(ic.poly([t, tr, c]), 0xB9D2F6)
    ic.fill(ic.poly([t, a, c]), 0xFFFFFF)
    ic.fill(ic.poly([l, tl, a]), 0x99C1F1)
    ic.fill(ic.poly([r, tr, c]), 0x62A0EA)
    ic.fill(ic.poly([l, a, b]), Grad(0x99C1F1, 0x62A0EA, 90))
    ic.fill(ic.poly([a, c, b]), Grad(0xDCE8FB, 0x99C1F1, 90))
    ic.fill(ic.poly([c, r, b]), Grad(0x62A0EA, 0x1C71D8, 90))


@icon('uidemo', 0xF06AA8, 0x9B2C8E)
def uidemo(ic):
    ic.raised(ic.rr(15, 19, 70, 62, 7), PAPER)
    ic.fill(ic.rr(23, 29, 30, 13, 6.5), Grad(0x47C98D, 0x20A26A, 100))
    ic.raised(ic.circ(46.5, 35.5, 5.2), 0xFFFFFF, sh=False)
    ic.fill(ic.rr(60, 29, 17, 13, 3.5), 0x4F7CF0)
    ic.fill(ic.rr(23, 52, 54, 4.5, 2.2), 0xC9D2DE)
    ic.fill(ic.rr(23, 52, 34, 4.5, 2.2), 0xE65C9C)
    ic.raised(ic.circ(57, 54, 6), 0xFFFFFF)
    if not ic.small:
        ic.fill(ic.rr(23, 66, 22, 5, 2.5), 0xB9C4D2)
        ic.fill(ic.rr(51, 66, 26, 5, 2.5), 0xB9C4D2)


@icon('builder', 0xF59A3E, 0xC4501A)
def builder(ic):
    ic.push(0, 0, 1, 45)
    # cle plate
    w = sub(add(ic.rr(44.5, 26, 11, 60, 4), ic.circ(50, 24, 14)), ic.poly([(44.5, 4), (55.5, 4), (55.5, 24), (44.5, 24)]))
    ic.raised(w, Grad(0xF4F7FB, 0xB9C3CF, 100))
    ic.pop()
    ic.push(0, 0, 1, -45)
    ic.raised(ic.rr(45.5, 34, 9, 52, 3), Grad(0x9E6A3C, 0x6E4422, 100))
    ic.raised(ic.rr(30, 16, 40, 18, 3.5), Grad(0xE7ECF2, 0x98A4B3, 100))
    ic.pop()


@icon('mixer', 0x56657C, 0x2C3444)
def mixer(ic):
    for x, y, c in ((27, 58, 0x4FD08C), (50, 33, 0xF5B83D), (73, 66, 0xF0596A)):
        ic.fill(ic.rr(x - 2.2, 18, 4.4, 64, 2.2), 0x10141B, .7)
        ic.fill(ic.rr(x - 2.2, y, 4.4, 82 - y, 2.2), c, .9)
        ic.raised(ic.rr(x - 9, y - 6, 18, 12, 3), Grad(0xFFFFFF, 0xCBD3DE, 100))
        ic.fill(ic.rr(x - 6, y - .9, 12, 1.8, 0), c)


@icon('corbeille', 0x8B97A6, 0x4C5766, free=True)
def corbeille(ic):
    """La corbeille en objet (Adwaita) : un seau gris clair cannelé, son couvercle, leurs épaisseurs."""
    body = ic.soften(ic.poly([(24, 32), (76, 32), (70, 86), (30, 86)]), 1.4)
    obj(ic, body, Grad(0xDEDDDA, 0xC0BFBC, 0), 0x77767B, 4)
    for x in (37, 50, 63):
        ic.fill(ic.line([(x, 40), (50 + (x - 50) * .8, 78)], 3.6), 0x9A9996)
    obj(ic, ic.rr(18, 20, 64, 10, 4), Grad(0xF6F5F4, 0xDEDDDA, 90), 0x77767B, 3, sh=.15)
    obj(ic, sub(ic.rr(38, 11, 24, 12, 4), ic.rr(42.5, 15.5, 15, 10, 2)), 0xF6F5F4, 0x77767B, 2, sh=0)


@icon('theme', 0xA176F0, 0x5A36C4)
def theme(ic):
    ic.shadow(add(ic.circ(36, 40, 21), ic.circ(64, 40, 21), ic.circ(50, 63, 21)))
    a, b, c = ic.circ(36, 40, 21), ic.circ(64, 40, 21), ic.circ(50, 63, 21)
    ic.fill(a, Grad(0xFF7A85, 0xE8384F, 100))
    ic.fill(b, Grad(0x6AB3FF, 0x2C6FE8, 100))
    ic.fill(c, Grad(0xFFDC6E, 0xF5A623, 100))
    ic.fill(inter(a, b), Grad(0xC77BEA, 0x9A4FD6, 100))
    ic.fill(inter(a, c), Grad(0xFF9E5A, 0xF2782F, 100))
    ic.fill(inter(b, c), Grad(0x8FE0A4, 0x45C07A, 100))
    ic.fill(inter(inter(a, b), c), 0xFFFFFF)


@icon('clavier', 0x4C5A73, 0x262E3F, free=True)
def clavier(ic):
    """Le clavier en objet : un socle clair, les touches avec leur épaisseur."""
    obj(ic, ic.rr(8, 26, 84, 46, 8), Grad(0xF6F5F4, 0xDEDDDA, 90), 0x9A9996, 6)
    k, kd = 0x5E5C64, 0x3D3846
    if ic.small:
        for r in range(3):
            ic.fill(ic.rr(15, 33 + r * 12, 70, 7, 1.6), k)
        return
    for i in range(7):
        obj(ic, ic.rr(14 + i * 10.4, 32, 8.6, 8, 1.8), k, kd, 1.5, sh=0)
    for i in range(6):
        obj(ic, ic.rr(19 + i * 10.4, 43.5, 8.6, 8, 1.8), k, kd, 1.5, sh=0)
    obj(ic, ic.rr(27, 55, 46, 8, 1.8), k, kd, 1.5, sh=0)


@icon('ecran', 0x35A0F4, 0x1458C4, free=True)
def ecran(ic):
    """L'écran en objet : le cadre, une image, le pied."""
    f = adw_screen(ic, 8, 12, 84, 58, Grad(0x9141AC, 0xF66151, 120))
    ic.fill(inter(f, ic.poly([(8, 64), (32, 44), (46, 55), (64, 38), (92, 64), (92, 70), (8, 70)])), Grad(0x613583, 0x813D9C, 90), .8)
    if not ic.small:
        ic.fill(inter(f, ic.circ(68, 29, 6.5)), 0xF9F06B)
    adw_stand(ic, 74)


def _panel_ic(ic):
    f = screen(ic, 13, 20, 74, 58, None, Grad(0xC8E9FF, 0x8CC7F0, 100), 5.5, 2.6)
    ic.fill(inter(f, ic.rr(14, 60, 72, 20, 0)), 0x1C2533, .92)
    for i, c in enumerate((0x4FB7F5, 0xF5B83D, 0xF0596A, 0x4FD08C)):
        ic.fill(ic.rr(22 + i * 15, 63.5, 11, 9, 2.6), c)
    if not ic.small:
        ic.raised(ic.rr(24, 29, 34, 22, 2.6), PAPER, rim=0)
        ic.fill(ic.rr(24, 29, 34, 5, 1.4), 0x4F7CF0)


@icon('dockconf', 0x31BD8E, 0x0F7E78)
def dockconf(ic):
    _panel_ic(ic)


@icon('panelconf', 0x31BD8E, 0x0F7E78)
def panelconf(ic):
    _panel_ic(ic)


@icon('wifi', 0x3F9CF6, 0x135CC8)
def wifi(ic):
    w = 9
    m = add(ic.arc(50, 72, 47, -135, -45, w), ic.arc(50, 72, 30.5, -135, -45, w), ic.arc(50, 72, 14, -135, -45, w), ic.circ(50, 72, 6.6))
    ic.raised(m, WHITE)


@icon('sound', 0xFF7768, 0xD2263F)
def sound(ic):
    m = ic.soften(ic.poly([(16, 39), (31, 39), (50, 21), (50, 79), (31, 61), (16, 61)]), 1.5)
    m = add(m, ic.arc(50, 50, 16, -48, 48, 6.5), ic.arc(50, 50, 30, -48, 48, 6.5))
    ic.raised(m, WHITE)


@icon('padconf', 0x6A78F4, 0x3A2DBD, free=True)
def padconf(ic):
    """La manette en objet : le corps clair, la croix, deux boutons."""
    m = ic.soften(add(ic.rr(10, 28, 80, 36, 18),
                      ic.poly([(13, 48), (7, 72), (11, 80), (20, 81), (30, 69), (36, 60)]),
                      ic.poly([(87, 48), (93, 72), (89, 80), (80, 81), (70, 69), (64, 60)])), 1.6)
    obj(ic, m, Grad(0xF6F5F4, 0xDEDDDA, 90), 0x9A9996, 5)
    cross_pad(ic, 30, 45, 17, 0x5E5C64)
    obj(ic, ic.circ(63, 50, 5.4), 0x33D17A, 0x26A269, 1.5, sh=0)
    obj(ic, ic.circ(74, 41, 5.4), 0xE01B24, 0xA51D2D, 1.5, sh=0)


@icon('preload', 0xFFB938, 0xE5721A)
def preload(ic):
    # une barrette de memoire et l'eclair : ce qui demarre plus vite
    ic.raised(ic.rr(13, 38, 74, 36, 4), Grad(0x2F8C63, 0x1C6346, 100))
    for i in range(4):
        ic.fill(ic.rr(19 + i * 16, 45, 13, 18, 1.6), Grad(0x2A3342, 0x161C26, 100))
    if not ic.small:
        for i in range(12):
            ic.fill(ic.rr(18 + i * 5.45, 68, 3.4, 6, .6), 0xF7D774)
    ic.raised(bolt(ic, 52, 40, 1.14), Grad(0xFFFFFF, 0xFFE9A8, 100))


@icon('dotnet', 0x8A52E8, 0x4A1FA8)
def dotnet(ic):
    p = ic.ell_pts(50, 50, 37, 37, -90, 270, 6)
    h = ic.soften(ic.poly(p), 1.6)
    ic.raised(sub(h, ic.soften(ic.poly(ic.ell_pts(50, 50, 28, 28, -90, 270, 6)), 1.2)), WHITE)
    ic.raised(add(ic.line([(44, 39), (33, 50), (44, 61)], 6), ic.line([(56, 39), (67, 50), (56, 61)], 6)), Grad(0xFFE08A, 0xF6B73C, 100))


@icon('printconf', 0x3DB0B4, 0x17707E, free=True)
def printconf(ic):
    """L'imprimante en objet : la feuille qui entre, le corps, la feuille imprimée qui sort."""
    obj(ic, ic.rr(28, 10, 44, 30, 3), Grad(0xFFFFFF, 0xF6F5F4, 90), 0xC0BFBC, 2, sh=0)
    obj(ic, ic.rr(10, 32, 80, 38, 9), Grad(0xDEDDDA, 0xC0BFBC, 90), 0x77767B, 6)
    ic.fill(ic.rr(10, 32, 80, 6, 4), 0xF6F5F4, .7)
    ic.fill(ic.rr(19, 43, 10, 5, 2.5), 0x33D17A)
    ic.fill(ic.rr(22, 58, 56, 6, 3), 0x3D3846)
    obj(ic, ic.rr(28, 61, 44, 27, 2.4), Grad(0xFFFFFF, 0xF6F5F4, 90), 0xC0BFBC, 2, sh=.12)
    lines(ic, 35, 68, 30, 2, 7, 3, 0x9A9996)


@icon('webstudio', 0x8A6DF2, 0x4B32C8)
def webstudio(ic):
    # WebStudio (docs/DESIGN-WEBSTUDIO.md) : une page de code, « </> » dessus
    ic.raised(ic.rr(16, 18, 68, 64, 8), Grad(0xFFFFFF, 0xE6EAF2, 100))
    ic.fill(ic.rr(16, 18, 68, 12, 8), 0xD9DEEA)
    if not ic.small:
        for k, c in enumerate((0xFF6B5E, 0xF5B342, 0x3FC07F)):
            ic.fill(ic.circ(24 + 7 * k, 24, 2.2), c)
    w = 5.2 if not ic.small else 6.4
    ink = 0x5B3FD6
    ic.fill(ic.line([(40, 44), (29, 55), (40, 66)], w), ink)
    ic.fill(ic.line([(60, 44), (71, 55), (60, 66)], w), ink)
    ic.fill(ic.line([(54, 40), (46, 70)], w), 0x8A6DF2)


@icon('webd', 0x34C3A1, 0x0E7A6E)
def webd(ic):
    # le serveur web (docs/WEB.md) : deux serveurs empiles et leurs voyants, un globe devant, en bas a droite
    for y in (16, 42):
        ic.raised(ic.rr(14, y, 62, 22, 5), Grad(0xFFFFFF, 0xDDE4EE, 100))
        ic.fill(ic.circ(24, y + 11, 3.4), 0x26B47A)
        if not ic.small:
            for k in range(3):
                ic.fill(ic.rr(36 + 10 * k, y + 8, 6, 6, 1.5), 0xB3BFCE)
    g = ic.circ(67, 69, 19)
    ic.shadow(g, 1.2, 1.2, .25)
    ic.fill(g, Grad(0x5DBBFF, 0x1A62D8, 100))
    w = 1.6 if not ic.small else 2.4
    ic.fill(inter(g, ic.line([(46, 69), (88, 69)], w)), 0xFFFFFF, .9)
    ic.fill(inter(g, ic.line([(67, 48), (67, 90)], w)), 0xFFFFFF, .9)
    ic.fill(inter(g, sub(ic.ell(67, 69, 9, 19), ic.ell(67, 69, 9 - w, 19 - w))), 0xFFFFFF, .9)
    if not ic.small:
        ic.fill(inter(g, ic.line([(49, 60), (85, 60)], w * .8)), 0xFFFFFF, .7)
        ic.fill(inter(g, ic.line([(49, 78), (85, 78)], w * .8)), 0xFFFFFF, .7)


@icon('clipboard', 0x7D8EA8, 0x445269, free=True)
def clipboard(ic):
    """Le presse-papiers en objet : la planchette, la feuille, la pince."""
    obj(ic, ic.rr(18, 16, 64, 72, 7), Grad(0xB5835A, 0x986A44, 90), 0x63452C, 5)
    ic.fill(ic.rr(25, 25, 50, 56, 3), Grad(0xFFFFFF, 0xF6F5F4, 90))
    lines(ic, 33, 40, 34, 4, 9, 3.6, 0xC0BFBC)
    obj(ic, ic.rr(35, 10, 30, 15, 4), Grad(0xDEDDDA, 0xC0BFBC, 90), 0x77767B, 3, sh=.15)
    ic.fill(ic.rr(44, 13.5, 12, 4, 2), 0x77767B)


# --- accessoires --------------------------------------------------------------------------------------------------
@icon('calculator', 0x566072, 0x282E3A, free=True)
def calculator(ic):
    """La calculatrice en objet (Adwaita) : un corps gris foncé, l'écran clair, les touches avec leur épaisseur."""
    obj(ic, ic.rr(20, 8, 60, 78, 9), Grad(0x5E5C64, 0x4A4850, 90), 0x2E2C33, 6)
    ic.fill(ic.rr(26, 15, 48, 17, 3), Grad(0xDFF5E6, 0xC4E8CF, 90))
    if not ic.small:
        ic.fill(ic.rr(52, 20.5, 17, 6, 1.4), 0x2E7D4A)
    for r in range(3):
        for c in range(3):
            k, kd = (0xFF8A3D, 0xC25B12) if c == 2 else (0xDEDDDA, 0x9A9996)
            obj(ic, ic.rr(26 + c * 16.4, 38 + r * 14.4, 13.4, 10.2, 2.4), k, kd, 1.8, sh=0)


@icon('clock', 0xFFA94E, 0xE0561E, free=True)
def clock(ic):
    """L'horloge en objet (Adwaita) : un boîtier rond orangé, son épaisseur, le cadran blanc."""
    obj(ic, ic.circ(50, 47, 40), Grad(0xFFA348, 0xF57C20, 90), 0xB4520C, 6)
    ic.fill(ic.circ(50, 47, 32), Grad(0xFFFFFF, 0xEEEDEC, 90))
    if not ic.small:
        for i in range(12):
            a = math.radians(i * 30)
            q = 5 if i % 3 == 0 else 2.6
            ic.fill(ic.line([(50 + 27 * math.sin(a), 47 - 27 * math.cos(a)), (50 + (27 - q) * math.sin(a), 47 - (27 - q) * math.cos(a))], 2.2), 0x3D3846)
    ic.fill(ic.line([(50, 47), (37, 39)], 5.2), 0x3D3846)
    ic.fill(ic.line([(50, 47), (61, 25)], 3.8), 0x3D3846)
    ic.fill(ic.circ(50, 47, 3.8), 0xE01B24)


@icon('jamendo', 0x2BD4B0, 0x157A8E)
def jamendo(ic):
    # deux croches sur une onde : la musique libre
    if not ic.small:
        ic.fill(ic.arc(50, 88, 46, 210, 330, 3.2), 0xFFFFFF, .35)
        ic.fill(ic.arc(50, 88, 36, 220, 320, 3.2), 0xFFFFFF, .25)
    beam = ic.poly([(38, 28), (72, 20), (72, 29), (38, 37)])
    stems = ic.many([ic.rr_pts(35, 30, 5, 38, 1.5), ic.rr_pts(69, 22, 5, 38, 1.5)])
    heads = ic.many([ic.ell_pts(30, 69, 10, 8), ic.ell_pts(64, 61, 10, 8)])
    for m in (beam, stems, heads):
        ic.shadow(m, 1.2, 1.4, .25)
    ic.fill(beam, 0xFFFFFF)
    ic.fill(stems, 0xFFFFFF)
    ic.fill(heads, Grad(0xFFFFFF, 0xE4F6F2, 100))


@icon('korinedk', 0x4C8DF0, 0x2A3FA8)
def korinedk(ic):
    # une tête d'âne, de face : le réseau eDonkey (un dessin à nous, pas le logo d'eMule)
    def ear(sx):
        x = lambda v: 50 + sx * v
        return [(x(7), 42), (x(12), 22), (x(21), 9), (x(28), 8), (x(29), 17), (x(25), 32), (x(18), 46)]
    def inner(sx):
        x = lambda v: 50 + sx * v
        return [(x(13), 38), (x(17), 24), (x(23), 15), (x(25), 19), (x(22), 32), (x(17), 42)]
    grey = Grad(0xF4F6FA, 0xC3CCDC, 90)
    ears = ic.many([ear(-1), ear(1)])
    head = ic.many([ic.ell_pts(50, 50, 21, 19), [(30, 52), (70, 52), (65, 80), (35, 80)], ic.ell_pts(50, 77, 17, 14)])
    ic.shadow(ears, 1.4, 1.8, .28)
    ic.fill(ears, grey)
    ic.fill(ic.many([inner(-1), inner(1)]), 0xF0A9B4)
    ic.shadow(head, 1.4, 1.8, .28)
    ic.fill(head, grey)
    ic.fill(ic.ell(50, 77, 17, 13.5), 0xFFFFFF)
    ic.fill(ic.poly([(41, 33), (46, 22), (50, 29), (55, 20), (59, 33), (50, 41)]), 0x3A4666)
    ic.fill(ic.many([ic.ell_pts(40, 53, 3.6, 4.6), ic.ell_pts(60, 53, 3.6, 4.6)]), 0x26304E)
    ic.fill(ic.many([ic.ell_pts(43, 74, 2.4, 3), ic.ell_pts(57, 74, 2.4, 3)]), 0x7C88A4)
    if not ic.small:
        ic.fill(ic.many([ic.ell_pts(41.2, 51.4, 1.2, 1.2), ic.ell_pts(61.2, 51.4, 1.2, 1.2)]), 0xFFFFFF)
        ic.fill(ic.arc(50, 77, 8, 35, 145, 1.8), 0x7C88A4)


@icon('spotify', 0x2B3236, 0x121618)
def spotify(ic):
    # des barres d'égaliseur vertes : la musique en flux (pas le logo de la marque)
    for i, h in enumerate((26, 44, 58, 38, 50, 30)):
        x = 22 + i * 10
        bar = ic.rr(x, 74 - h, 7, h, 3.5)
        ic.shadow(bar, 1, 1.4, .3)
        ic.fill(bar, Grad(0x5BEA92, 0x1DA557, 100))


@icon('netflix', 0xE5414A, 0x8E1219)
def netflix(ic):
    # un écran et le bouton lecture : les films et les séries en flux (pas le logo de la marque)
    video_screen(ic)
    ic.fill(ic.poly([(44, 35), (44, 55), (60, 45)]), 0xF0444C)


def video_screen(ic):
    # l'écran des apps de vidéo (Netflix, Disney+, TF1+, Prime Video) : un téléviseur sombre, son pied
    scr = ic.rr(16, 22, 68, 46, 7)
    ic.shadow(scr, 1.2, 1.6, .3)
    ic.fill(scr, Grad(0xFFFFFF, 0xE6E9EE, 100))
    ic.fill(ic.rr(21, 27, 58, 36, 4), Grad(0x2A2F36, 0x14171B, 100))
    if not ic.small:
        ic.fill(ic.rr(38, 72, 24, 5, 2.5), 0xFFFFFF, .85)


@icon('disneyplus', 0x3C7BE0, 0x0E2A6B)
def disneyplus(ic):
    # un écran, une étoile et un arc : la magie des dessins animés (pas le logo de la marque)
    video_screen(ic)
    if not ic.small:
        ic.fill(ic.arc(50, 62, 22, 220, 320, 2.2), 0x8FD0FF)
    pts = []
    for i in range(10):
        r = 10 if i % 2 == 0 else 4.2
        a = math.radians(i * 36)
        pts.append((50 + r * math.sin(a), 44 - r * math.cos(a)))
    ic.fill(ic.poly(pts), 0xFFFFFF)


@icon('tf1plus', 0x3A8DFF, 0x123C9C)
def tf1plus(ic):
    # un écran, son antenne et un plus : la télévision en direct et en replay (pas le logo de la marque)
    if not ic.small:
        ic.fill(ic.line([(50, 22), (38, 10)], 2.4), 0xFFFFFF)
        ic.fill(ic.line([(50, 22), (62, 10)], 2.4), 0xFFFFFF)
    video_screen(ic)
    ic.fill(ic.rr(46, 33, 8, 24, 2), 0xFFD23F)
    ic.fill(ic.rr(38, 41, 24, 8, 2), 0xFFD23F)


@icon('primevideo', 0x2FB4F0, 0x0B5C8E)
def primevideo(ic):
    # un écran, un disque et le bouton lecture : la vidéo à la demande (pas le logo de la marque)
    video_screen(ic)
    ic.fill(ic.circ(50, 45, 12), 0x29A8E8)
    ic.fill(ic.poly([(46, 38), (46, 52), (57, 45)]), 0xFFFFFF)


@icon('weather', 0x63C0F7, 0x2A7BD8, free=True)
def weather(ic):
    """Le soleil derrière un nuage, en objets (pas de plaque)."""
    if not ic.small:
        for i in range(8):
            a = math.radians(i * 45 + 22.5)
            ic.fill(ic.line([(62 + 24 * math.sin(a), 34 - 24 * math.cos(a)), (62 + 31 * math.sin(a), 34 - 31 * math.cos(a))], 3.8), 0xF6D32D)
    obj(ic, ic.circ(62, 34, 19), Grad(0xF8E45C, 0xF6D32D, 90), 0xE5A50A, 3, sh=.12)
    cl = ic.many([ic.ell_pts(31, 66, 16, 16), ic.ell_pts(52, 56, 21, 21), ic.ell_pts(72, 67, 15, 15),
                  ic.rr_pts(15, 64, 72, 18, 9)])
    obj(ic, cl, Grad(0xFFFFFF, 0xF6F5F4, 90), 0x9A9996, 5)


@icon('editor', 0x8A6DF2, 0x4C2FC0, free=True)
def editor(ic):
    """L'éditeur de texte : une feuille en objet, un crayon posé dessus."""
    adw_doc(ic, 16, 8, 60, 80)
    lines(ic, 26, 30, 38, 5, 10, 3.6, 0xC0BFBC)
    ic.push(0, 0, 1, 40, (66, 62))
    pen = ic.rr(60, 24, 13, 50, 2)
    ic.shadow(pen, dy=1.0, blur=.8, op=.25, dx=0)
    ic.fill(ic.rr(60, 34, 13, 40, 0), Grad(0xF6D32D, 0xF5C211, 0))
    ic.fill(ic.rr(66.5, 34, 6.5, 40, 0), 0xE5A50A)
    ic.fill(ic.rr(60, 24, 13, 8, 3), 0xF66151)
    ic.fill(ic.rr(60, 30, 13, 4.5, 0), 0xC0BFBC)
    ic.fill(ic.poly([(60, 74), (73, 74), (66.5, 88)]), 0xF9DDB8)
    ic.fill(ic.poly([(64.2, 82.5), (68.8, 82.5), (66.5, 88)]), 0x3D3846)
    ic.pop()


@icon('viewer', 0x2EC5C2, 0x0D7F9C)
def viewer(ic):
    # un oeil : voir
    eye = ic.poly([(13 + i * 74 / 60, 50 - 27 * math.sin(i / 60 * math.pi) ** 1.05) for i in range(61)] +
                  [(87 - i * 74 / 60, 50 + 27 * math.sin(i / 60 * math.pi) ** 1.05) for i in range(61)])
    ic.raised(eye, WHITE)
    ic.fill(ic.circ(50, 50, 19), Rad(0x4FD7F0, 0x0D6FA0, .5, .6, .62))
    ic.fill(ic.circ(50, 50, 9.5), 0x10202E)
    ic.fill(ic.circ(45, 44, 4.5), 0xFFFFFF)


@icon('imageview', 0x86E0B4, 0x1F9C7A, free=True)
def imageview(ic):
    """Un tableau en objet (un paysage dans son cadre) et une loupe devant."""
    obj(ic, ic.rr(8, 12, 76, 62, 5), Grad(0xFFFFFF, 0xF6F5F4, 90), 0xC0BFBC, 4)
    f = ic.rr(14, 18, 64, 50, 2)
    ic.fill(f, Grad(0x62A0EA, 0x99C1F1, 90))
    ic.fill(ic.circ(62, 30, 6), 0xF8E45C)
    ic.fill(inter(f, ic.poly([(14, 60), (30, 40), (42, 53), (51, 45), (78, 64), (78, 68), (14, 68)])), Grad(0x33D17A, 0x26A269, 90))
    ic.fill(ic.line([(76, 76), (88, 88)], 8.5), 0x3D3846)
    ic.fill(ic.circ(67, 67, 13), 0xFFFFFF, .45)
    obj(ic, ic.ring(67, 67, 13, 4.6), 0x5E5C64, 0x241F31, 1.5, sh=.15)


@icon('screenshot', 0x5BC8F5, 0x1E6FD0)
def screenshot(ic):
    # un ecran, ses fenetres, une zone choisie et ses coins : un outil de capture
    f = screen(ic, 13, 17, 74, 52)
    ic.fill(inter(f, ic.rr(20, 24, 32, 22, 2)), 0x3A475C)
    ic.fill(inter(f, ic.rr(42, 36, 38, 26, 2)), 0x4B5D79)
    stand(ic, 69)
    x0, y0, x1, y1 = 29, 29, 71, 57
    ic.fill(ic.rr(x0, y0, x1 - x0, y1 - y0, 0), 0x9CC8FF, .38)
    if not ic.small:
        for i in range(6):
            a = x0 + 6 + i * 6
            ic.fill(ic.rr(a, y0 - .6, 3, 1.2), 0xFFFFFF, .9)
            ic.fill(ic.rr(a, y1 - .6, 3, 1.2), 0xFFFFFF, .9)
        for i in range(3):
            b = y0 + 6 + i * 6.5
            ic.fill(ic.rr(x0 - .6, b, 1.2, 3), 0xFFFFFF, .9)
            ic.fill(ic.rr(x1 - .6, b, 1.2, 3), 0xFFFFFF, .9)
    k = 8.5
    for cx, cy, dx, dy in ((x0, y0, 1, 1), (x1, y0, -1, 1), (x0, y1, 1, -1), (x1, y1, -1, -1)):
        ic.fill(ic.line([(cx + dx * k, cy), (cx, cy), (cx, cy + dy * k)], 3.6), 0xFFFFFF)


@icon('archiver', 0xD9A441, 0x94601C, free=True)
def archiver(ic):
    """Un carton fermé par une fermeture éclair, en objet."""
    obj(ic, ic.rr(12, 14, 76, 70, 7), Grad(0xDEB48A, 0xCDAB8F, 90), 0x865E3C, 6)
    ic.fill(ic.rr(12, 14, 76, 6, 3), 0xE9C9A6)
    ic.fill(ic.rr(44, 14, 12, 70, 0), 0x63452C, .95)
    n = 7 if not ic.small else 4
    for i in range(n):
        y = 18 + i * 46 / (n - 1 or 1)
        ic.fill(ic.rr(46.6 if i % 2 == 0 else 50, y, 3.4 * (1.0 if not ic.small else 1.3), 4, .6), 0xF8E45C)
    obj(ic, ic.rr(44.4, 62, 11.2, 17, 3), Grad(0xF6F5F4, 0xDEDDDA, 90), 0x9A9996, 2, sh=0)
    ic.fill(ic.rr(48, 67, 4, 8, 2), 0x77767B)


# --- bureautique --------------------------------------------------------------------------------------------------
# Une famille (23/12/2026, sur le modele de Manuscrit) : une tuile franche par app, une forme blanche simple, un seul
# accent chaud (GOLD ou EMBER). Rien de plus fin que 5 % en petit.
GOLD = Grad(0xFFD166, 0xFF9F43, 90)
EMBER = Grad(0xFF9A5A, 0xFF5A4A, 90)


def sheet_of(ic, x, y, w, h, tint, r=7):
    """La feuille blanche de la famille ; rend son masque."""
    m = ic.rr(x, y, w, h, r)
    ic.raised(m, Grad(0xFFFFFF, tint, 100))
    return m


def bars(ic, rows, color, w=5.0):
    """Des lignes de texte : (x0, x1, y)."""
    w = w if not ic.small else w * 1.45
    for x0, x1, y in rows:
        ic.fill(ic.rr(x0, y - w / 2, x1 - x0, w, w / 2), color)


@icon('letters', 0x3D8BFF, 0x1540B0)
def letters(ic):
    """Le traitement de texte : une page, son titre, ses lignes, le curseur."""
    sheet_of(ic, 22, 13, 56, 67, 0xDCE8FF)
    if ic.small:
        bars(ic, ((32, 56, 27), (32, 68, 43), (32, 50, 59)), 0x8DB4F5)
        ic.fill(ic.rr(56, 50, 7, 19, 3), EMBER)
        return
    bars(ic, ((32, 54, 26),), 0x2F6FE0, 7)
    bars(ic, ((32, 68, 40), (32, 68, 51), (32, 50, 62)), 0xA9C6F7)
    ic.fill(ic.rr(55, 54.5, 4.6, 16, 2.3), EMBER)


@icon('sheet', 0x2CC67A, 0x0B6B42)
def sheet(ic):
    """Le tableur : des cellules, l'une d'elles choisie, avec sa poignee."""
    m = sheet_of(ic, 14, 16, 72, 63, 0xD9F5E5)
    n = 3
    ic.fill(inter(m, ic.rr(14, 16, 72, 15, 0)), 0x9FE3C0)
    g = 2.2 if not ic.small else 4
    for x in (38, 62):
        ic.fill(inter(m, ic.rr(x - g / 2, 16, g, 63)), 0x3FB57C, .55)
    for y in (31, 47, 63):
        ic.fill(inter(m, ic.rr(14, y - g / 2, 72, g)), 0x3FB57C, .55)
    ic.raised(ic.rr(37, 45.5, 26, 19, 4), GOLD, rim=.3)


@icon('slides', 0xFF9A3D, 0xC2410C)
def slides(ic):
    """Les presentations : la diapositive en cours, la suivante derriere, un graphique qui monte."""
    ic.fill(ic.soften(ic.rr(24, 14, 60, 48, 7), .4), 0xFFFFFF, .5)
    sheet_of(ic, 13, 23, 66, 52, 0xFFE8D6)
    w = 10 if not ic.small else 12
    for x, h, c in ((23, 14, 0xFFC08A), (40, 23, 0xFF9A4D), (57, 34, None)):
        ic.fill(ic.rr(x, 66 - h, w, h, 3), c if c else Grad(0xF4511E, 0xC2300C, 90))


@icon('calendar', 0xFF6B5E, 0xB81F3C)
def calendar(ic):
    """Le calendrier : un mois, ses anneaux, le jour choisi."""
    m = sheet_of(ic, 16, 19, 68, 61, 0xFFE3E0, 8)
    ic.fill(inter(m, ic.rr(16, 19, 68, 15, 0)), 0xFFB9B2)
    for x in (33, 67):
        ic.raised(ic.rr(x - 3.5, 11, 7, 15, 3.5), 0xFFFFFF, rim=.3)
    if ic.small:
        for x, y in ((25, 42), (43, 42), (61, 42), (25, 59)):
            ic.fill(ic.rr(x, y, 13, 11, 3), 0xF0A7A2)
        ic.fill(ic.rr(43, 57, 32, 16, 4), GOLD)
        return
    for r in range(3):
        for c in range(4):
            if r == 2 and c > 1:
                continue
            ic.fill(ic.rr(24 + c * 13.8, 41 + r * 12, 10, 8, 2.6), 0xF3B4AF)
    ic.raised(ic.rr(50, 51, 14, 13, 4), GOLD, rim=.3)


@icon('notes', 0xFFCB3D, 0xC77700)
def notes(ic):
    """Le bloc-notes : une feuille au coin decolle."""
    m = sub(ic.rr(20, 15, 60, 65, 7), ic.poly([(60, 81), (81, 60), (81, 81)]))
    ic.raised(m, Grad(0xFFFFFF, 0xFFF1C4, 100))
    ic.raised(ic.soften(ic.poly([(60, 80), (60, 65), (65, 60), (80, 60)]), .8), EMBER, rim=.3)
    bars(ic, ((31, 69, 31), (31, 69, 44), (31, 50, 57)) if not ic.small else ((31, 69, 32), (31, 52, 50)), 0xE0A62B)


@icon('folio', 0xA465FF, 0x4C1D95)
def folio(ic):
    """Le carnet : sa couverture, ses onglets de section, le ruban qui garde la page."""
    for y, c in ((24, 0xFFD166), (40, 0xFF8A5B), (56, 0x7FE0D0)):
        ic.fill(ic.rr(70, y, 15, 12, 3.5), c)
    ic.raised(ic.rr(20, 12, 57, 70, 8), Grad(0xFFFFFF, 0xEBDDFF, 100))
    ic.fill(inter(ic.rr(20, 12, 57, 70, 8), ic.rr(20, 12, 13, 70, 0)), 0xC9A6FF)
    x = 47 if not ic.small else 44
    w = 13 if not ic.small else 18
    ic.fill(ic.poly([(x, 12), (x + w, 12), (x + w, 44), (x + w / 2, 36), (x, 44)]), Grad(0x9B5CFF, 0x6D28D9, 90))


@icon('cardfile', 0xE0954F, 0x7A3E12)
def cardfile(ic):
    """Le fichier de fiches : trois fiches a onglet, l'une derriere l'autre."""
    for i, c in enumerate((0xFFC98F, 0xFFE4C4, 0xFFFFFF)):
        y = 14 + i * 14
        m = add(ic.rr(14, y + 9, 72, 80 - y - 9, 6), ic.rr(14 + i * 23, y, 26, 18, 5))
        ic.raised(ic.soften(m, .6), Grad(c, dark(c, .06), 100), rim=.3)
    if ic.small:
        ic.fill(ic.rr(26, 60, 34, 8, 4), 0xE0954F)
        return
    ic.fill(ic.circ(29, 65, 6.5), EMBER)
    bars(ic, ((42, 74, 61), (42, 62, 70)), 0xE3B083)


@icon('budget', 0x8CCB2A, 0x3B6E0B)
def budget(ic):
    """Le budget : le portefeuille et sa piece d'or."""
    ic.raised(ic.rr(24, 17, 46, 34, 5), Grad(0xE6F6C4, 0xC5E58A, 100), rim=.3)
    ic.raised(ic.rr(14, 28, 70, 51, 9), Grad(0xFFFFFF, 0xEAF6D2, 100))
    ic.fill(ic.rr(56, 42, 30, 23, 8), 0x6FAE1C)
    ic.raised(ic.circ(68, 53.5, 7.5 if not ic.small else 9), GOLD, rim=.3)


@icon('base', 0xE2489B, 0x7A1452)
def base(ic):
    """Les bases de donnees : un cylindre en trois etages, celui du haut en or."""
    ic.push(0, 1, .88, 0)
    for y, p, t in ((58, Grad(0xFFFFFF, 0xF7CFE4, 100), 0xFFFFFF), (39, Grad(0xFFFFFF, 0xF7CFE4, 100), 0xFFFFFF),
                    (20, GOLD, 0xFFE7A8)):
        ic.raised(add(ic.rr(20, y, 60, 13, 0), ic.ell(50, y, 30, 9), ic.ell(50, y + 13, 30, 9)), p, rim=.2)
        if y == 20:
            ic.fill(ic.ell(50, y, 30, 9), t)
    ic.pop()


@icon('diagram', 0x2BC4EC, 0x0A5C8F)
def diagram(ic):
    """Les diagrammes : deux formes et une decision, reliees."""
    w = 5 if not ic.small else 7.5
    ic.push(0, .5, .93, 0)
    ic.fill(ic.line([(50, 32), (50, 46), (28, 46), (28, 60)], w), 0xE3F8FF)
    ic.fill(ic.line([(50, 32), (50, 46), (72, 46), (72, 60)], w), 0xE3F8FF)
    ic.raised(ic.soften(ic.poly([(50, 9), (70, 26), (50, 43), (30, 26)]), 1.6), GOLD, rim=.3)
    ic.raised(ic.rr(13, 57, 30, 22, 6), WHITE)
    ic.raised(ic.rr(57, 57, 30, 22, 11), WHITE)
    ic.pop()


@icon('cortex', 0x3B4C86, 0x121A3A)
def cortex(ic):
    """Le second cerveau : des notes reliees autour d'une idee (aussi l'icone de Cortex.exe, tools/cortex/icon.py)."""
    pts = ((22, 27), (76, 23), (18, 66), (56, 80), (84, 59))
    w = 4.4 if not ic.small else 7
    ic.push(-.5, -3, .9, 0)
    for a in pts:
        ic.fill(ic.line([(50, 48), a], w), 0x9DB4FF, .85)
    if not ic.small:
        ic.fill(ic.line([pts[0], pts[2], pts[3], pts[4], pts[1]], 2.6), 0x9DB4FF, .4)
    for x, y in pts:
        ic.raised(ic.circ(x, y, 7.5 if not ic.small else 10), Grad(0xFFFFFF, 0xD3DDFF, 100), rim=.3)
    ic.raised(ic.circ(50, 48, 15 if not ic.small else 17), GOLD, rim=.3)
    ic.pop()


@icon('pdf', 0x5B6B82, 0x1E293B)
def pdf(ic):
    """La visionneuse PDF : une page, son image rouge."""
    m = sub(ic.rr(22, 13, 56, 67, 7), ic.poly([(62, 11), (80, 11), (80, 29)]))
    ic.raised(m, Grad(0xFFFFFF, 0xE2E8F0, 100))
    ic.fill(ic.poly([(62, 13), (78, 29), (66, 29), (62, 25)]), 0xB4C0D0)
    f = ic.rr(30, 35, 40, 27, 5) if not ic.small else ic.rr(28, 33, 44, 34, 5)
    ic.fill(f, Grad(0xFF6A5F, 0xD91E36, 90))
    ic.fill(inter(f, ic.poly([(26, 66), (42, 45), (53, 58), (60, 50), (76, 68)])), 0xFFFFFF, .88)
    ic.fill(ic.circ(61, 42, 3.6), 0xFFD166)
    if not ic.small:
        bars(ic, ((30, 58, 70),), 0xB4C0D0)
        bars(ic, ((30, 50, 25),), 0xB4C0D0)


@icon('arabesque', 0x8A5BE8, 0x2A3FA8)
def arabesque(ic):
    # la spirale du chemin, des points de couleur dessus, et la note qui en sort
    pts = [(46 + (4 + t * 2.1) * math.cos(t * .62), 46 + (4 + t * 2.1) * math.sin(t * .62)) for t in range(0, 15)]
    ic.fill(ic.line(pts, 3.4 if not ic.small else 5), 0xE8E2FF, .9)
    for i, c in enumerate((0xFFC73D, 0x5CE0C6, 0xFF7FA8)):
        x, y = pts[4 + i * 4]
        ic.fill(ic.circ(x, y, 5.2 if not ic.small else 7), c)
    ic.raised(ic.ell(64, 74, 9.5, 7.5), 0xFFFFFF, rim=.3)
    ic.fill(ic.rr(70.5, 40, 3.8, 34, 1.4), 0xFFFFFF)
    ic.fill(ic.poly([(74, 40), (86, 46), (86, 53), (74, 48)]), 0xFFFFFF)


@icon('musicmachine', 0x15494B, 0x0A2224)
def musicmachine(ic):
    """MusicMachine : trois voix qui avancent, chacune un point et sa trace."""
    w = 4.4 if not ic.small else 7
    for c, pts in ((0xFFD166, [(12, 38), (30, 38), (38, 24), (62, 24)]), (0xFF7A59, [(12, 58), (24, 58), (32, 46), (46, 46), (54, 54), (72, 54)]),
                   (0x7FD8FF, [(12, 78), (34, 78), (42, 72), (56, 72)])):
        ic.fill(ic.line(pts, w), c, .75)
        x, y = pts[-1]
        ic.fill(ic.circ(x, y, 12), c, .25)
        ic.fill(ic.circ(x, y, 7.4), c)
        ic.fill(ic.circ(x, y, 3), 0xFFFFFF, .9)


@icon('manuscript', 0x14B8A6, 0x0B4F6C)
def manuscript(ic):
    """Manuscrit : un livre ouvert, dont la reliure est une plume d'or."""
    def bez(a, b, c, d, n=24):
        return [tuple((1 - t) ** 3 * p + 3 * (1 - t) ** 2 * t * q + 3 * (1 - t) * t * t * r + t ** 3 * e
                      for p, q, r, e in zip(a, b, c, d)) for t in [i / n for i in range(n + 1)]]

    def mirror(p):
        return [(100 - x, y) for x, y in p][::-1]

    def nib(g):  # (g : le jour laisse entre la plume et les pages)
        h = bez((50, 85 + g * 1.8), (46 - g, 73), (34 - g, 64), (34 - g, 50)) + bez((34 - g, 50), (34 - g, 39), (41 - g, 31), (42 - g, 17 - g))
        return ic.poly(h + mirror(h))
    sm = ic.small
    ic.push(0, -2.5, .95, 0)
    page = bez((50, 37), (42, 27), (29, 24), (13, 24)) + bez((13, 70), (28, 70), (41, 74), (50, 82))
    gap = nib(3.2 if not sm else 5)
    ic.raised(sub(ic.soften(ic.poly(page), 2), gap), Grad(0xFFFFFF, 0xDDF5F1, 100))
    ic.raised(sub(ic.soften(ic.poly(mirror(page)), 2), gap), Grad(0xFFFFFF, 0xC4E8E6, 100))
    ic.raised(ic.soften(nib(0), 1.2), Grad(0xFFD166, 0xFF9F43, 90))
    w = 3 if not sm else 5
    ic.fill(ic.rr(50 - w / 2, 50, w, 29, w / 2), 0x0B4F6C)
    ic.fill(ic.circ(50, 49, 5 if not sm else 7), 0x0B4F6C)
    ic.pop()


@icon('photos', 0xFBC6E0, 0xA585EA, free=True)
def photos(ic):
    """Deux tirages en objets, l'un penché derrière l'autre."""
    ic.push(0, 0, 1, -10, (46, 50))
    obj(ic, ic.rr(14, 14, 58, 66, 3), Grad(0xDC8ADD, 0xC061CB, 90), 0x813D9C, 3)
    ic.pop()
    ic.push(0, 0, 1, 7, (54, 52))
    obj(ic, ic.rr(24, 14, 62, 74, 3), Grad(0xFFFFFF, 0xF6F5F4, 90), 0xC0BFBC, 4)
    f = ic.rr(30, 20, 50, 50, 1)
    ic.fill(f, Grad(0x62A0EA, 0x99C1F1, 90))
    ic.fill(ic.circ(68, 33, 6.5), 0xF8E45C)
    ic.fill(inter(f, ic.poly([(30, 62), (46, 43), (56, 55), (64, 47), (80, 62), (80, 70), (30, 70)])), Grad(0x33D17A, 0x26A269, 90))
    ic.pop()


# --- internet -----------------------------------------------------------------------------------------------------
@icon('jet', 0x39B8FF, 0x0E58D2)
def jet(ic):
    # un avion a reaction vu de dessus, cap haut-droite, sa trainee en arc
    tr = ic.arc(70, 88, 62, 188, 232, 8, 'butt')
    ic.fill(tr, 0xFFFFFF, .35)
    ic.push(4, -2, .96, 45)
    b = [(50, 10), (54.5, 20), (55.6, 38), (86, 60), (86, 67), (55.6, 57), (54.6, 74), (65, 83), (65, 88), (50, 84),
         (35, 88), (35, 83), (45.4, 74), (44.4, 57), (14, 67), (14, 60), (44.4, 38), (45.5, 20)]
    ic.raised(ic.soften(ic.poly(b), .7), Grad(0xFFFFFF, 0xD5DEEA, 90))
    ic.fill(ic.ell(50, 22, 3.2, 6.5), 0x2F6FD6)
    ic.pop()


@icon('mail', 0x4FB5F7, 0x1B64DC, free=True)
def mail(ic):
    """L'enveloppe en objet : le dos, le rabat, les plis."""
    m = ic.rr(8, 20, 84, 60, 8)
    obj(ic, m, Grad(0xFFFFFF, 0xF6F5F4, 90), 0x9A9996, 5)
    ic.fill(inter(m, ic.poly([(8, 80), (50, 46), (92, 80)])), Grad(0xF6F5F4, 0xDEDDDA, 90))
    fl = inter(m, ic.soften(ic.poly([(5, 18), (95, 18), (55, 56), (45, 56)]), 1))
    ic.shadow(fl, 1.0, 1.0, .18, dx=0)
    ic.fill(fl, Grad(0x99C1F1, 0x62A0EA, 90))


def bubble(ic, x, y, w, h, tailx, right=False):
    m = ic.rr(x, y, w, h, h * .34)
    if right:
        t = ic.poly([(tailx, y + h - 7), (tailx + 15, y + h - 7), (tailx + 16, y + h + 13)])
    else:
        t = ic.poly([(tailx, y + h - 7), (tailx + 16, y + h - 7), (tailx - 1, y + h + 13)])
    return ic.soften(add(m, t), .9)


@icon('irc', 0x34CFA6, 0x0B7E88)
def irc(ic):
    ic.raised(bubble(ic, 14, 18, 72, 54, 26), WHITE)
    c = Grad(0x1FA98F, 0x0F7E7A, 100)
    h = add(ic.line([(43, 28), (38, 62)], 5.6, 'butt'), ic.line([(62, 28), (57, 62)], 5.6, 'butt'),
            ic.line([(31, 38.5), (70, 38.5)], 5.6, 'butt'), ic.line([(29, 51.5), (68, 51.5)], 5.6, 'butt'))
    ic.fill(h, c)


@icon('telegram', 0x6C7DF8, 0x2A9BE0)
def telegram(ic):
    ic.raised(bubble(ic, 14, 18, 72, 54, 26), Grad(0x28306A, 0x1B2150, 100), rim=.25)
    ic.push(-1, -5, .78)
    p = [(84, 22), (18, 50), (40, 58), (46, 80), (58, 64), (74, 76)]
    ic.fill(ic.poly(p), Grad(0xFFFFFF, 0xD5E5FF, 110))
    ic.fill(ic.poly([(84, 22), (40, 58), (46, 80), (47, 62)]), 0xA9C6F7)
    ic.pop()


@icon('pocketqi', 0x5AA8F0, 0x2348B8)
def pocketqi(ic):
    # la bulle de l'assistante, et les deux yeux de Pocket (src/apps/pocketqi/core/pocket_visage.c) sur son ecran noir
    ic.raised(bubble(ic, 14, 20, 72, 52, 26), Grad(0x101722, 0x05080C, 100), rim=.25)
    for x in (37, 63):
        ic.fill(ic.rr(x - 7, 33, 14, 26, 6.5), Grad(0x7FE6FF, 0x38D6F5, 100))


@icon('courier', 0xFF9245, 0xD63C20)
def courier(ic):
    # requete et reponse : deux fleches qui se croisent, entre accolades
    def arrow(y, d, c):
        x0, x1 = (24, 72) if d > 0 else (76, 28)
        ic.raised(add(ic.line([(x0, y), (x1, y)], 8), ic.line([(x1 - d * 13, y - 12), (x1 + d * 3, y), (x1 - d * 13, y + 12)], 8)), c)
    arrow(35, 1, WHITE)
    arrow(65, -1, Grad(0xFFE9B0, 0xFFD06A, 100))


# --- creation -----------------------------------------------------------------------------------------------------
@icon('paint', 0xFF8FA8, 0xD9416E, free=True)
def paint(ic):
    """La palette de peintre en objet : le bois, le trou du pouce, les couleurs en relief."""
    pal = sub(ic.ell(48, 50, 41, 35), ic.ell(72, 66, 9, 8))
    obj(ic, ic.soften(pal, .7), Grad(0xDEB48A, 0xCDAB8F, 90), 0x865E3C, 5)
    for x, y, c, cd in ((26, 42, 0xE01B24, 0xA51D2D), (40, 29, 0xF6D32D, 0xE5A50A), (58, 28, 0x33D17A, 0x26A269),
                        (74, 39, 0x3584E4, 0x1A5FB4), (28, 61, 0x9141AC, 0x613583)):
        obj(ic, ic.circ(x, y, 7), c, cd, 2, sh=0)


@icon('iconedit', 0xEA5FBC, 0x8C2AB8)
def iconedit(ic):
    ic.raised(ic.rr(16, 16, 68, 68, 6), PAPER)
    pat = ['..XXXX..', '.XOOOOX.', 'XOOOOOOX', 'XOKOOKOX', 'XOOOOOOX', 'XOKKKKOX', '.XOOOOX.', '..XXXX..']
    col = {'X': 0x2A3342, 'O': 0xFFC73D, 'K': 0x2A3342}
    s = 7
    for y, row in enumerate(pat):
        for x, v in enumerate(row):
            if v != '.':
                ic.fill(ic.rr(22 + x * s, 22 + y * s, s, s, 0), col[v])
    if not ic.small:
        for i in range(9):
            ic.fill(ic.rr(22 + i * s - .2, 22, .4, 56), 0x000000, .1)
            ic.fill(ic.rr(22, 22 + i * s - .2, 56, .4), 0x000000, .1)


def _mandel(n=480):
    """L'ensemble de Mandelbrot lui-meme, en bandes de fuite lissees."""
    x = np.linspace(-2.05, .62, n)
    y = np.linspace(-1.335, 1.335, n)
    c = x[None, :] + 1j * y[:, None]
    z = np.zeros_like(c)
    v = np.zeros(c.shape, dtype=np.float32)
    alive = np.ones(c.shape, dtype=bool)
    for i in range(160):
        z[alive] = z[alive] ** 2 + c[alive]
        out = alive & (np.abs(z) > 8)
        v[out] = i + 1 - np.log2(np.log2(np.abs(z[out])) + 1e-9)
        alive &= ~out
    return v, alive


@icon('mandelbrot', 0x1E2A7A, 0x0A0E36)
def mandelbrot(ic):
    v, inside = _mandel()
    t = np.clip(np.sqrt(v / 26), 0, 1)
    stops = np.array([0, .4, .62, .82, 1])
    cols = np.array([[.05, .07, .28], [.12, .28, .78], [.3, .82, .95], [1, .86, .42], [1, 1, 1]])
    r = np.stack([np.interp(t, stops, cols[:, k]) for k in range(3)], -1)
    r[inside] = (.02, .02, .08)
    im = Image.fromarray(np.uint8(r * 255), 'RGB')
    a = int(ic.span)
    im = im.resize((a, a), Image.BICUBIC)
    base = np.asarray(ic.blank(), dtype=np.float32)
    px = np.zeros((M, M, 3), dtype=np.float32)
    x0, y0 = int(ic.ox), int(max(0, ic.oy))
    arr = np.asarray(im, dtype=np.float32) / 255
    h = min(M - y0, a)
    w = min(M - x0, a)
    px[y0:y0 + h, x0:x0 + w] = arr[:h, :w]
    t2 = np.asarray(ic.tile_mask, dtype=np.float32) / 255
    a2 = t2[:, :, None]
    ic.pix[:, :, :3] = px * a2 + ic.pix[:, :, :3] * (1 - a2)


@icon('fmtracker', 0x2C9DB0, 0x115F7A)
def fmtracker(ic):
    f = screen(ic, 15, 15, 70, 70, tone(0x12232E, .1, .1), 0x0C1820, 6, 2.4)
    if ic.small:
        rows = 5
    else:
        rows = 7
    st = 60 / rows
    for r in range(rows):
        y = 20 + r * st
        if r == rows // 2:
            ic.fill(ic.rr(17, y - .8, 66, st, 0), 0x3FD08C, .9)
            c0 = c1 = 0x0C1820
        else:
            c0, c1 = 0xE7EEF5, 0x6FD3E8
        if (r * 5) % 3 != 1:
            ic.fill(ic.rr(22, y + .8, 20, st - 4.6, 1), c0)
        if (r * 3) % 4 != 2:
            ic.fill(ic.rr(50, y + .8, 26, st - 4.6, 1), c1)


@icon('koton', 0xD24BE8, 0x4B23B8)
def koton(ic):
    # le rouleau de notes : des pistes, des notes, la tete de lecture
    f = screen(ic, 14, 18, 72, 64, tone(0x241848, .08, .1), Grad(0x1B1238, 0x140C2A, 100), 7, 2)
    if not ic.small:
        for i in range(1, 5):
            ic.fill(ic.rr(16, 19 + i * 12.4, 68, .7), 0xFFFFFF, .1)
    for x, y, w, c in ((20, 24, 22, 0xFF6FB0), (46, 24, 10, 0xFF6FB0), (28, 36.5, 14, 0x6FC8FF), (52, 36.5, 26, 0x6FC8FF),
                       (20, 49, 16, 0xFFC95C), (44, 49, 22, 0xFFC95C), (32, 61.5, 28, 0x7CF0B0), (66, 61.5, 12, 0x7CF0B0)):
        ic.fill(ic.rr(x, y, w, 9, 2.4), Grad(light(c, .22), c, 100))
    ic.fill(ic.rr(60, 19, 2.2, 62, 0), 0xFFFFFF, .95)


@icon('media', 0x7A5CF0, 0x2C2FB8)
def media(ic):
    # pellicule et lecture
    f = ic.rr(15, 22, 70, 56, 5)
    ic.raised(f, Grad(0x2F3644, 0x171B24, 100), rim=.25)
    n = 6
    for i in range(n):
        x = 21 + i * 11.2
        ic.fill(ic.rr(x, 26, 7, 6, 1.4), 0xFFFFFF, .9)
        ic.fill(ic.rr(x, 68, 7, 6, 1.4), 0xFFFFFF, .9)
    ic.raised(play_tri(ic, 50, 50, 13), Grad(0xFFE08A, 0xF6A623, 100), sh=False)


@icon('mediaplayer', 0x24D0B0, 0x0E70C8)
def mediaplayer(ic):
    ic.raised(ic.circ(50, 50, 36), WHITE)
    ic.fill(play_tri(ic, 53, 50, 20), Grad(0x1FC4B2, 0x1278C8, 110))


@icon('recorder', 0xEF4A6E, 0x9E1646, free=True)
def recorder(ic):
    """La cassette en objet : le boîtier, l'étiquette, la fenêtre et ses bobines."""
    obj(ic, ic.rr(8, 22, 84, 58, 7), Grad(0x5E5C64, 0x3D3846, 90), 0x241F31, 6)
    ic.fill(ic.rr(15, 29, 70, 30, 3), Grad(0xF66151, 0xE01B24, 90))
    ic.fill(ic.rr(15, 29, 70, 8, 3), 0xFFFFFF, .85)
    ic.fill(ic.rr(28, 41, 44, 14, 7), 0x241F31)
    for x in (36, 64):
        ic.fill(ic.circ(x, 48, 6), 0xF6F5F4)
        ic.fill(ic.circ(x, 48, 2.6), 0x241F31)
    ic.fill(ic.poly([(26, 80), (30, 66), (70, 66), (74, 80)]), 0x77767B)


@icon('piano', 0x3B4150, 0x15171E, free=True)
def piano(ic):
    """Le clavier de piano en objet : le corps noir, les touches blanches, les dièses."""
    obj(ic, ic.rr(8, 18, 84, 68, 7), Grad(0x3D3846, 0x241F31, 90), 0x000000, 6)
    x0, w, n = 13, 74 / 5, 5
    for i in range(n):
        obj(ic, ic.rr(x0 + i * w + .7, 26, w - 1.4, 54, 2.4), Grad(0xFFFFFF, 0xF6F5F4, 90), 0xC0BFBC, 2.4, sh=0)
    for i in (1, 2, 4):
        obj(ic, ic.rr(x0 + i * w - 4.8, 26, 9.6, 32, 2), 0x3D3846, 0x000000, 2, sh=0)


@icon('music', 0xFF6F91, 0xB5249E)
def music(ic):
    ic.push(-2, 0, 1.05)
    b = ic.soften(ic.poly([(38, 23), (78, 13), (78, 31), (38, 41)]), .5)
    g = add(tilted(ic, 34, 71, 11.5, 8.8, -20), tilted(ic, 68, 63, 11.5, 8.8, -20), ic.poly([(39.6, 72), (39.6, 28), (45, 28), (45, 72)]), ic.poly([(73.6, 64), (73.6, 22), (79, 22), (79, 64)]), b)
    ic.raised(g, WHITE)
    ic.pop()


# --- developpement ------------------------------------------------------------------------------------------------
@icon('qbasic', 0x2E5BE8, 0x0B1E96)
def qbasic(ic):
    f = screen(ic, 13, 17, 74, 66, tone(0xC9D1DC, .3, .08), Grad(0x1436C8, 0x0A209C, 100), 5, 2.6)
    ic.fill(inter(f, ic.rr(14, 19, 72, 8, 0)), 0xD6DCE5)
    c = 0xFFE36E
    ic.fill(ic.rr(21, 34, 18, 5, 1), c)
    ic.fill(ic.rr(43, 34, 28, 5, 1), 0xFFFFFF)
    ic.fill(ic.rr(28, 45, 22, 5, 1), 0xFFFFFF)
    ic.fill(ic.rr(54, 45, 16, 5, 1), 0x7CF0F0)
    ic.fill(ic.rr(21, 56, 14, 5, 1), c)
    ic.fill(ic.rr(39, 67, 9, 7, 0), 0xFFFFFF)


@icon('qbstudio', 0x1FB8D8, 0x1450B8)
def qbstudio(ic):
    # le dessinateur de fiches : une fenetre, un bouton et ses poignees
    ic.raised(ic.rr(14, 17, 72, 66, 6), PAPER)
    ic.fill(inter(ic.rr(14, 17, 72, 66, 6), ic.rr(14, 17, 72, 12, 0)), Grad(0x2E6FE0, 0x1C4FBE, 100))
    if not ic.small:
        for i in range(10):
            for j in range(7):
                ic.fill(ic.circ(21 + i * 6.6, 36 + j * 6.6, .6), 0x8FA3BC)
    ic.fill(ic.rr(30, 46, 40, 19, 3), Grad(0xFFD46A, 0xF2A72C, 100))
    for x, y in ((30, 46), (70, 46), (30, 65), (70, 65)):
        ic.fill(ic.rr(x - 3, y - 3, 6, 6, .8), 0x1C4FBE)


@icon('studio', 0x7B4DF0, 0x2340C8)
def studio(ic):
    def brace(x, d):
        q = []
        q += [(x + d * (9 - 9 * math.sin(a)), 28 - 9 * math.cos(a)) for a in np.linspace(0, math.pi / 2, 16)]
        q += [(x + d * (0 + 0), 28), (x, 41)]
        q += [(x + d * (-9 + 9 * math.cos(a)), 41 + 9 * math.sin(a)) for a in np.linspace(0, math.pi / 2, 16)]
        q += [(x + d * (-9 + 9 * math.sin(a)), 59 - 9 * math.cos(a)) for a in np.linspace(0, math.pi / 2, 16)]
        q += [(x, 59), (x, 72)]
        q += [(x + d * (9 - 9 * math.cos(a)), 72 + 9 * math.sin(a)) for a in np.linspace(0, math.pi / 2, 16)]
        return q
    ic.raised(add(ic.line(brace(34, 1), 7.2), ic.line(brace(66, -1), 7.2)), WHITE)
    ic.raised(ic.poly([(50, 37), (63, 50), (50, 63), (37, 50)]), Grad(0xFFD46A, 0xF2902C, 100))


@icon('gpiolab', 0x2AA866, 0x0C5E45)
def gpiolab(ic):
    # le connecteur du Pi, deux fils, une diode allumee
    n = 8 if not ic.small else 5
    w = 66 / n
    ic.raised(ic.rr(14, 17, 72, 27, 3.4), Grad(0x2A303C, 0x12161E, 100), rim=.3)
    for r in range(2):
        for c in range(n):
            ic.raised(ic.rr(17 + c * w + w * .14, 20.5 + r * 10.2, w * .72, w * .72 if n == 8 else 9, 1.2), Grad(0xFFEDA8, 0xD9A02C, 110), sh=False, rim=.5, dk=.2, e=.4)
    x1 = 17 + w * (n - 2.5)
    x2 = 17 + w * 1.5
    ic.fill(ic.line([(x1, 38), (x1, 54), (60, 62), (56, 70)], 4), 0xF0475C)
    ic.fill(ic.line([(x2, 38), (x2, 54), (40, 62), (44, 70)], 4), 0x2B3442)
    ic.shadow(ic.circ(50, 70, 13), 0, 4, .7, dx=0, color=0xFF4A5E)
    ic.fill(ic.rr(36, 74, 28, 7, 2.4), Grad(0xE8EDF3, 0xA7B3C2, 100))
    ic.raised(add(ic.circ(50, 66, 11.5), ic.rr(38.5, 66, 23, 10, 0)), Rad(0xFFD0D0, 0xF0283E, .4, .28, .95), sh=False)


@icon('turtle', 0x7ED957, 0x1E9E5E)
def turtle(ic):
    # tortue vue de dessus, cap haut-droite (la tortue LOGO)
    ic.push(0, 2, 1, 35)
    g = 0xB6E388
    ic.shadow(ic.ell(50, 54, 28, 32))
    for x, y, r in ((27, 34, -35), (73, 34, 35), (27, 76, 35), (73, 76, -35)):
        ic.push(0, 0, 1, r, (x, y))
        ic.fill(ic.ell(x, y, 8, 12.5), Grad(0xE9FBC8, g, 100))
        ic.pop()
    ic.fill(ic.ell(50, 18, 10, 12.5), Grad(0xE9FBC8, g, 100))
    if not ic.small:
        ic.fill(ic.circ(45, 12, 1.8), 0x173A27)
        ic.fill(ic.circ(55, 12, 1.8), 0x173A27)
    shell = ic.ell(50, 54, 28, 32)
    ic.raised(shell, Grad(0x3C8F4F, 0x1D5F38, 100), sh=False)
    hexes = [(50, 54, 10.5), (50, 32, 8.5), (50, 76, 8.5), (31, 43, 7.5), (69, 43, 7.5), (31, 65, 7.5), (69, 65, 7.5)]
    for x, y, r in (hexes if not ic.small else hexes[:1]):
        ic.fill(inter(ic.poly(ic.ell_pts(x, y, r, r, -90, 270, 6)), shell), Grad(0xA6E36B, 0x5FB84F, 100))
    ic.pop()


@icon('view3d', 0x344A78, 0x101A36, free=True)
def view3d(ic):
    """Le cube en trois tons, plus grand, posé sur son ombre."""
    t, l, r, b = (50, 8), (12, 29), (88, 29), (50, 50)
    bl, br, bb = (12, 71), (88, 71), (50, 92)
    if not ic.small:
        ic.shadow(ic.poly([t, r, br, bb, bl, l]), dy=1.2, blur=1.6, op=.22, dx=0)
    ic.fill(ic.poly([t, r, b, l]), Grad(0xF9F06B, 0xF6D32D, 90))
    ic.fill(ic.poly([l, b, bb, bl]), Grad(0xFFA348, 0xE66100, 90))
    ic.fill(ic.poly([r, b, bb, br]), Grad(0x62A0EA, 0x1C71D8, 90))


# --- jeux ---------------------------------------------------------------------------------------------------------
@icon('2048', 0xF7C565, 0xE58A2C)
def t2048(ic):
    for (x, y, c) in ((15, 15, 0xFFF1D4), (52, 15, 0xFFD27F), (15, 52, 0xFFB056)):
        ic.raised(ic.rr(x, y, 33, 33, 6), Grad(light(c, .2), c, 100), rim=.5)
    ic.raised(ic.rr(52, 52, 33, 33, 6), Grad(0xF0553A, 0xCC2E20, 100), rim=.5)
    two = [(61, 62), (63, 57.5), (68.6, 56.5), (74, 58), (76, 62.5), (73, 68), (61, 79), (77, 79)]
    ic.fill(ic.line(two, 4.6), 0xFFFFFF)


@icon('arkanoid', 0x2F2A78, 0x0F0E38)
def arkanoid(ic):
    cols = (0xF0596A, 0xF5B83D, 0x4FD08C, 0x4FB7F5)
    for r, c in enumerate(cols):
        for i in range(5):
            if r == 3 and i in (1, 2):
                continue
            ic.raised(ic.rr(15.5 + i * 14 + .5, 18 + r * 9, 13, 8, 1.6), Grad(light(c, .2), dark(c, .08), 100), sh=False, rim=.4, dk=.2, e=.5)
    ic.fill(ic.circ(58, 62, 5.2), 0xFFFFFF)
    ic.raised(ic.rr(30, 75, 40, 7.6, 3.8), Grad(0xE7ECF2, 0x98A4B3, 100), rim=.6, sh=False)
    ic.fill(ic.rr(30, 75, 6.5, 7.6, 3), 0xF0596A)
    ic.fill(ic.rr(63.5, 75, 6.5, 7.6, 3), 0xF0596A)


@icon('circuits', 0x3D6CF0, 0x12379E)
def circuits(ic):
    # une porte ET, ses fils allumes
    y1, y2 = 40, 60
    on = Grad(0xFFE27A, 0xF5B02E, 0)
    ic.raised(add(ic.line([(14, y1), (36, y1)], 5), ic.line([(14, y2), (36, y2)], 5), ic.line([(70, 50), (86, 50)], 5)), on, sh=False)
    p = [(32, 26), (50, 26)] + ic.ell_pts(50, 50, 24, 24, -90, 90, 60)[1:] + [(32, 74)]
    ic.raised(ic.soften(ic.poly(p), .9), WHITE)
    ic.fill(ic.circ(14.5, y1, 5), 0xFFE27A)
    ic.fill(ic.circ(14.5, y2, 5), 0xFFE27A)
    ic.fill(ic.circ(85.5, 50, 5), 0xFFE27A)


@icon('cosmozoom', 0x5A2AD8, 0x12083E)
def cosmozoom(ic):
    rng = np.random.RandomState(7)
    for i in range(30 if not ic.small else 7):
        x, y = rng.uniform(6, 94), rng.uniform(6, 94)
        ic.fill(ic.circ(x, y, rng.uniform(.6, 1.4)), 0xFFFFFF, rng.uniform(.5, 1))
    # la trainee, puis le bolide lance vers le haut a droite
    ic.fill(ic.arc(96, 106, 84, 182, 238, 13, 'butt'), Grad(0xFF4FB0, 0x5FF0FF, 45), .5)
    ic.fill(ic.arc(96, 106, 84, 182, 238, 6, 'butt'), Grad(0xFFC06A, 0xFFFFFF, 45), .95)
    ic.push(5, -4, 1.06, 48)
    b = [(50, 8), (56, 26), (60, 44), (79, 66), (79, 72), (60, 68), (58, 74), (42, 74), (40, 68), (21, 72), (21, 66), (40, 44), (44, 26)]
    ic.raised(ic.soften(ic.poly(b), .6), Grad(0xFFFFFF, 0xB9C8E6, 0))
    ic.fill(ic.ell(50, 34, 4.4, 11), Grad(0x6FE8FF, 0x2F6FD6, 100))
    ic.fill(ic.poly([(21, 66), (40, 44), (40, 68), (21, 72)]), Grad(0xFF5FA8, 0xD12F8E, 90))
    ic.fill(ic.poly([(79, 66), (60, 44), (60, 68), (79, 72)]), Grad(0xFF5FA8, 0xB01E7E, 90))
    ic.fill(ic.poly([(43, 74), (57, 74), (50, 88)]), Grad(0xFFE27A, 0xFF7A2C, 90))
    ic.pop()


@icon('korinarcade', 0x6A3AE0, 0x1C1248)
def korinarcade(ic):
    # une borne d'arcade allumée sur une moquette de néon, une pièce et une étoile
    ic.fill(ic.ell(50, 96, 60, 20), Grad(0xE0489A, 0x7A2AC0, 90))
    ic.fill(ic.ell(50, 90, 30, 6), 0x140C34, .45)
    ic.raised(ic.soften(ic.poly([(29, 10), (71, 10), (74, 26), (70, 52), (77, 60), (77, 90), (23, 90), (23, 60), (30, 52), (26, 26)]), 2), Grad(0x3C9BFF, 0x1F4FC8, 90))
    ic.fill(ic.rr(30, 13, 40, 11, 3), Grad(0xFFE98A, 0xFFB52E, 90))
    ic.fill(ic.rr(31, 28, 38, 26, 3), 0x0C0A26)
    for y, xs, c in ((33, (37, 45, 53, 61), 0xFF62B8), (40, (41, 49, 57), 0x5CF0FF)):
        for x in xs:
            ic.fill(ic.rr(x - 1.5, y, 5, 4, 1), c)
    ic.fill(ic.rr(47, 48, 6, 3.4, 1), 0x7DFF9A)
    ic.raised(ic.soften(ic.poly([(27, 57), (73, 57), (79, 68), (21, 68)]), 1.4), Grad(0xFF7AC4, 0xD0308C, 90))
    ic.fill(ic.circ(36, 60.5, 4), Grad(0xFF6A5E, 0xD02A38, 100))
    for x, c in ((51, 0xFFE14A), (58, 0x7DFF9A), (65, 0x5CF0FF)):
        ic.fill(ic.circ(x, 62.5, 2.5), c)
    ic.fill(ic.rr(34, 74, 32, 12, 2), 0x143A98)
    ic.fill(ic.rr(39, 77, 6, 6, 1), 0xFF7A3C)
    ic.fill(ic.rr(55, 77, 6, 6, 1), 0xFF7A3C)
    ic.raised(ic.circ(80, 78, 13), Grad(0xFFE27A, 0xF0A018, 100))
    ic.fill(ic.circ(80, 78, 9), Grad(0xFFC93C, 0xE58A12, 100))
    ic.fill(ic.rr(78.4, 72, 3.4, 12, 1.4), 0xFFF3B0)


@icon('donjonsarl', 0x8A5AC8, 0x2A1838)
def donjonsarl(ic):
    # une porte de donjon entrouverte sur la lumière, un crâne coiffé d'un casque de chantier
    ic.raised(ic.soften(ic.poly([(12, 96), (12, 40), (18, 24), (32, 12), (50, 8), (68, 12), (82, 24), (88, 40), (88, 96)]), 3), Grad(0xA8927E, 0x64503F, 90))
    if not ic.small:
        for x, y, w in ((15, 46, 9), (15, 62, 7), (15, 78, 9), (77, 46, 8), (78, 62, 8), (76, 78, 9), (44, 11, 12)):
            ic.fill(ic.rr(x, y, w, 5, 1.6), 0x4A382C, .45)
    ic.fill(ic.soften(ic.poly([(26, 96), (26, 44), (32, 31), (50, 23), (68, 31), (74, 44), (74, 96)]), 3), Grad(0xFFD873, 0xF08A24, 90))
    ic.fill(ic.ell(50, 97, 34, 6), 0x2A1838, .35)
    # le crâne
    ic.raised(ic.rr(37, 74, 26, 16, 5), Grad(0xF4EEDF, 0xCFC4AC, 90))
    ic.raised(ic.ell(50, 62, 23, 19), Grad(0xFFFBF0, 0xDDD3BE, 90))
    ic.fill(ic.ell(41, 65, 6.2, 7), 0x2A1838)
    ic.fill(ic.ell(59, 65, 6.2, 7), 0x2A1838)
    ic.fill(ic.circ(42.6, 63, 1.9), 0xFFE27A)
    ic.fill(ic.circ(60.6, 63, 1.9), 0xFFE27A)
    ic.fill(ic.poly([(50, 71), (46.8, 77), (53.2, 77)]), 0x2A1838)
    for x in (43.5, 49, 54.5):
        ic.fill(ic.rr(x, 81, 2, 8, .8), 0x6A5A4C)
    # le casque de chantier
    ic.raised(ic.soften(ic.poly([(28, 53), (29, 43), (36, 34), (50, 30), (64, 34), (71, 43), (72, 53)]), 2), Grad(0xFFE05A, 0xF2A516, 90))
    ic.raised(ic.rr(22, 50, 56, 7, 3.4), Grad(0xFFD23E, 0xDD8C0E, 90))
    ic.raised(ic.rr(46, 28, 8, 23, 3.4), Grad(0xFFF0A0, 0xF7BC30, 90))


@icon('boostercie', 0x35C9B4, 0x138A94)
def boostercie(ic):
    # un booster au dragon, penché, devant un éventail de cartes ; aux petites tailles, le booster seul, plus grand
    sm = ic.small
    if not sm:
        for k in range(12):     # des rayons très doux derrière
            a = math.radians(k * 30 + 8)
            ic.fill(inter(ic.rr(8, 9, 84, 75, 12), ic.poly([(50, 50), (50 + 90 * math.cos(a), 50 + 90 * math.sin(a)), (50 + 90 * math.cos(a + .26), 50 + 90 * math.sin(a + .26))])), 0xFFFFFF, .10)
    # l'éventail : une carte bleue, une dorée
    for a, c0, c1 in ((-17, 0x5CB8FF, 0x2466D8), (17, 0xFFD75A, 0xF28A1C)):
        ic.push(rot=a, c=(50, 98), dy=1)
        ic.raised(ic.rr(33, 17, 34, 52, 4.6), Grad(0xFFFFFF, 0xE9E3F2, 90))
        ic.fill(ic.rr(36, 20, 28, 46, 2.6), Grad(c0, c1, 90))
        if not sm:
            if a < 0:       # une goutte (l'océan) ; une étoile sur l'autre
                ic.fill(ic.soften(add(ic.circ(40.8, 31.4, 3.6), ic.poly([(40.8, 22.6), (37.6, 29.8), (44, 29.8)])), .4), 0xFFFFFF, .94)
            else:
                ic.fill(ic.soften(ic.star(57.2, 28.6, 5.8, 2.7), .5), 0xFFFFFF, .95)
        ic.pop()
    # le booster : un sachet, ses deux soudures dentelées
    ic.push(rot=-5, c=(50, 48), scale=1.1 if sm else 1, dy=-1 if sm else 0)
    L, R, T, B, n = 29, 71, 15, 80, 9
    st = (R - L) / n
    zig = [(L, T)] + [p for k in range(n) for p in ((L + st * (k + .5), T - 2.6), (L + st * (k + 1), T))]
    zag = [p for k in range(n) for p in ((R - st * (k + .5), B + 2.6), (R - st * (k + 1), B))]
    side = lambda x, d: [(x, T + 9), (x + d, T + 13), (x + d * 1.3, 48), (x + d, B - 13), (x, B - 9)]
    pack = ic.poly(zig + side(R, 1.6) + [(R, B)] + zag + side(L, -1.6)[::-1])
    ic.shadow(pack, dy=2.2, blur=2.2, op=.34, dx=0)
    ic.raised(pack, Grad(0x9A62F6, 0x5226B8, 90), sh=False)
    top, bot = inter(pack, ic.rr(20, 8, 60, 15, 0)), inter(pack, ic.rr(20, 73, 60, 14, 0))
    for m in (top, bot):
        ic.fill(m, Grad(0xF3EBFF, 0xC4ABF6, 90))
    if not sm:
        for y0, y1 in ((T - 3, 23), (73, B + 3)):       # les stries de la soudure
            ic.fill(inter(pack, ic.many([[(x, y0), (x + .9, y0), (x + .9, y1), (x, y1)] for x in (L + st * (k + .5) - .45 for k in range(n))])), 0x7A54C8, .34)
    ic.fill(inter(pack, add(ic.rr(20, 23, 60, 1.3), ic.rr(20, 71.7, 60, 1.3))), 0x35147E, .5)
    # le reflet du papier brillant, sous le médaillon
    body = inter(pack, ic.rr(20, 24.3, 60, 47.4))
    ic.fill(inter(body, ic.poly([(56, 20), (66, 20), (44, 84), (34, 84)])), 0xFFFFFF, .16)
    if not sm:
        ic.fill(inter(body, ic.poly([(69, 20), (72, 20), (50, 84), (47, 84)])), 0xFFFFFF, .13)
    # le médaillon et le dragon
    cx, cy, r = 50, 47.8, 19.6
    ic.raised(ic.circ(cx, cy, r), Grad(0xFFF2A8, 0xFFB62E, 90))
    if not sm:
        ic.fill(ic.ring(cx, cy, r - 1.6, .9), 0xFFFFFF, .55)
    cy += 1.4
    for s in (-1, 1):
        q = lambda *p: [(cx + s * x, cy + y) for x, y in p]
        fin = ic.soften(ic.poly(q((8, -7), (18.6, -10.5), (16.2, -5.6), (18.8, -2), (15, .6), (15.6, 5), (8, 5))), .45)      # la collerette, en aile
        ic.fill(fin, Grad(0xFF9A3C, 0xE4562A, 90))
        if not sm:
            ic.fill(ic.many([q((8, -4.6), (17, -9.6), (8, -3)), q((8, -.6), (17.2, -2.2), (8, .8)), q((8, 2.4), (14.6, 4.2), (8, 3.8))]), 0xB8322C, .6)
        horn = [(3.6, -8), (5.2, -13), (9.4, -17.6), (14, -18.8), (11.6, -14.6), (10.4, -10.6), (10, -6)]
        ic.fill(ic.soften(ic.poly(q(*horn)), .5), Grad(0xFFFFFF, 0xDCCBEF, 90))
    head = ic.soften(ic.poly([(cx + x, cy + y) for x, y in ((-6, -11), (6, -11), (11, -7), (12, -1), (9.6, 4), (9.4, 8.6), (6, 12), (-6, 12), (-9.4, 8.6), (-9.6, 4), (-12, -1), (-11, -7))]), 2)
    ic.fill(head, Grad(0xFF705A, 0xD42A3C, 90))
    ic.fill(ic.soften(ic.poly([(cx, cy - 17), (cx - 3.2, cy - 9), (cx, cy - 4.6), (cx + 3.2, cy - 9)]), .5), Grad(0xFFE27A, 0xFFB02E, 90))     # la crête
    if not sm:
        ic.fill(inter(head, ic.ell(cx, cy + 8, 9.6, 6)), 0xFF8E70, .55)
    for s in (-1, 1):
        q = lambda *p: [(cx + s * x, cy + y) for x, y in p]
        ic.fill(ic.ell(cx + s * 5.6, cy - 1.6, 3.9, 4.4), 0xFFFFFF)
        ic.fill(ic.ell(cx + s * 5, cy - 1, 2.4, 3.1), 0x2A1140)
        ic.fill(ic.soften(ic.poly(q((1.2, -4.4), (10.6, -8.2), (10.8, -5.4), (1.6, -2.6))), .5), 0xB01F34)     # les sourcils, malins
        if not sm:
            ic.fill(ic.circ(cx + s * 5 - .8, cy - 2, .95), 0xFFFFFF)
            ic.fill(ic.ell(cx + s * 3.1, cy + 4.9, 1.1, .8), 0x8A1A2C)
    if not sm:
        ic.fill(ic.arc(cx, cy + 6.4, 6.2, 22, 158, 1, ry=2.8), 0x7A1428)
    for s in (-1, 1):
        ic.fill(ic.poly([(cx + s * 2.7, cy + 8.6), (cx + s * 5.4, cy + 7.8), (cx + s * 4.2, cy + (11.6 if not sm else 11.2))]), 0xFFFFFF)
    ic.pop()


@icon('korinville', 0x9BE08A, 0x3FA6C8)
def korinville(ic):
    # trois maisons de couleur devant une tour, sur une colline, un soleil derrière
    ic.fill(ic.circ(76, 24, 11), Grad(0xFFF0A0, 0xFFC93C, 100))
    if not ic.small:
        ic.fill(ic.ell(24, 22, 11, 4), 0xFFFFFF, .75)
        ic.fill(ic.ell(33, 18, 7, 3.4), 0xFFFFFF, .75)
    ic.fill(ic.ell(50, 100, 66, 30), Grad(0x8ED84E, 0x4FA83A, 90))
    # la tour et ses fenêtres
    ic.raised(ic.rr(40, 18, 21, 58, 2.4), Grad(0x7C9BFF, 0x4A62D8, 90))
    ic.fill(ic.rr(38, 15, 25, 6, 2), Grad(0xFFFFFF, 0xD8E0F6, 90))
    for y in (26, 36, 46):
        for x in (44.5, 53):
            ic.fill(ic.rr(x, y, 4.4, 6, 1), 0xFFE89A)
    # une maison : façade, toit, porte
    def house(x, y, w, h, wall, roof, roof2):
        ic.raised(ic.rr(x, y, w, h, 1.6), Grad(wall, 0xE4DCCB, 90))
        ic.fill(ic.soften(ic.poly([(x - 4, y + 2), (x + w / 2, y - 14), (x + w + 4, y + 2)]), .8), Grad(roof, roof2, 90))
        ic.fill(ic.rr(x + w / 2 - 3.2, y + h - 11, 6.4, 11, 1.4), roof2)
        if not ic.small:
            ic.fill(ic.rr(x + 3, y + 5, 5, 5, 1), 0x7CC8F0)
            ic.fill(ic.rr(x + w - 8, y + 5, 5, 5, 1), 0x7CC8F0)
    house(12, 58, 25, 23, 0xFFF6E4, 0xFF7A59, 0xD9482E)
    house(64, 58, 25, 23, 0xFFF6E4, 0x46C08A, 0x1E8F62)
    house(37, 66, 27, 24, 0xFFFFFF, 0xFFC62E, 0xE58A12)
    # deux arbres
    for x, y, r in ((9, 82, 6), (93, 83, 6)):
        ic.fill(ic.rr(x - 1.3, y, 2.6, 9, 1), 0x8A5A34)
        ic.fill(ic.circ(x, y - 2, r), Grad(0x4CC09A, 0x238A6C, 100))


@icon('terracube', 0x86CDF5, 0x3B86D6)
def terracube(ic):
    # un bloc d'herbe vu de trois quarts, dans le ciel
    if not ic.small:
        ic.fill(ic.ell(24, 22, 11, 4), 0xFFFFFF, .7)
        ic.fill(ic.ell(78, 15, 8, 3), 0xFFFFFF, .55)
    t, l, r, b = (50, 17), (16, 36), (84, 36), (50, 55)
    ic.raised(ic.soften(ic.poly([t, r, (84, 70), (50, 89), (16, 70), l]), .5), 0x5E4128, sh=True)
    ic.fill(ic.poly([l, b, (50, 89), (16, 70)]), Grad(0xA8764A, 0x7A5232, 90))
    ic.fill(ic.poly([b, r, (84, 70), (50, 89)]), Grad(0x8C603A, 0x5E4128, 90))
    # l'herbe qui déborde sur les côtés, en dents
    ic.fill(ic.poly([l, b, (50, 62), (44, 60), (40, 64), (33, 54), (27, 56), (22, 47), (16, 46)]), 0x58A83A)
    ic.fill(ic.poly([b, r, (84, 46), (79, 49), (74, 46), (68, 55), (62, 52), (56, 60), (50, 62)]), 0x4A9030)
    ic.fill(ic.poly([t, r, b, l]), Grad(0x9BE36A, 0x5DB040, 100))
    if not ic.small:
        for x, y, c in ((26, 62, 0x6E4A2C), (36, 72, 0x6E4A2C), (64, 70, 0x4F3520), (73, 60, 0x4F3520), (42, 80, 0x8F6440)):
            ic.fill(ic.rr(x - 2.2, y - 2.2, 4.4, 4.4, .6), c, .9)
        for x, y in ((40, 33), (55, 27), (60, 40), (47, 44)):
            ic.fill(ic.rr(x - 2, y - 1.4, 4, 2.8, .6), 0x7CC855, .9)


@icon('critters', 0x7CCBF5, 0x3C9CE0)
def critters(ic):
    ic.fill(ic.ell(32, 30, 14, 5), 0xFFFFFF, .6)
    ic.fill(ic.rr(-5, 76, 110, 30, 0), Grad(0x9A6A3F, 0x70482A, 100))
    ic.fill(ic.rr(-5, 72, 110, 8, 3), Grad(0x8FD163, 0x5CA63E, 100))
    ic.fill(ic.ell(42, 75, 7, 3.2), 0x3A2412)
    ic.fill(ic.ell(60, 75, 7, 3.2), 0x3A2412)
    ic.raised(ic.ell(51, 53, 24, 23), Grad(0xFFD56B, 0xF29A2C, 110))
    ic.fill(ic.ell(51, 62, 14, 11), 0xFFEFC2, .85)
    for x in (43, 60):
        ic.fill(ic.ell(x, 46, 7.6, 9), 0xFFFFFF)
        ic.fill(ic.circ(x + 2.2, 47, 4), 0x24160A)
    ic.fill(ic.line([(51, 31), (52, 24)], 3), 0x4F9E3C)
    ic.fill(ic.ell(60, 21, 9, 5), Grad(0x9EE36B, 0x4F9E3C, 100))
    ic.fill(ic.ell(44, 22, 6, 3.6), Grad(0x9EE36B, 0x4F9E3C, 100))


@icon('freecell', 0x2FA39C, 0x0F5F6E)
def freecell(ic):
    for i in range(4):
        ic.fill(ic.rr(16 + i * 17.8, 14, 14.4, 19, 2.6), 0x000000, .22)
    card(ic, 19, 30, 38, 53, -6, heart, 0xE03A3E)
    card(ic, 44, 30, 38, 53, 6, spade, 0x1E2632)


@icon('gamelib', 0xFF8A4C, 0xC93A2B)
def gamelib(ic):
    # des cartouches rangees
    for x, c, r in ((16, 0x4F7CF0, 0), (37.5, 0x2FB57E, 0), (59, 0xF5B83D, 0)):
        ic.raised(ic.rr(x, 22, 25, 62, 3.4), Grad(0x5A6476, 0x2F3644, 100), rim=.3)
        ic.fill(ic.rr(x + 4, 28, 17, 24, 2), Grad(light(c, .2), c, 100))
        ic.fill(ic.rr(x + 6, 62, 13, 2.2), 0xFFFFFF, .35)
        ic.fill(ic.rr(x + 6, 68, 13, 2.2), 0xFFFFFF, .35)


def handheld_buttons(ic, cx, cy, s, c):
    ic.fill(ic.circ(cx + s, cy - s * .5, s * .62), c)
    ic.fill(ic.circ(cx - s * .1, cy + s * .35, s * .62), c)


@icon('gbemu', 0xB2C24A, 0x5F7A22)
def gbemu(ic):
    ic.raised(ic.rr(25, 11, 50, 78, 6), Grad(0xEEF0EE, 0xC5CACC, 100))
    ic.fill(ic.rr(31, 17, 38, 34, 3), Grad(0x6A7180, 0x474E5C, 100))
    ic.fill(ic.rr(36, 21, 28, 26, 1.2), Grad(0xB6D36A, 0x8FB34A, 100))
    if not ic.small:
        ic.fill(ic.poly([(40, 44), (47, 33), (52, 39), (55, 35), (61, 44)]), 0x40602A)
    cross_pad(ic, 38, 66, 12, 0x2A3342)
    handheld_buttons(ic, 57, 66, 5.6, 0xC2306A)


@icon('gbaemu', 0x8B7BF0, 0x4F36C0)
def gbaemu(ic):
    m = ic.soften(add(ic.rr(13, 29, 74, 44, 15), ic.rr(9, 34, 82, 30, 12)), 1.2)
    ic.raised(m, Grad(0x7A5CD6, 0x4A2FA6, 100))
    ic.fill(ic.rr(31, 33, 38, 30, 2.5), Grad(0x2A3342, 0x161C26, 100))
    ic.fill(ic.rr(34, 36, 32, 24, 1), Grad(0xA7E6F5, 0x5FB0E8, 120))
    cross_pad(ic, 20.5, 48, 12, 0xE7E9F5)
    handheld_buttons(ic, 77, 49, 4.4, 0xFFC94D)


@icon('nesemu', 0xE04848, 0x961C2C)
def nesemu(ic):
    # manette rectangulaire
    ic.raised(ic.rr(11, 32, 78, 36, 4), Grad(0xE8E8E6, 0xBDBFC2, 100))
    ic.fill(ic.rr(16, 38, 68, 24, 2.4), Grad(0x2A2D35, 0x16181E, 100))
    cross_pad(ic, 29, 50, 16, 0xD8DADE)
    if not ic.small:
        ic.fill(ic.rr(43, 47, 5.4, 2.6, 1), 0x8F949E)
        ic.fill(ic.rr(50, 47, 5.4, 2.6, 1), 0x8F949E)
    ic.fill(ic.circ(66, 54, 5), 0xE03A3E)
    ic.fill(ic.circ(77, 54, 5), 0xE03A3E)


@icon('snesemu', 0xB6AEEC, 0x6D5FC4)
def snesemu(ic):
    # manette en os, quatre boutons
    m = ic.soften(add(ic.circ(29, 50, 19), ic.circ(71, 50, 19), ic.rr(29, 35, 42, 26, 0)), 1)
    ic.raised(m, Grad(0xE4E6EE, 0xB9BDCC, 100))
    cross_pad(ic, 29, 50, 18, 0x2A2D35)
    ic.fill(ic.circ(71, 40, 4.6), 0x3B7DE0)
    ic.fill(ic.circ(61, 50, 4.6), 0x2FB57E)
    ic.fill(ic.circ(81, 50, 4.6), 0xE03A3E)
    ic.fill(ic.circ(71, 60, 4.6), 0xF5C33D)


@icon('n64emu', 0x35B28A, 0x0E6A70)
def n64emu(ic):
    # manette a trois poignees
    m = add(ic.rr(13, 25, 74, 26, 13), ic.poly([(14, 38), (16, 66), (22, 70), (28, 66), (36, 48)]),
            ic.poly([(86, 38), (84, 66), (78, 70), (72, 66), (64, 48)]),
            ic.poly([(40, 44), (44, 80), (50, 84), (56, 80), (60, 44)]))
    ic.raised(ic.soften(m, 1.4), Grad(0x4A5163, 0x262A36, 100), rim=.3)
    cross_pad(ic, 26, 38, 15, 0xD8DADE)
    ic.fill(ic.circ(50, 52, 6), 0x9AA2B2)
    ic.fill(ic.circ(50, 52, 3.4), 0x2A2D35)
    for x, y in ((74, 28), (81, 35), (67, 35), (74, 42)):
        ic.fill(ic.circ(x, y, 3.2), 0xF5C33D)
    ic.fill(ic.circ(62, 44, 3.8), 0x3BA3E0)


@icon('ndsemu', 0xBEC8D8, 0x7486A0)
def ndsemu(ic):
    # deux ecrans l'un sur l'autre
    ic.raised(ic.rr(24, 10, 52, 39, 5), Grad(0x57607A, 0x3A4258, 100), rim=.3)
    ic.fill(ic.rr(31, 15, 38, 29, 1.6), Grad(0x8FD8F5, 0x4FA2E0, 110))
    ic.fill(ic.rr(24, 47, 52, 3, 0), 0x1E2432)
    ic.raised(ic.rr(16, 50, 68, 39, 5), Grad(0x4A5268, 0x2C3346, 100), rim=.3)
    ic.fill(ic.rr(36, 54, 28, 31, 1.6), Grad(0xFFE9B0, 0xF6B85A, 110))
    cross_pad(ic, 26, 67, 10.5, 0xD8DCE8)
    ic.fill(ic.circ(74, 64, 2.6), 0xFFC94D)
    ic.fill(ic.circ(74, 72, 2.6), 0xF0596A)



@icon('n3dsemu', 0xF27A7A, 0xB8323E)
def n3dsemu(ic):
    # la console ouverte : l'ecran du haut plus large, en relief (deux images decalees), le pad rond en bas
    ic.raised(ic.rr(14, 10, 72, 40, 5), Grad(0x3A4152, 0x232836, 100), rim=.3)
    ic.fill(ic.rr(22, 15, 56, 30, 1.6), Grad(0x8FD8F5, 0x4FA2E0, 110))
    if not ic.small:
        ic.fill(ic.rr(38, 22, 22, 16, 1.2), 0xFF6B7A, .55)
        ic.fill(ic.rr(41, 22, 22, 16, 1.2), 0x6BE0FF, .55)
    ic.fill(ic.rr(16, 48, 68, 3, 0), 0x1A1E2A)
    ic.raised(ic.rr(16, 51, 68, 38, 5), Grad(0x444C60, 0x2A3042, 100), rim=.3)
    ic.fill(ic.rr(35, 55, 30, 30, 1.6), Grad(0xFFE9B0, 0xF6B85A, 110))
    ic.fill(ic.circ(25.5, 63, 5.2), 0x9AA2B2)
    ic.fill(ic.circ(25.5, 63, 3), 0x5A6274)
    if not ic.small:
        cross_pad(ic, 25.5, 77, 8, 0xD8DCE8)
    handheld_buttons(ic, 73, 68, 4, 0xFFC94D)


@icon('gcemu', 0x9C86F0, 0x5A3FB8)
def gcemu(ic):
    # un cube vu de trois quarts, sa poignee et le disque qu'il lit
    top = ic.poly([(50, 20), (80, 33), (50, 46), (20, 33)])
    left = ic.poly([(20, 33), (50, 46), (50, 82), (20, 69)])
    right = ic.poly([(50, 46), (80, 33), (80, 69), (50, 82)])
    ic.shadow(add(top, left, right), dy=2, blur=2.2, op=.35)
    ic.fill(left, Grad(0x6F55D0, 0x4A33A0, 100))
    ic.fill(right, Grad(0x5A40B8, 0x3A2688, 100))
    ic.fill(top, Grad(0x9C88F2, 0x7E66E0, 100))
    ic.fill(ic.line([(36, 24), (36, 14), (64, 14), (64, 24)], 4.2), 0x3A2688)
    ic.fill(ic.circ(50, 33, 9), Grad(0xF2F4F8, 0xC8CEDA, 100))
    ic.fill(ic.circ(50, 33, 2.6), 0x7E66E0)
    if not ic.small:
        ic.fill(ic.circ(35, 62, 3), 0xFFC94D)
        ic.fill(ic.line([(58, 66), (72, 60)], 2.4), 0x2A1A66, .6)

@icon('asteroids', 0x26304F, 0x0A0E1E)
def asteroids(ic):
    if not ic.small:
        for x, y, r in ((22, 20, 1.4), (78, 16, 1.1), (86, 44, 1.3), (16, 58, 1.0), (70, 84, 1.2), (40, 12, .9)):
            ic.fill(ic.circ(x, y, r), 0xDDE6FF, .8)
    rock = ic.poly([(46, 24), (60, 18), (74, 24), (82, 38), (78, 52), (66, 58), (52, 56), (42, 46), (40, 34)])
    ic.raised(rock, Grad(0xB5A898, 0x6E6255, 100))
    if not ic.small:
        ic.fill(ic.circ(58, 34, 4.5), 0x5E5348, .55)
        ic.fill(ic.circ(70, 46, 3.2), 0x5E5348, .55)
        ic.fill(ic.circ(66, 30, 2.4), 0x5E5348, .5)
    ic.push(0, 0, 1, 40, (34, 70))
    ic.fill(ic.poly([(29.5, 80), (34, 93), (38.5, 80)]), Grad(0xFFE07A, 0xFF7A2E, 100))
    hull = [(34, 50), (46, 84), (34, 77), (22, 84), (34, 50)]
    ic.shadow(ic.line(hull, 4.2), .1, 2.5, .8, dx=0, color=0x6FD3FF)
    ic.fill(ic.line(hull, 4.2), 0xF2F7FF)
    ic.pop()


@icon('relics', 0x3E9A5C, 0x17482E)
def relics(ic):
    # la relique de Relics : une statuette d'or sur son socle, sous l'arche d'un temple
    if not ic.small:
        arch = sub(add(ic.rr(20, 30, 60, 58, 3), ic.circ(50, 32, 30)), add(ic.rr(30, 36, 40, 54, 1), ic.circ(50, 38, 20)))
        ic.fill(arch, Grad(0x8FA67E, 0x56704E, 100), .55)
    ic.raised(ic.rr(30, 72, 40, 12, 3), Grad(0xC9B48A, 0x806A48, 100))
    gold = Grad(0xFFE88E, 0xC9801A, 100)
    body = add(ic.rr(37, 44, 26, 30, 8), ic.circ(50, 35, 12.5), ic.poly([(36, 30), (50, 13), (64, 30)]))
    ic.raised(body, gold)
    ic.fill(ic.line([(38, 50), (30, 60)], 6), gold)
    ic.fill(ic.line([(62, 50), (70, 60)], 6), gold)
    if not ic.small:
        ic.fill(ic.circ(45, 35, 2.6), 0x1FA2DE)
        ic.fill(ic.circ(55, 35, 2.6), 0x1FA2DE)
        ic.fill(ic.circ(50, 57, 4.2), 0xD8283C)
        ic.fill(ic.circ(42, 24, 2.2), 0xFFFFFF, .8)


@icon('undervault', 0x6A5444, 0x2A1E16)
def undervault(ic):
    # le couloir d'Undervault en perspective : deux murs de pierre, une porte qui luit au fond, une torche
    ic.fill(ic.poly([(16, 16), (38, 34), (62, 34), (84, 16)]), Grad(0x3A322C, 0x5A4E44, 90))
    ic.fill(ic.poly([(16, 84), (38, 66), (62, 66), (84, 84)]), Grad(0x6A5E52, 0x3E342C, 90))
    ic.raised(ic.poly([(16, 16), (38, 34), (38, 66), (16, 84)]), Grad(0xA89C8C, 0x6E6458, 0), sh=False)
    ic.raised(ic.poly([(84, 16), (62, 34), (62, 66), (84, 84)]), Grad(0x6E6458, 0x948878, 0), sh=False)
    ic.fill(ic.rr(38, 34, 24, 32, 1), 0x1C1612)
    ic.fill(ic.rr(43, 40, 14, 26, 1), Rad(0xFFE6A0, 0xD8742A, .5, .7, .8))
    if not ic.small:
        for y in (42, 54):                      # les joints des pierres
            ic.fill(ic.line([(17, y + 6), (37, y - 2)], 1.4), 0x4A4038, .7)
            ic.fill(ic.line([(83, y + 6), (63, y - 2)], 1.4), 0x4A4038, .7)
    ic.fill(ic.line([(26, 52), (26, 64)], 3.4), 0x6A4424)
    ic.fill(ic.circ(26, 46, 9), Rad(0xFFD070, 0xFF8A20, .5, .5, .6), .35)
    ic.raised(add(ic.circ(26, 48, 4.4), ic.poly([(21.8, 47), (26, 36), (30.2, 47)])), Rad(0xFFF2B0, 0xF06A10, .5, .7, .8), sh=False)


@icon('morpho', 0x8E6CF0, 0x4A2FA8)
def morpho(ic):
    # la créature de Morpho : une boule ronde aux grands yeux, deux petites cornes, sortie de sa coquille
    body = Grad(0x9BE36A, 0x3E9E45, 100)
    if not ic.small:
        for x, y, r in ((24, 22, 1.6), (78, 18, 1.3), (84, 40, 1.1), (18, 46, 1.0)):
            ic.fill(ic.circ(x, y, r), 0xFFF2B0, .9)
        ic.fill(ic.line([(36, 18), (42, 30)], 7), Grad(0xFFF1C8, 0xE6B85A, 100))
        ic.fill(ic.line([(64, 18), (58, 30)], 7), Grad(0xFFF1C8, 0xE6B85A, 100))
    ic.raised(add(ic.ell(50, 54, 30, 27), ic.ell(50, 74, 24, 12)), body)
    # la coquille, en bas
    shell = sub(ic.ell(50, 80, 32, 14), ic.poly([(14, 66), (26, 74), (34, 66), (44, 75), (54, 66), (64, 75), (74, 66), (86, 74), (86, 60), (14, 60)]))
    ic.raised(shell, Grad(0xFFFDF6, 0xE4DCCB, 100))
    if not ic.small:
        ic.fill(ic.circ(36, 84, 2.8), 0xF07AA8)
        ic.fill(ic.circ(64, 85, 2.4), 0x5FB6F0)
    for x in (39, 61):
        ic.fill(ic.circ(x, 50, 10.5), 0xFFFFFF)
        ic.fill(ic.circ(x + 1.2, 51.5, 6.4), 0x3A2A6A)
        ic.fill(ic.circ(x - 1.6, 47.8, 2.4), 0xFFFFFF)
    if not ic.small:
        ic.fill(ic.circ(29, 62, 4), 0xFF8FA8, .55)
        ic.fill(ic.circ(71, 62, 4), 0xFF8FA8, .55)
        ic.fill(ic.arc(50, 61, 6, 20, 160, 2.4), 0x2E4A22)


@icon('parkingjam', 0x6F7680, 0x40464F)
def parkingjam(ic):
    # le parking vu de haut : des places, trois voitures, une qui sort
    for i in range(4):
        ic.fill(ic.rr(16 + i * 21, 14, 2.6, 30, 1.2), 0xFFFFFF, .45)
        ic.fill(ic.rr(16 + i * 21, 58, 2.6, 30, 1.2), 0xFFFFFF, .45)

    def car(x, y, w, h, c):
        body = ic.rr(x, y, w, h, 5.5)
        ic.raised(body, Grad(light(c, .15), dark(c, .12), 100))
        if not ic.small:
            ic.fill(ic.rr(x + 3, y + h * .22, w - 6, h * .2, 2.4), 0xBFE3FF, .9)
            ic.fill(ic.rr(x + 3, y + h * .64, w - 6, h * .13, 2.4), 0xBFE3FF, .75)
    car(21, 16, 14, 27, 0xE8452C)
    car(42, 60, 14, 27, 0x2F8FE8)
    ic.push(0, 0, 1, 90, (70, 51))
    car(63, 36, 14, 30, 0xF5B83D)
    ic.pop()


@icon('invaders', 0x1A2150, 0x070A22)
def invaders(ic):
    pat = ['..X.....X..', '...X...X...', '..XXXXXXX..', '.XX.XXX.XX.', 'XXXXXXXXXXX', 'X.XXXXXXX.X', 'X.X.....X.X', '...XX.XX...']
    s = 6.2
    x0 = 50 - 5.5 * s
    y0 = 25
    m = ic.many([ic.rr_pts(x0 + x * s - .05, y0 + y * s - .05, s + .1, s + .1, 0) for y, r in enumerate(pat) for x, v in enumerate(r) if v == 'X'])
    ic.shadow(m, .1, 3, .8, dx=0, color=0x4DFF8F)
    ic.fill(m, Grad(0xA9FFC2, 0x34E07F, 100))
    if not ic.small:
        ic.fill(ic.rr(47.6, 78, 4.8, 8, 2), 0xFFD84D)


@icon('pinball', 0xEC4FD0, 0x6425C4)
def pinball(ic):
    for x, y, r, c in ((35, 32, 10.5, 0xFFD84D), (66, 28, 8.5, 0x6FE0FF), (55, 49, 9, 0xFF7A85)):
        ic.raised(ic.circ(x, y, r), Grad(light(c, .3), dark(c, .1), 100))
        ic.fill(ic.circ(x, y, r * .45), 0xFFFFFF, .8)
    ic.raised(ic.line([(17, 67), (43, 81)], 7), WHITE)
    ic.raised(ic.line([(83, 67), (57, 81)], 7), WHITE)
    b = ic.circ(36, 58, 8)
    ic.shadow(b)
    ic.fill(b, Rad(0xFFFFFF, 0x7B8798, .34, .3, .8))


@icon('pipes', 0x24406E, 0x0E1C3C)
def pipes(ic):
    c = 0xE8924A
    p = [(-4, 34), (36, 34), (36, 66), (64, 66), (64, 34), (104, 34)]
    w = 21
    ic.shadow(ic.line(p, w, 'butt'), 1.6, 1.8, .45)
    for k, col in ((1, dark(c, .42)), (.78, dark(c, .1)), (.52, c), (.26, light(c, .4))):
        ic.push(-w * .12 * (1 - k), -w * .16 * (1 - k))
        ic.fill(ic.line(p, w * k, 'butt'), col)
        ic.pop()
    for x, y, v in ((22, 34, 1), (50, 66, 0), (78, 34, 1)):
        q = ic.rr(x - 3.6, y - w * .62, 7.2, w * 1.24, 1.8) if v else ic.rr(x - 3.6, y - w * .62, 7.2, w * 1.24, 1.8)
        ic.raised(q, Grad(0xFFF1D0, 0xC98A3C, 100), sh=False, rim=.5, dk=.3, e=.5)


@icon('same', 0x7C4FE0, 0x34208E)
def same(ic):
    g = ['RRBY', 'GRBY', 'GGPP', 'YGPB']
    cc = {'R': 0xF0475C, 'B': 0x3B8DF0, 'Y': 0xFFC93D, 'G': 0x3CCB7F, 'P': 0xF06AD0}
    s = 18.2
    for y, r in enumerate(g):
        for x, v in enumerate(r):
            c = cc[v]
            cx, cy = 22.7 + x * s, 22.7 + y * s
            m = ic.circ(cx, cy, 8.4)
            ic.fill(m, Rad(light(c, .55), dark(c, .12), .34, .28, .9))


@icon('bubbles', 0x3FA0F0, 0x1C3A8C)
def bubbles(ic):
    # une grappe accrochee en haut, une bulle qui monte, ses pointilles
    cc = {'R': 0xF04860, 'B': 0x3C8CF0, 'Y': 0xFFC83C, 'G': 0x3CCC7C, 'P': 0xA860F0}
    r, s = 8.6, 18.4
    rows = [(27, 22.4, 'RRBY'), (43, 31.6, 'GBY')]
    for y, x0, cols in rows:
        for i, v in enumerate(cols):
            c = cc[v]
            m = ic.circ(x0 + i * s, y, r)
            ic.shadow(m, 1, 1.2, .25)
            ic.fill(m, Rad(light(c, .55), dark(c, .12), .34, .28, .9))
    if not ic.small:
        for x, y, k in ((54, 91, 2.2), (51, 84, 2.5), (48, 77, 2.8)):
            ic.fill(ic.circ(x, y, k), 0xFFFFFF, .85)
    c = cc['G']
    m = ic.circ(44, 65, 9.4)
    ic.shadow(m)
    ic.fill(m, Rad(light(c, .55), dark(c, .12), .34, .28, .9))
    ic.fill(ic.circ(41, 62, 2.6), 0xFFFFFF, .7)


@icon('snake', 0x53C46B, 0x167A4C)
def snake(ic):
    pts = []
    for i in range(121):
        t = i / 120
        pts.append((24 + 56 * t, 52 + 21 * math.sin(t * math.pi * 2.0 + .25) * (1 - .15 * t)))
    c = Grad(0xFFF3A8, 0xF5B83D, 100)
    ic.shadow(ic.line(pts, 15))
    ic.fill(ic.line(pts, 15), c)
    if not ic.small:
        for k in range(8, 118, 14):
            x, y = pts[k]
            ic.fill(ic.circ(x, y, 3.6), 0xD9822B, .85)
    hx, hy = pts[0]
    ic.raised(ic.ell(hx, hy, 12.5, 11.5), c, sh=False)
    ic.fill(ic.circ(hx + 2, hy - 4.5, 3.6), 0xFFFFFF)
    ic.fill(ic.circ(hx + 2.8, hy - 4.5, 2), 0x1E2632)
    ic.fill(ic.line([(hx - 11, hy + 2), (hx - 17, hy + 3), (hx - 20, hy + 1)], 2.4), 0xE8344A)


@icon('solitaire', 0x3DB86A, 0x0D6E43)
def solitaire(ic):
    card(ic, 19, 22, 40, 56, -16, diamond, 0xE03A3E)
    card(ic, 33, 21, 40, 56, 4, spade, 0x1E2632)


@icon('targets', 0x35C4C0, 0x0E7890, free=True)
def targets(ic):
    """La cible en objet : ses anneaux, son épaisseur, une fléchette plantée."""
    obj(ic, ic.circ(48, 50, 40), 0xFFFFFF, 0x9A9996, 5)
    for r, c in ((32, 0xE01B24), (24, 0xFFFFFF), (16, 0xE01B24), (8, 0xFFFFFF)):
        ic.fill(ic.circ(48, 50, r), c)
    ic.shadow(ic.line([(48, 50), (84, 14)], 3), dy=1.0, blur=.6, op=.25, dx=0)
    ic.fill(ic.line([(48, 50), (82, 16)], 3.2), 0xF5C211)
    ic.fill(ic.poly([(80, 10), (91, 10), (89, 19), (78, 21)]), 0x3584E4)


@icon('tetris', 0x2B2F52, 0x12142E)
def tetris(ic):
    s = 15
    x0, y0 = 20, 19
    t = {(0, 3): 0xF5C33D, (1, 3): 0xF5C33D, (0, 2): 0xF5C33D, (1, 2): 0xF5C33D,
         (2, 3): 0xE8344A, (3, 3): 0xE8344A, (3, 2): 0xE8344A, (3, 1): 0xE8344A,
         (2, 2): 0x4FB7F5, (2, 1): 0x4FB7F5, (2, 0): 0x4FB7F5,
         (1, 1): 0x3CCB7F, (0, 1): 0x3CCB7F, (1, 0): 0x3CCB7F}
    for (x, y), c in t.items():
        block(ic, x0 + x * s, y0 + y * s, s - .6, c)


# --- paquets (la liste de Logiciels : ils n'ont pas de dossier d'application) ---------------------------------------
def _gem(ic):
    welcome(ic)


def _folder_of(ic, sym):
    back = add(ic.rr(15, 25, 32, 16, 5), ic.rr(15, 31, 70, 44, 5))
    ic.raised(back, Grad(0xE2E8F0, 0xB4BFCD, 100), rim=.3)
    front = ic.soften(ic.poly([(14, 40), (86, 40), (84, 77), (16, 77)]), 1.6)
    ic.raised(front, Grad(0xFFFFFF, 0xDDE4EE, 100), rim=.6)
    sym(ic)


def _note_sym(ic):
    ic.fill(add(ic.ell(44, 66, 7, 5.4), ic.ell(62, 62, 7, 5.4), ic.poly([(49, 66), (49, 47), (68, 42), (68, 62), (65, 62), (65, 48), (52, 51.6), (52, 66)])), 0xD24BE8)


def _code_sym(ic):
    ic.fill(add(ic.line([(42, 51), (34, 58), (42, 65)], 3.6), ic.line([(58, 51), (66, 58), (58, 65)], 3.6)), 0x2E6FE0)


def _doc_sym(ic):
    ic.fill(add(ic.rr(34, 50, 32, 3.8, 1.9), ic.rr(34, 58, 32, 3.8, 1.9), ic.rr(34, 66, 20, 3.8, 1.9)), 0x5B6A80)


@icon('armpi', 0x4A5468, 0x1E2330)
def armpi(ic):
    _gem(ic)


@icon('pi-firmware', 0x2FA36B, 0x0E5A48)
def pi_firmware(ic):
    for i in range(5):
        c = 22 + i * 14
        ic.fill(ic.rr(c - 2.2, 13, 4.4, 74, 1), Grad(0xFFE9A0, 0xD9A02C, 90))
        ic.fill(ic.rr(13, c - 2.2, 74, 4.4, 1), Grad(0xFFE9A0, 0xD9A02C, 0))
    ic.raised(ic.rr(21, 21, 58, 58, 6), Grad(0x3A4252, 0x1A1E28, 100), rim=.3)
    ic.fill(ic.rr(33, 33, 34, 34, 3), Grad(0x566076, 0x3A4252, 100))
    ic.fill(ic.circ(29, 29, 2.6), 0xC9D2DE)


@icon('soundfonts', 0x38C7C0, 0x7B4DF0)
def soundfonts(ic):
    p = [(16 + i * 68 / 80, 50 - 26 * math.sin(i / 80 * math.pi * 3) * math.sin(i / 80 * math.pi)) for i in range(81)]
    ic.raised(ic.line(p, 7), WHITE)


@icon('korin-srcs', 0x56657C, 0x263044)
def armpi_src(ic):
    ic.raised(add(ic.line([(36, 32), (17, 50), (36, 68)], 8), ic.line([(64, 32), (83, 50), (64, 68)], 8)), WHITE)
    ic.raised(ic.line([(56, 26), (44, 74)], 7), Grad(0xFFE08A, 0xF6B73C, 100))


@icon('gcc', 0x4C6AD8, 0x1E2F8E)
def gcc(ic):
    g = sub(ic.gear(50, 50, 37, 28, 10), ic.circ(50, 50, 22))
    ic.raised(g, Grad(0xFFE9B0, 0xF0B040, 110), rim=.5, dk=.2)
    ic.raised(ic.arc(50, 50, 11.5, 45, 315, 6.6), WHITE)


@icon('basic-samples', 0x2E5BE8, 0x0B1E96)
def basic_samples(ic):
    _folder_of(ic, _code_sym)


@icon('fmtracker-samples', 0x2C9DB0, 0x115F7A)
def fmtracker_samples(ic):
    _folder_of(ic, _note_sym)


@icon('koton-samples', 0xD24BE8, 0x4B23B8)
def koton_samples(ic):
    _folder_of(ic, _note_sym)


@icon('home-samples', 0x3CC1F2, 0x0C79C8)
def home_samples(ic):
    _folder_of(ic, _doc_sym)


def _flask(ic, c):
    m = ic.soften(ic.poly([(41, 15), (59, 15), (59, 40), (80, 78), (76, 85), (24, 85), (20, 78), (41, 40)]), 1.2)
    ic.raised(m, Grad(0xFFFFFF, 0xDDE4EE, 100))
    ic.fill(inter(m, ic.poly([(0, 58), (100, 58), (100, 100), (0, 100)])), Grad(light(c, .25), c, 100))
    ic.raised(ic.rr(36, 12, 28, 7, 3), Grad(0xFFFFFF, 0xC9D2DE, 100), sh=False)
    if not ic.small:
        ic.fill(ic.circ(45, 70, 3.2), 0xFFFFFF, .7)
        ic.fill(ic.circ(56, 76, 2.2), 0xFFFFFF, .7)


@icon('webkit-tests', 0x39B8FF, 0x0E58D2)
def webkit_tests(ic):
    _flask(ic, 0x2E8BF0)


@icon('system-tests', 0x7E8A9C, 0x434C5C)
def system_tests(ic):
    _flask(ic, 0x35C088)


# --- glyphes des boutons systeme ------------------------------------------------------------------------------------
# Pas de tuile : une silhouette blanche sur toute la case, le kit n'en garde que l'alpha et la colorie au dessin avec
# un jeton du theme (ui_glyph). ic.small : tailles <= GLYPH_SMALL_MAX, traits plus gras.
def glyph(name):
    def deco(f):
        GLYPHS[name] = f
        return f
    return deco


# Les quatre boutons de droite du panel (et leurs reprises : dock, accueil, connexion) : un jeu au trait, sur la grille
# de 24 des glyphes d'outils, du meme trait (strokes : 1,5 px environ a 18 px), coins et bouts ronds (17/11/2026).
def _w(ic):
    return 8.6 if ic.small else 7


@glyph('power')
def g_power(ic):
    u = 100 / 24
    w = _w(ic)
    ic.fill(add(ic.arc(12 * u, 13 * u, 8 * u, -55, 235, w), ic.line([(12 * u, 3 * u), (12 * u, 11 * u)], w)))


@glyph('gear')
def g_gear(ic):
    # le contour d une roue a six dents larges et arrondies, et son moyeu : au trait
    u = 100 / 24
    w = _w(ic)
    cx = cy = 12 * u
    r, rb, teeth = 10 * u, 7.4 * u, 6
    top, bot = .36, .60
    p = []
    st = 360 / teeth
    for i in range(teeth):
        a = i * st - 90 + st / 2
        for da, q in ((-bot / 2, rb), (-top / 2, r), (top / 2, r), (bot / 2, rb)):
            t = math.radians(a + da * st)
            p.append((cx + q * math.cos(t), cy + q * math.sin(t)))
        for k in range(1, 6):
            t = math.radians(a + bot / 2 * st + (1 - bot) * st * k / 6)
            p.append((cx + rb * math.cos(t), cy + rb * math.sin(t)))
    p.append(p[0])
    ic.fill(add(ic.line(p, w), ic.ring(cx, cy, 3 * u, w)))


@glyph('lock')
def g_lock(ic):
    w = 13 if ic.small else 11
    arc = ic.arc(50, 30, 21, 180, 360, w, 'butt')
    legs = add(ic.rr(29 - w / 2, 30, w, 20, 0), ic.rr(71 - w / 2, 30, w, 20, 0))
    body = ic.rr(14, 42, 72, 53, 12)
    hole = add(ic.circ(50, 63, 8), ic.rr(46, 63, 8, 16, 2))
    ic.fill(add(arc, legs, sub(body, hole)))


@glyph('apps')
def g_apps(ic):
    a = 25
    for y in range(3):
        for x in range(3):
            ic.fill(ic.rr(1.5 + x * 36, 1.5 + y * 36, a, a, 7.5))


@glyph('pill')
def g_pill(ic):
    ic.fill(ic.poly(ic.tile_pts()))


@glyph('clipboard')
def g_clipboard(ic):
    # la planche (son bord du haut s'efface sous la pince), la pince, deux lignes de texte
    u = 100 / 24
    w = _w(ic)

    def outline(x, y, l, h, r):
        return sub(ic.rr((x - w / 2 / u) * u, (y - w / 2 / u) * u, l * u + w, h * u + w, r * u + w / 2),
                   ic.rr((x + w / 2 / u) * u, (y + w / 2 / u) * u, l * u - w, h * u - w, max(0, r * u - w / 2)))
    board = sub(outline(5, 4.5, 14, 17, 2.5), ic.rr(8 * u - w, 2 * u, 8 * u + 2 * w, 5.5 * u))
    clip = outline(8.5, 2.5, 7, 4, 1.5)
    lines = add(ic.line([(9 * u, 12 * u), (15 * u, 12 * u)], w), ic.line([(9 * u, 16 * u), (13 * u, 16 * u)], w))
    ic.fill(add(board, clip, lines))

# --- les glyphes d'outils : barres d'outils de toutes les apps (table uk_tool_map de uikit_tabs.inc), au trait, sur une
# grille de 24 comme le reste : l ligne, L ligne fermee, r contour arrondi x y l h rayon, c cercle, C disque, a arc
TOOLS = {
    # WebStudio (23/12/2026)
    'stop': [('r', 6, 6, 12, 12, 1.5)],
    'restart': [('l', (19.5, 12), (18.2, 16.2), (14.6, 19), (10.3, 19.3), (6.4, 17.2), (4.5, 13.2), (5, 8.8), (7.8, 5.6), (12, 4.5), (16.2, 5.8), (19, 9)), ('l', (19.5, 4), (19.5, 9.3), (14.2, 9.3))],
    'terminal': [('r', 3, 4.5, 18, 15, 2), ('l', (7, 9), (10, 12), (7, 15)), ('l', (12.5, 15), (17, 15))],
    'branch': [('c', 7, 5.5, 2.3), ('c', 7, 18.5, 2.3), ('c', 17, 8.5, 2.3), ('l', (7, 7.8), (7, 16.2)), ('l', (17, 10.8), (16.2, 13), (13.5, 14), (7.8, 14.8))],
    'file': [('L', (6, 3), (14, 3), (19, 8), (19, 21), (6, 21)), ('l', (14, 3), (14, 8), (19, 8))],
    'code': [('l', (8, 7), (3, 12), (8, 17)), ('l', (16, 7), (21, 12), (16, 17)), ('l', (13.5, 5), (10.5, 19))],
    'database': [('l', (4.5, 6), (6.5, 4), (12, 3), (17.5, 4), (19.5, 6), (17.5, 8), (12, 9), (6.5, 8), (4.5, 6)), ('l', (4.5, 6), (4.5, 18), (6.5, 20), (12, 21), (17.5, 20), (19.5, 18), (19.5, 6)), ('l', (4.5, 12), (6.5, 14), (12, 15), (17.5, 14), (19.5, 12))],
    'server': [('r', 3.5, 4, 17, 7, 1.5), ('r', 3.5, 13, 17, 7, 1.5), ('l', (7, 7.5), (7.5, 7.5)), ('l', (7, 16.5), (7.5, 16.5)), ('l', (11, 7.5), (17, 7.5)), ('l', (11, 16.5), (17, 16.5))],
    'new': [('L', (6, 3), (14, 3), (19, 8), (19, 21), (6, 21)), ('l', (14, 3), (14, 8), (19, 8)), ('l', (12.5, 11), (12.5, 17)), ('l', (9.5, 14), (15.5, 14))],
    'open': [('l', (3, 18.5), (3, 6.5), (9.5, 6.5), (11.5, 9), (19, 9), (19, 11.5)), ('L', (3, 18.5), (6.5, 11.5), (21.5, 11.5), (18, 18.5))],
    'save': [('L', (4, 4), (16, 4), (20, 8), (20, 20), (4, 20)), ('l', (8, 20), (8, 13.5), (16, 13.5), (16, 20)), ('l', (8, 4), (8, 8.5), (14, 8.5))],
    'undo': [('l', (9, 4), (4, 9), (9, 14)), ('l', (4, 9), (15, 9), (20, 14), (15, 19), (9, 19))],
    'redo': [('l', (15, 4), (20, 9), (15, 14)), ('l', (20, 9), (9, 9), (4, 14), (9, 19), (15, 19))],
    'copy': [('r', 8.5, 8.5, 12, 12, 2), ('l', (15.5, 4.5), (5.5, 4.5), (3.5, 6.5), (3.5, 15.5))],
    'cut': [('c', 6.5, 18, 2.8), ('c', 17.5, 18, 2.8), ('l', (8, 15.5), (18, 3.5)), ('l', (16, 15.5), (6, 3.5))],
    'paste': [('r', 5, 4.5, 14, 16.5, 2), ('r', 9, 3, 6, 3.5, 1), ('l', (9, 12), (15, 12)), ('l', (9, 16), (15, 16))],
    'find': [('c', 10.5, 10.5, 6.5), ('l', (15.5, 15.5), (21, 21))],
    'table': [('r', 3.5, 4.5, 17, 15, 1.5), ('l', (3.5, 9.5), (20.5, 9.5)), ('l', (3.5, 14.5), (20.5, 14.5)), ('l', (12, 4.5), (12, 19.5))],
    'image': [('r', 3.5, 4.5, 17, 15, 2), ('C', 8.5, 9.5, 1.4), ('l', (3.5, 16.5), (9, 11.5), (14, 16), (17, 13.5), (20.5, 16.5))],
    'minus': [('l', (5, 12), (19, 12))],
    'plus': [('l', (12, 5), (12, 19)), ('l', (5, 12), (19, 12))],
    'cross': [('l', (6, 6), (18, 18)), ('l', (18, 6), (6, 18))],
    'check': [('l', (5, 12.5), (10, 17.5), (19, 7))],
    'alignl': [('l', (4, 6), (20, 6)), ('l', (4, 10.5), (14, 10.5)), ('l', (4, 15), (20, 15)), ('l', (4, 19.5), (14, 19.5))],
    'alignc': [('l', (4, 6), (20, 6)), ('l', (7, 10.5), (17, 10.5)), ('l', (4, 15), (20, 15)), ('l', (7, 19.5), (17, 19.5))],
    'alignr': [('l', (4, 6), (20, 6)), ('l', (10, 10.5), (20, 10.5)), ('l', (4, 15), (20, 15)), ('l', (10, 19.5), (20, 19.5))],
    'alignj': [('l', (4, 6), (20, 6)), ('l', (4, 10.5), (20, 10.5)), ('l', (4, 15), (20, 15)), ('l', (4, 19.5), (20, 19.5))],
    'bullets': [('l', (9, 6), (21, 6)), ('l', (9, 12), (21, 12)), ('l', (9, 18), (21, 18)), ('C', 4.5, 6, 1.5), ('C', 4.5, 12, 1.5), ('C', 4.5, 18, 1.5)],
    'pagebreak': [('l', (5, 3), (5, 8), (19, 8), (19, 3)), ('l', (5, 21), (5, 16), (19, 16), (19, 21)), ('l', (3, 12), (6, 12)), ('l', (9, 12), (15, 12)), ('l', (18, 12), (21, 12))],
    'up': [('l', (12, 20), (12, 4)), ('l', (6, 10), (12, 4), (18, 10))],
    'down': [('l', (12, 4), (12, 20)), ('l', (6, 14), (12, 20), (18, 14))],
    'left': [('l', (20, 12), (4, 12)), ('l', (10, 6), (4, 12), (10, 18))],
    'right': [('l', (4, 12), (20, 12)), ('l', (14, 6), (20, 12), (14, 18))],
    # l'écran de connexion (docs/DESIGN-CONNEXION.md) : montrer le mot de passe, clavier, accessibilité, réseau, compte
    'eye': [('L', (2, 12), (6, 7.5), (12, 5.5), (18, 7.5), (22, 12), (18, 16.5), (12, 18.5), (6, 16.5)), ('c', 12, 12, 3)],
    'keyboard': [('r', 2.5, 6, 19, 12, 2), ('l', (6, 10), (7, 10)), ('l', (10, 10), (11, 10)), ('l', (14, 10), (15, 10)),
                 ('l', (18, 10), (18.5, 10)), ('l', (8, 14), (16, 14))],
    'access': [('c', 12, 12, 9.5), ('C', 12, 7.5, 1.5), ('l', (7.5, 10.5), (16.5, 10.5)), ('l', (12, 10.5), (12, 14)),
               ('l', (9.5, 18), (12, 14), (14.5, 18))],
    'network': [('r', 9, 3, 6, 5, 1), ('r', 3, 16, 6, 5, 1), ('r', 15, 16, 6, 5, 1), ('l', (12, 8), (12, 12)),
                ('l', (6, 16), (6, 12), (18, 12), (18, 16))],
    'person': [('c', 12, 8, 4), ('l', (4.5, 21), (5.5, 17.5), (9, 15), (15, 15), (18.5, 17.5), (19.5, 21))],
    'arrow': [('l', (5, 19), (19, 5)), ('l', (9, 5), (19, 5), (19, 15))],
    'filter': [('L', (3.5, 5), (20.5, 5), (14, 13), (14, 20), (10, 18), (10, 13))],
    'chart': [('c', 12, 12, 9), ('l', (12, 3), (12, 12), (20, 15))],
    'wrap': [('l', (3, 6), (21, 6)), ('l', (3, 12), (18, 12), (20.5, 14.5), (18, 17), (11, 17)), ('l', (14, 14), (11, 17), (14, 20)), ('l', (3, 18), (7, 18))],
    'merge': [('r', 3, 5, 18, 14, 1.5), ('l', (6.5, 12), (10.5, 12)), ('l', (8.5, 9.5), (11, 12), (8.5, 14.5)), ('l', (17.5, 12), (13.5, 12)), ('l', (15.5, 9.5), (13, 12), (15.5, 14.5))],
    'freeze': [('r', 3.5, 4, 17, 16, 1.5), ('l', (3.5, 9), (20.5, 9)), ('l', (9, 4), (9, 20))],
    'layout': [('r', 3.5, 4.5, 17, 15, 1.5), ('l', (9.5, 4.5), (9.5, 19.5)), ('l', (9.5, 11), (20.5, 11))],
    'shape': [('L', (12, 3.5), (20.5, 12), (12, 20.5), (3.5, 12))],
    'spacing': [('l', (10, 6), (21, 6)), ('l', (10, 12), (21, 12)), ('l', (10, 18), (21, 18)), ('l', (5, 4), (5, 20)), ('l', (2.5, 6.5), (5, 4), (7.5, 6.5)), ('l', (2.5, 17.5), (5, 20), (7.5, 17.5))],
    'front': [('r', 3.5, 3.5, 12, 12, 2), ('l', (20.5, 9), (20.5, 20.5), (9, 20.5))],
    'back': [('r', 8.5, 8.5, 12, 12, 2), ('l', (3.5, 15), (3.5, 3.5), (15, 3.5))],
    'play': [('L', (7, 4.5), (19.5, 12), (7, 19.5))],
    'trash': [('l', (4, 7), (20, 7)), ('l', (9, 7), (9, 4), (15, 4), (15, 7)), ('L', (6, 7), (7, 21), (17, 21), (18, 7)), ('l', (10, 11), (10, 17)), ('l', (14, 11), (14, 17))],
    # le ruban de la suite bureautique (src/lib/ribbon, 17/12/2026) : les grands boutons a 32 px ; « -a » : la part
    # dessinee dans l'accent, par-dessus (ribbon.h, « glyph-tb-x|glyph-tb-x-a »)
    'painter': [('r', 4, 3, 13, 6, 1.5), ('l', (17, 6), (20, 6), (20, 11), (12, 11), (12, 14)), ('r', 10.5, 14, 3, 7, 1)],
    'numbers': [('l', (10, 6), (21, 6)), ('l', (10, 12), (21, 12)), ('l', (10, 18), (21, 18)), ('l', (4, 4), (5.5, 3), (5.5, 8)),
                ('l', (3.5, 10.5), (4.5, 10), (6, 10), (6.5, 11), (3.5, 14), (6.5, 14)), ('l', (3.5, 16.5), (6.5, 16.5), (5, 18), (6.5, 19), (6, 20.5), (3.5, 20.5))],
    'indent': [('l', (10, 6), (21, 6)), ('l', (10, 12), (21, 12)), ('l', (10, 18), (21, 18)), ('l', (3, 9), (6, 12), (3, 15))],
    'outdent': [('l', (10, 6), (21, 6)), ('l', (10, 12), (21, 12)), ('l', (10, 18), (21, 18)), ('l', (6, 9), (3, 12), (6, 15))],
    'sortaz': [('l', (7, 4), (7, 20)), ('l', (3.5, 16.5), (7, 20), (10.5, 16.5)), ('l', (13, 5), (16, 5)), ('l', (13, 10), (18, 10)), ('l', (13, 15), (20, 15))],
    'sortza': [('l', (7, 4), (7, 20)), ('l', (3.5, 16.5), (7, 20), (10.5, 16.5)), ('l', (13, 5), (20, 5)), ('l', (13, 10), (18, 10)), ('l', (13, 15), (16, 15))],
    'marks': [('C', 9, 8.5, 4.3), ('l', (9, 4), (18, 4)), ('l', (12, 4), (12, 20)), ('l', (16, 4), (16, 20))],
    'replace': [('r', 3, 3.5, 8, 7, 1.5), ('r', 13, 13.5, 8, 7, 1.5), ('l', (7, 13), (7, 17), (11, 17)), ('l', (9, 15), (11, 17), (9, 19)),
                ('l', (17, 10.5), (17, 6.5), (13, 6.5)), ('l', (15, 4.5), (13, 6.5), (15, 8.5))],
    'select': [('L', (6, 3), (6, 19), (10, 15.5), (13, 21), (15.5, 20), (12.5, 14), (18, 14))],
    'textbox': [('r', 3, 4, 18, 16, 1.5), ('l', (8, 8), (16, 8)), ('l', (12, 8), (12, 16))],
    'header': [('r', 4.5, 3, 15, 18, 1.5), ('l', (8, 13), (16, 13)), ('l', (8, 17), (14, 17))],
    'header-a': [('l', (7.5, 7), (16.5, 7))],
    'footer': [('r', 4.5, 3, 15, 18, 1.5), ('l', (8, 7), (16, 7)), ('l', (8, 11), (14, 11))],
    'footer-a': [('l', (7.5, 17), (16.5, 17))],
    'pagenum': [('r', 4.5, 3, 15, 18, 1.5), ('l', (8, 7), (16, 7))],
    'pagenum-a': [('l', (10, 13), (12, 11.5), (12, 18)), ('l', (10, 18), (14, 18))],
    'datetime': [('r', 3.5, 5, 17, 15, 1.5), ('l', (3.5, 9.5), (20.5, 9.5)), ('l', (8, 3), (8, 7)), ('l', (16, 3), (16, 7)),
                 ('C', 8, 13.5, 1.1), ('C', 12, 13.5, 1.1), ('C', 16, 13.5, 1.1), ('C', 8, 17, 1.1), ('C', 12, 17, 1.1)],
    'braces': [('l', (9, 4), (7, 5), (7, 10), (5, 12), (7, 14), (7, 19), (9, 20)), ('l', (15, 4), (17, 5), (17, 10), (19, 12), (17, 14), (17, 19), (15, 20))],
    'toc': [('l', (4, 5), (20, 5)), ('l', (6, 10), (15, 10)), ('C', 18.5, 10, 0.9), ('l', (6, 15), (15, 15)), ('C', 18.5, 15, 0.9), ('l', (4, 20), (15, 20)), ('C', 18.5, 20, 0.9)],
    'margins': [('r', 4.5, 3, 15, 18, 1.5), ('l', (8.5, 3), (8.5, 21)), ('l', (15.5, 3), (15.5, 21))],
    'orient': [('r', 3, 3, 10, 14, 1.5), ('r', 9, 12, 12, 9, 1.5)],
    'pagesize': [('r', 5, 3, 14, 18, 1.5), ('l', (9, 9), (15, 15)), ('l', (12, 9), (9, 9), (9, 12)), ('l', (15, 12), (15, 15), (12, 15))],
    'columns': [('r', 3.5, 3, 17, 18, 1.5), ('l', (12, 3), (12, 21)), ('l', (6, 7), (9.5, 7)), ('l', (6, 11), (9.5, 11)), ('l', (14.5, 7), (18, 7)), ('l', (14.5, 11), (18, 11))],
    'wordcount': [('l', (4, 6), (12, 6)), ('l', (4, 11), (10, 11)), ('l', (4, 16), (9, 16)), ('r', 13, 11, 8, 10, 1.5), ('l', (15.5, 14.5), (18.5, 14.5)), ('l', (15.5, 17.5), (18.5, 17.5))],
    'zoom': [('c', 10.5, 10.5, 6.5), ('l', (15.5, 15.5), (21, 21)), ('l', (10.5, 7.5), (10.5, 13.5)), ('l', (7.5, 10.5), (13.5, 10.5))],
    'onepage': [('r', 6, 3, 12, 18, 1.5), ('l', (9, 8), (15, 8)), ('l', (9, 12), (15, 12))],
    'pagewidth': [('r', 6, 3, 12, 18, 1.5), ('l', (2, 12), (22, 12)), ('l', (4.5, 9.5), (2, 12), (4.5, 14.5)), ('l', (19.5, 9.5), (22, 12), (19.5, 14.5))],
    'ruler': [('r', 2.5, 8, 19, 8, 1), ('l', (6, 8), (6, 11)), ('l', (10, 8), (10, 12)), ('l', (14, 8), (14, 11)), ('l', (18, 8), (18, 12))],
    'mail': [('r', 3, 5.5, 18, 13, 1.5), ('l', (3.5, 6.5), (12, 13), (20.5, 6.5))],
    'people': [('c', 9, 8, 3.5), ('l', (3, 20), (4, 16), (7, 14), (11, 14), (14, 16), (15, 20)), ('c', 17, 7.5, 2.8), ('l', (16, 13), (19, 13.5), (21, 16), (21.5, 19))],
    'condfmt': [('r', 3.5, 3.5, 17, 17, 1.5), ('l', (3.5, 9.2), (20.5, 9.2)), ('l', (3.5, 14.8), (20.5, 14.8))],
    'condfmt-a': [('l', (6.5, 6.4), (14, 6.4)), ('l', (6.5, 12), (10, 12)), ('l', (6.5, 17.6), (17.5, 17.6))],
    'cellstyle': [('r', 3.5, 5, 17, 14, 1.5), ('l', (8, 15.5), (12, 8), (16, 15.5)), ('l', (9.5, 13), (14.5, 13))],
    'inscells': [('r', 2.5, 2.5, 13, 13, 1.5), ('l', (2.5, 9), (15.5, 9)), ('l', (9, 2.5), (9, 15.5))],
    'inscells-a': [('l', (19, 14), (19, 22)), ('l', (15, 18), (23, 18))],
    'delcells': [('r', 2.5, 2.5, 13, 13, 1.5), ('l', (2.5, 9), (15.5, 9)), ('l', (9, 2.5), (9, 15.5))],
    'delcells-a': [('l', (16, 15), (21.5, 20.5)), ('l', (21.5, 15), (16, 20.5))],
    'cellformat': [('r', 3.5, 3.5, 17, 17, 1.5), ('l', (3.5, 9.5), (20.5, 9.5)), ('l', (9.5, 3.5), (9.5, 20.5)), ('l', (12.5, 15), (18, 15)), ('l', (15.25, 12.25), (15.25, 17.75))],
    'eraser': [('L', (4, 15), (13, 6), (20, 13), (11, 22)), ('l', (8.5, 10.5), (15.5, 17.5)), ('l', (13, 21.5), (21, 21.5))],
    'filldown': [('r', 3.5, 3.5, 17, 17, 1.5), ('l', (12, 7), (12, 17)), ('l', (8, 13), (12, 17), (16, 13))],
    'calc': [('r', 5, 3, 14, 18, 2), ('r', 8, 6, 8, 4, 0.5), ('C', 9, 14, 1.1), ('C', 12, 14, 1.1), ('C', 15, 14, 1.1), ('C', 9, 17.5, 1.1), ('C', 12, 17.5, 1.1), ('C', 15, 17.5, 1.1)],
    'tag': [('L', (3, 3), (12, 3), (21, 12), (12, 21), (3, 12)), ('C', 7.5, 7.5, 1.5)],
    'grid': [('r', 3.5, 3.5, 17, 17, 0), ('l', (3.5, 9.2), (20.5, 9.2)), ('l', (3.5, 14.8), (20.5, 14.8)), ('l', (9.2, 3.5), (9.2, 20.5)), ('l', (14.8, 3.5), (14.8, 20.5))],
    'borders': [('r', 3.5, 3.5, 17, 17, 0), ('l', (12, 3.5), (12, 20.5)), ('l', (3.5, 12), (20.5, 12))],
    'newslide': [('r', 2.5, 4, 15, 11, 1.5), ('l', (5.5, 8), (14.5, 8)), ('l', (5.5, 11.5), (11, 11.5))],
    'newslide-a': [('l', (19, 14), (19, 22)), ('l', (15, 18), (23, 18))],
    'section': [('l', (3, 5), (21, 5)), ('r', 5, 9, 14, 10, 1.5)],
    'theme': [('L', (12, 3), (18, 4.5), (21, 10), (19.5, 15.5), (15, 16), (13.5, 18.5), (11, 21), (5.5, 19.5), (3, 14), (4, 8), (7.5, 4.5)), ('C', 8, 9, 1.3), ('C', 12, 7, 1.3), ('C', 16, 9.5, 1.3)],
    'bucket': [('L', (4, 11), (11, 4), (18, 11), (11, 18)), ('l', (11, 4), (8, 1.5)), ('C', 19.5, 17, 1.8)],
    'transition': [('r', 3, 4, 12, 10, 1.5), ('r', 9, 10, 12, 10, 1.5)],
    'star': [('L', (12, 3), (14.5, 9), (21, 9.5), (16, 13.5), (17.5, 20), (12, 16.5), (6.5, 20), (8, 13.5), (3, 9.5), (9.5, 9))],
    'playslide': [('r', 3, 4, 18, 13, 1.5), ('L', (10, 7.5), (15, 10.5), (10, 13.5)), ('l', (8, 21), (16, 21))],
    'presenter': [('r', 3, 3, 18, 12, 1.5), ('l', (12, 15), (12, 18)), ('l', (7, 21), (17, 21))],
    'notes': [('r', 4.5, 3, 15, 18, 1.5), ('l', (8, 9), (16, 9)), ('l', (8, 13), (16, 13)), ('l', (8, 17), (13, 17))],
    'sorter': [('r', 3, 4, 7.5, 6, 1), ('r', 13.5, 4, 7.5, 6, 1), ('r', 3, 14, 7.5, 6, 1), ('r', 13.5, 14, 7.5, 6, 1)],
    'normal': [('r', 3, 4, 18, 16, 1.5), ('l', (8, 4), (8, 20)), ('r', 11, 7.5, 7, 5, 0.5)],
    'master': [('r', 3, 3, 14, 11, 1.5), ('r', 7, 10, 14, 11, 1.5)],
    'shapes': [('c', 8, 8, 5), ('r', 10, 10, 11, 11, 1)],
    'design': [('L', (4, 20), (4, 15), (15, 4), (20, 9), (9, 20)), ('l', (13, 6), (18, 11))],
    'query': [('r', 3, 4, 12, 15, 1.5), ('l', (6, 9), (12, 9)), ('l', (6, 13), (10, 13)), ('c', 16, 15, 3.5), ('l', (18.5, 17.5), (21.5, 20.5))],
    'form': [('r', 3.5, 3, 17, 18, 1.5), ('l', (7, 8), (10, 8)), ('r', 12, 6.5, 5, 3, 0.5), ('l', (7, 13), (10, 13)), ('r', 12, 11.5, 5, 3, 0.5), ('l', (7, 17.5), (17, 17.5))],
    'report': [('r', 4.5, 3, 15, 18, 1.5), ('l', (8, 7), (16, 7)), ('l', (8, 11), (8, 17)), ('l', (12, 13), (12, 17)), ('l', (16, 9), (16, 17))],
    'relation': [('r', 2.5, 4, 7, 9, 1), ('r', 14.5, 11, 7, 9, 1), ('l', (9.5, 8.5), (12, 8.5), (12, 15.5), (14.5, 15.5))],
    'import': [('l', (3, 14), (3, 20), (21, 20), (21, 14)), ('l', (12, 3), (12, 15)), ('l', (7.5, 10.5), (12, 15), (16.5, 10.5))],
    'export': [('l', (3, 14), (3, 20), (21, 20), (21, 14)), ('l', (12, 15), (12, 3)), ('l', (7.5, 7.5), (12, 3), (16.5, 7.5))],
    'globe': [('c', 12, 12, 9), ('l', (3, 12), (21, 12)), ('L', (12, 3), (15.5, 7.5), (16, 12), (15.5, 16.5), (12, 21), (8.5, 16.5), (8, 12), (8.5, 7.5))],
    'schema': [('r', 2.5, 3, 7, 6, 1), ('r', 14.5, 3, 7, 6, 1), ('r', 8.5, 15, 7, 6, 1), ('l', (6, 9), (6, 12), (18, 12), (18, 9)), ('l', (12, 12), (12, 15))],
    'navpane': [('r', 3, 4, 18, 16, 1.5), ('l', (9, 4), (9, 20)), ('l', (5.5, 8), (6.5, 8)), ('l', (5.5, 11), (6.5, 11))],
    'key': [('c', 7.5, 12, 4), ('l', (11.5, 12), (21, 12), (21, 15.5)), ('l', (17, 12), (17, 15))],
    'addfield': [('r', 3.5, 4, 10, 16, 1.5), ('l', (3.5, 9), (13.5, 9))],
    'addfield-a': [('l', (18.5, 9), (18.5, 17)), ('l', (14.5, 13), (22.5, 13))],
    'print': [('r', 3, 9, 18, 8, 1.5), ('l', (7, 9), (7, 4), (17, 4), (17, 9)), ('l', (7, 14), (7, 20), (17, 20), (17, 14))],
    'info': [('c', 12, 12, 9), ('l', (12, 11), (12, 17)), ('C', 12, 7.5, 1.3)],
    'link': [('r', 2.5, 9, 10, 6, 3), ('r', 11.5, 9, 10, 6, 3)],
    'comment': [('L', (3, 4), (21, 4), (21, 16), (10, 16), (5, 20), (5, 16), (3, 16))],
    'marker': [('L', (14, 3), (20, 9), (12, 17), (6, 11)), ('l', (6, 11), (4.5, 17), (12, 17))],
    'vtop': [('l', (4, 4), (20, 4)), ('l', (12, 8), (12, 20)), ('l', (8, 12), (12, 8), (16, 12))],
    'vmid': [('l', (4, 12), (20, 12)), ('l', (12, 3), (12, 8)), ('l', (12, 16), (12, 21)), ('l', (9.5, 5.5), (12, 8), (14.5, 5.5)), ('l', (9.5, 18.5), (12, 16), (14.5, 18.5))],
    'vbot': [('l', (4, 20), (20, 20)), ('l', (12, 4), (12, 16)), ('l', (8, 12), (12, 16), (16, 12))],
    'clipboard': [('r', 5, 4.5, 14, 16.5, 2), ('r', 9, 3, 6, 3.5, 1)],
    'clipboard-a': [('l', (9, 12), (15, 12)), ('l', (9, 16), (13, 16))],
}


def strokes(ic, spec):
    w = 8.6 if ic.small else 7
    u = 100 / 24
    m = None
    for s in spec:
        k = s[0]
        if k in 'lL':
            p = [(x * u, y * u) for x, y in s[1:]]
            if k == 'L':
                p.append(p[0])
            n = ic.line(p, w)
        elif k == 'c':
            n = ic.ring(s[1] * u, s[2] * u, s[3] * u, w)
        elif k == 'C':
            n = ic.circ(s[1] * u, s[2] * u, s[3] * u)
        else:
            x, y, l, h, r = [v * u for v in s[1:]]
            n = sub(ic.rr(x - w / 2, y - w / 2, l + w, h + w, r + w / 2), ic.rr(x + w / 2, y + w / 2, l - w, h - w, max(0, r - w / 2)))
        m = n if m is None else add(m, n)
    ic.fill(m)


def _tool(name, spec):
    GLYPHS['tb-' + name] = lambda ic: strokes(ic, spec)


glyph('trash')(lambda ic: strokes(ic, [('l', (3.5, 6.5), (20.5, 6.5)), ('l', (9, 6.5), (9, 4.5), (10, 3.5), (14, 3.5), (15, 4.5), (15, 6.5)),
                                       ('l', (5.5, 6.5), (6.5, 19), (8, 20.5), (16, 20.5), (17.5, 19), (18.5, 6.5)),
                                       ('l', (10, 10.5), (10, 16.5)), ('l', (14, 10.5), (14, 16.5))]))

for _n, _s in TOOLS.items():
    _tool(_n, _s)

# --- les dossiers de Fichiers (24/11/2026, demande de l'utilisateur : « le même style que les icônes Adwaita ») ----------
# Les glyphes des dossiers types (glyph-place-*) : à la manière des icônes symboliques d'Adwaita, sur leur grille de 16,
# un trait de 2, coins et bouts ronds, des aplats pour les petits détails (porte, soleil, montagne, objectif). Ils vont
# dans le panneau des accès rapides et, en emblème, sur les dossiers de la vue (src/apps/files/main.c, place_glyph).
# l, L ligne (fermée) ; r contour arrondi x y l h rayon (axe du trait) ; c cercle (axe du trait) ; C disque ; P aplat
# polygone ; R aplat arrondi x y l h rayon
def adw(ic, spec):
    u = 100 / 16
    w = 2 * u
    m = None
    for e in spec:
        k = e[0]
        if k in 'lL':
            q = [(x * u, y * u) for x, y in e[1:]]
            if k == 'L':
                q.append(q[0])
            n = ic.line(q, w)
        elif k == 'c':
            n = ic.ring(e[1] * u, e[2] * u, e[3] * u, w)
        elif k == 'C':
            n = ic.circ(e[1] * u, e[2] * u, e[3] * u)
        elif k == 'P':
            n = ic.poly([(x * u, y * u) for x, y in e[1:]])
        elif k == 'R':
            x, y, l, h, r = [v * u for v in e[1:]]
            n = ic.rr(x, y, l, h, r)
        else:
            x, y, l, h, r = [v * u for v in e[1:]]
            n = sub(ic.rr(x - w / 2, y - w / 2, l + w, h + w, r + w / 2), ic.rr(x + w / 2, y + w / 2, l - w, h - w, max(0, r - w / 2)))
        m = n if m is None else add(m, n)
    ic.fill(m)


def _pencil_square():
    # l'équerre (contour d'un triangle rectangle) et un petit crayon parallèle à son hypoténuse, au-dessus à droite
    # (choix de l'utilisateur du 24/11/2026)
    ax, ay, cx, cy = 2, 4.5, 11.5, 14
    L = math.hypot(cx - ax, cy - ay)
    ux, uy = (cx - ax) / L, (cy - ay) / L
    px, py = uy, -ux
    off, hw, tip, t0, t1 = 4.6, 1.15, 2.3, 0.02, 0.98

    def o(t, d):
        return (ax + ux * t * L + px * (off + d), ay + uy * t * L + py * (off + d))
    s1 = t1 - tip / L
    return [('L', (ax, ay), (2, 14), (cx, cy)), ('L', o(t0, hw), o(s1, hw), o(t1, 0), o(s1, -hw), o(t0, -hw))]


PLACES = {
    'home': [('L', (2, 7.4), (8, 2.2), (14, 7.4), (14, 15), (2, 15)), ('R', 6, 8, 4, 8, 1)],
    'music': [('c', 3.5, 11.5, 2.5), ('c', 11.5, 11.5, 2.5),
              ('l', (6, 11.5), (6, 4), (6.6, 2.6), (8, 2), (12, 2), (13.4, 2.6), (14, 4), (14, 11.5))],
    'pictures': [('r', 2, 2, 12, 12, 2), ('C', 6, 6, 1.1), ('P', (4, 11), (6, 9), (7.5, 10), (9.5, 8), (12, 10.4), (12, 12), (4, 12))],
    'downloads': [('l', (8, 1), (8, 11)), ('l', (4, 8), (8, 12), (12, 8)), ('R', 2, 14, 12, 2, 0)],
    'projects': _pencil_square(),
    'documents': [('L', (3, 2), (9.8, 2), (13, 5.2), (13, 15), (3, 15)), ('l', (10, 2.5), (10, 4.6), (12.5, 4.6))],
    'videos': [('r', 5, 4, 10, 9, 2), ('P', (0, 4), (0.7, 4), (5, 8.5), (0.65, 13), (0, 13))],
    'apps': [('r', 2, 2, 4, 4, 1), ('r', 10, 2, 4, 4, 1), ('r', 2, 10, 4, 4, 1), ('r', 10, 10, 4, 4, 1)],
    'recent': [('c', 8, 8, 6), ('l', (8, 4.5), (8, 8), (10.5, 10))],   # Récents : une horloge
    'drive': [('r', 2, 1.5, 12, 13, 2), ('c', 8, 7, 2.6), ('l', (5.5, 12), (10.5, 12))],   # le volume Système : un disque
    'public': [('C', 12.6, 3.4, 2.4), ('C', 3.4, 8, 2.4), ('C', 12.6, 12.6, 2.4), ('l', (12.6, 3.4), (3.4, 8), (12.6, 12.6))],   # Public : le partage
    'folder': [('L', (1, 2), (6.2, 2), (8, 4), (15, 4), (15, 14), (1, 14)), ('R', 1, 4, 8, 1, 0)],
}

for _n, _s in PLACES.items():
    glyph('place-' + _n)(lambda ic, s=_s: adw(ic, s))


# Le dossier de la vue, à la manière d'Adwaita : deux masques que Fichiers colorie avec l'accent du thème. Le fond
# (folder-back) porte l'onglet, aligné sur le bord gauche ; la face avant (folder-front) redescend à gauche, sous
# l'onglet, par une courbe en S, et monte à droite. Dessinés sur une grille de 128 (x de 12 à 116, y de 12 à 118 : tout
# le carré de l'icône).
def _bez(p0, c1, c2, p3, n=12):
    return [tuple((1 - t) ** 3 * a + 3 * (1 - t) ** 2 * t * b + 3 * (1 - t) * t * t * c + t ** 3 * d
                  for a, b, c, d in zip(p0, c1, c2, p3)) for t in (i / n for i in range(1, n + 1))]


def _corner(p0, k, p3):
    # un coin arrondi de p0 à p3, le coin vrai en k (quart de cercle approché)
    q = .5523
    return _bez(p0, (p0[0] + (k[0] - p0[0]) * q, p0[1] + (k[1] - p0[1]) * q),
                (p3[0] + (k[0] - p3[0]) * q, p3[1] + (k[1] - p3[1]) * q), p3)


def _folder_pts(front):
    if front:
        p = [(66, 32)]
        p += _bez((66, 32), (63.2, 32), (60.8, 33.1), (59, 34.9))
        p += _bez((59, 34.9), (56.7, 37.1), (53.6, 40), (50.3, 40))
        p += [(22, 40)] + _corner((22, 40), (12, 40), (12, 50))
        p += [(12, 106)] + _corner((12, 106), (12, 116), (22, 116))
        p += [(106, 116)] + _corner((106, 116), (116, 116), (116, 106))
        p += [(116, 42)] + _corner((116, 42), (116, 32), (106, 32))
    else:
        p = [(22, 12)] + _corner((22, 12), (12, 12), (12, 22))
        p += [(12, 108)] + _corner((12, 108), (12, 118), (22, 118))
        p += [(106, 118)] + _corner((106, 118), (116, 118), (116, 108))
        p += [(116, 36)] + _corner((116, 36), (116, 24), (104, 24))
        p += [(58, 24)] + _bez((58, 24), (55.5, 24), (53.3, 22.6), (52.2, 20.4))
        p += [(50.7, 17.4)] + _bez((50.7, 17.4), (49, 14.1), (45.7, 12), (42, 12))
    sc = 100 / 106
    return [((x - 12) * sc + (100 - 104 * sc) / 2, (y - 12) * sc) for x, y in p]


glyph('folder-back')(lambda ic: ic.fill(ic.poly(_folder_pts(False))))
glyph('folder-front')(lambda ic: ic.fill(ic.poly(_folder_pts(True))))
