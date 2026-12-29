"""models.py -- les modeles du jeu « Le Pont aux Corbeaux » : personnages de KayKit (CC0), donjon de KayKit, et tout le dehors
(arbres, riviere, ponts, maisons, ruines) fait ici avec le petit modeleur de Korinville (tools/korinville/meshlib.py).

Execute par tools/grimoire/pack.py. Une case vaut 1 ; une piece est posee en y = 0, sa face vers +z (le bas de l'ecran).
Membres (gfxLimb du moteur) : 5 le vent, 30 couvercle, 32 porte, 35 herse, 39 flamme, 46 de qui roule.
"""
import math, random
import numpy as np
from meshlib import *
import rig
from rig import character, held, worn

B, D = .46, .5
ALL = []
R = random.Random(7)
WIND, LID, DOOR, GATE, FLAME, DIE = 5, 30, 32, 35, 39, 46


def new(name, s=1, **k): m = Model(name, **k); m.push(s=s); ALL.append(m); return m
def one(name, k, src, s=D, y=0, **q): m = new(name, ground=q.pop('ground', 1)); m.kit(k, src, (0, y, 0), s, **q); return m

# --- les corps --------------------------------------------------------------------------------------------------------

rig.body('sk', 'Skeleton_Minion')
def body(name, s=B): m = new(name, s, ao=.35); m.ground = 0; m.scale = s; return m
def fix(m): m.piv[0] = [m.scale, 0, 0, 100]
def cast(name, k, src, extra=None, **q):
    m = body(name); character(m, k, src, **q)
    if extra: extra(m)
    fix(m); return m
def head(m): worn(m, 'head')
def beard(m, c='silver'): head(m); m.sphere(0, 1.36, .30, .30, c, 10, 1.15); [m.sphere(a * .13, 1.56, .47, .10, c, 7, .6) for a in (-1, 1)]
def apron(m, c='cream'): worn(m, 'chest'); m.box(0, .42, .33, .52, .62, .05, c, .02)
def ears(m):
    head(m)
    for a in (-1, 1): m.push((a * .40, 1.62, 0), rz=-a * 72, rx=-14); m.pyramid(0, 0, 0, .22, .50, .12, 'goblin'); m.pop()
    m.sphere(0, 1.55, .47, .085, 'goblin', 7)
def straw(m): head(m); m.lathe(0, 0, [(.74, 1.92), (.42, 1.99), (.36, 2.2), (0, 2.26)], 'straw', 14); m.cyl(0, 2.0, 0, .43, .08, 'red', .40, 14)
def crown(m): head(m); m.lathe(0, 0, [(.34, 2.06), (.40, 2.24)], 'gold', 12, True); [m.push(ry=i * 60) and m.pyramid(.37, 2.2, 0, .16, .24, .08, 'gold') and m.pop() for i in range(6)]
def hood(m): head(m); m.lathe(0, 0, [(.60, 1.30), (.58, 1.75), (.40, 2.12), (0, 2.26)], 'night', 12)
cast('knight', 'kn', 'Knight'); cast('mage', 'ma', 'Mage'); cast('barbarian', 'ba', 'Barbarian'); cast('ranger', 'ra', 'Ranger')
cast('rogue', 'ro', 'Rogue'); cast('rogue_hood', 'ro', 'Rogue_Hooded', recolor={(None, 0, 1): 'night', (None, 1, 1): 'dstone'})
cast('priest', 'ma', 'Mage', skip=('Hat',), recolor={(None, 1, 0): 'autumn2', (None, 0, 1): 'plaster', (None, 7, 1): 'gold', (None, 2, 2): 'gold'}); cast('innkeeper', 'ba', 'Barbarian', lambda m: (apron(m), beard(m, 'orange')), skip=('BearHat',))
cast('elder', 'ma', 'Mage', skip=('Hat',), recolor={(None, 1, 0): 'silver', (None, 0, 1): 'moss', (None, 7, 1): 'bark'}); cast('farmer', 'ro', 'Rogue', straw, skip=('Cape',), recolor={(None, 0, 1): 'thatch', (None, 1, 1): 'plank2'}); cast('hunter', 'ra', 'Ranger', skip=('Quiver',), recolor={(None, 0, 1): 'pine2', (None, 1, 0): 'night'})
cast('guard', 'kn', 'Knight', skip=('Cape',)); cast('goblin', 'ro', 'Rogue', ears, skip=('Cape',), recolor={(None, 0, 0): 'goblin', (None, 1, 0): 'goblin', (None, 0, 1): 'autumn2', (None, 1, 1): 'bark'}); cast('goblin_brute', 'ba', 'Barbarian', ears, skip=('BearHat',), recolor={(None, 0, 0): 'goblin', (None, 1, 0): 'moss', (None, 1, 3): 'goblin'})
cast('skeleton', 'sk', 'Skeleton_Minion', bones=True); cast('skeleton_warrior', 'sk', 'Skeleton_Warrior', bones=True)
cast('skeleton_rogue', 'sk', 'Skeleton_Rogue', bones=True); cast('skeleton_mage', 'sk', 'Skeleton_Mage', bones=True); cast('skeleton_king', 'sk', 'Skeleton_Warrior', crown, bones=True)

def hold(name, k, src, side='r', bones=False, extra=None):
    m = body(name); held(m, side, bones)
    if src: m.kit(k, src, (0, 0, 0), 1)
    if extra: extra(m)
    m.pop(); fix(m)
for n, k, src, side in (('h_sword', 'kn', 'sword_1handed', 'r'), ('h_greatsword', 'kn', 'sword_2handed_color', 'r'), ('h_shield', 'kn', 'shield_badge_color', 'l'), ('h_axe', 'ba', 'axe_2handed', 'r'), ('h_handaxe', 'ba', 'axe_1handed', 'r'),
                        ('h_staff', 'ma', 'staff', 'r'), ('h_book', 'ma', 'spellbook_open', 'l'), ('h_dagger', 'ro', 'dagger', 'r'), ('h_bow', 'ra', 'bow_withString', 'l'), ('h_crossbow', 'ro', 'crossbow_1handed', 'r'),
                        ('h_mug', 'ba', 'mug_full', 'r'), ('h_lantern', 't', 'lantern', 'l'), ('h_torch', 't', 'torch', 'l'), ('h_mace', 't', 'mallet', 'r')): hold(n, k, src, side)
for n, src, side in (('hb_axe', 'Skeleton_Axe', 'r'), ('hb_blade', 'Skeleton_Blade', 'r'), ('hb_staff', 'Skeleton_Staff', 'r'), ('hb_crossbow', 'Skeleton_Crossbow', 'r'), ('hb_shield', 'Skeleton_Shield_Large_A', 'l')): hold(n, 'sk', src, side, True)

# --- la vegetation ----------------------------------------------------------------------------------------------------

def blob(m, x, y, z, r, c, sy=.85, seg=9):
    """une touffe de feuillage a facettes, un peu cabossee"""
    n = len(m.V); m.sphere(x, y, z, r, c, seg, sy, rings=6, low=True); V = m.V[n]; c0 = np.array([x, y, z])
    q = V - c0; k = 1 + .10 * np.sin(q[:, 0:1] * 9 / r + x * 7) * np.cos(q[:, 2:3] * 8 / r + z * 5) + .06 * np.sin(q[:, 1:2] * 11 / r); m.V[n] = c0 + q * k
def trunk(m, h, r, c='bark'): m.cyl(0, 0, 0, r * 1.35, h * .25, c, r, 7); m.cyl(0, h * .25, 0, r, h * .75, c, r * .7, 7)
def oak(name, c1, c2, s=1.0, seed=1):
    q = random.Random(seed); m = new(name, s, ao=.9); trunk(m, .75, .11); m.pivot(1, 0, .55, 0, WIND)
    blob(m, 0, 1.18, 0, .52, c1)
    for i in range(5): a = i * 1.257 + q.random() * .5; blob(m, .36 * math.cos(a), .92 + q.random() * .34, .36 * math.sin(a), .27 + q.random() * .10, c2 if i % 2 else c1, .8, 8)
    blob(m, .08, 1.52, .06, .30, c1); m.limb = 0
oak('oak_a', 'foliage', 'foliage2'); oak('oak_b', 'foliage2', 'foliage', 1.18, 5); oak('oak_c', 'autumn', 'autumn2', 1.05, 9)
def pine(name, h, n, c='pine', s=1.0):
    m = new(name, s, ao=.9); trunk(m, .4, .09); m.pivot(1, 0, .4, 0, WIND)
    for i in range(n):
        k = i / n; r = .52 * (1 - k * .72); y = .30 + h * k; m.lathe(0, 0, [(r * .15, y - .02), (r, y), (r * .92, y + .06), (r * .30, y + h / n * 1.35)], c, 9, True, False, True)
    m.limb = 0
pine('pine_a', 1.6, 4); pine('pine_b', 2.0, 5, 'pine2'); pine('pine_c', 1.2, 3, 'pine', .85)
m = new('birch', ao=.9); m.cyl(0, 0, 0, .07, 1.0, 'ivory', .05, 7); [m.box(.045 * math.cos(i * 2.1), .2 + i * .17, .045 * math.sin(i * 2.1), .05, .03, .05, 'dark', 0) for i in range(5)]
m.pivot(1, 0, .7, 0, WIND); [blob(m, *p, c, 1.1, 8) for *p, c in ((0, 1.35, 0, .34, 'limeleaf'), (.2, 1.05, .1, .25, 'foliage2'), (-.2, 1.10, -.05, .26, 'limeleaf'), (.02, 1.68, 0, .22, 'limeleaf'))]; m.limb = 0
m = new('deadtree', ao=.8); m.tube([(0, 0, 0), (.03, .5, 0), (-.05, 1.0, .03), (.05, 1.5, 0)], .08, 'deadwood', 7)
for a, y in ((20, .7), (150, .85), (260, 1.0), (80, 1.2)): c, s_ = math.cos(math.radians(a)), math.sin(math.radians(a)); m.tube([(0, y, 0), (.25 * c, y + .18, .25 * s_), (.38 * c, y + .45, .38 * s_)], .035, 'deadwood', 5); m.tube([(.25 * c, y + .18, .25 * s_), (.45 * c, y + .22, .42 * s_)], .02, 'deadwood', 5)
def bush(name, c1, c2, berry=None):
    m = new(name, ao=.6); [blob(m, x, .17 * s, z, .24 * s, c, .85, 8) for x, z, s, c in ((0, 0, 1.2, c1), (.24, .08, .85, c2), (-.22, .10, .9, c2), (.03, -.2, .9, c1))]
    if berry: [m.sphere(.3 * math.cos(i * 1.1), .16 + .13 * (i % 3), .06 + .27 * math.sin(i * 1.1 + .4), .035, berry, 6) for i in range(9)]
bush('bush_a', 'foliage', 'foliage2'); bush('bush_b', 'foliage2', 'limeleaf', 'berry')
def tuft(name, c, n=9, h=.22, spread=.2):
    m = new(name, ao=.2); q = random.Random(len(name) + n); m.pivot(1, 0, 0, 0, WIND)
    for i in range(n):
        a, r = q.random() * 6.28, q.random() * spread; x, z = r * math.cos(a), r * math.sin(a); hh = h * (.6 + .6 * q.random()); b = q.random() * 3.14; dx, dz = .022 * math.cos(b), .022 * math.sin(b); t = (x + (q.random() - .5) * .12, hh, z + (q.random() - .5) * .12)
        p0, p1 = (x - dx, 0, z - dz), (x + dx, 0, z + dz); m.faces([[p0, p1, t], [p1, p0, t]], c)
    m.limb = 0; return m
tuft('grass', 'grassblade', 12); tuft('grass2', 'grassblade2', 8, .16); m = tuft('reeds', 'reed', 14, .62, .28)
[m.cyl(x, .45, z, .028, .15, 'brown', seg=6) for x, z in ((.05, .1), (-.14, .02), (.16, -.08))]
def flower(name, c):
    m = tuft(name, 'grassblade', 6, .12, .22); q = random.Random(ord(c[0])); m.pivot(1, 0, 0, 0, WIND)
    for i in range(6): a, r = q.random() * 6.28, .06 + q.random() * .2; x, z, h = r * math.cos(a), r * math.sin(a), .12 + q.random() * .08; m.cyl(x, 0, z, .009, h, 'green', seg=4); m.cyl(x, h, z, .045, .02, c, .05, 6); m.sphere(x, h + .02, z, .02, 'yellow', 5)
    m.limb = 0
flower('flower_r', 'red'); flower('flower_y', 'yellow'); flower('flower_w', 'white'); flower('flower_p', 'purple')
m = new('mushrooms', ao=.3); [m.cyl(x, 0, z, .03 * s, .13 * s, 'ivory', seg=7) and m.sphere(x, .12 * s, z, .085 * s, 'red', 9, .75, True) for x, z, s in ((0, 0, 1.3), (.16, .08, .9), (-.12, .12, .7))]
m = new('glowshroom', ao=.3); [m.cyl(x, 0, z, .03 * s, .16 * s, 'ivory', seg=7) and m.sphere(x, .15 * s, z, .09 * s, 'neonb', 9, .7, True) for x, z, s in ((0, 0, 1.5), (.18, .08, 1.0), (-.14, .12, .8))]
m = new('lily', ao=0); [m.cyl(x, -.155, z, r, .012, 'green', seg=9) for x, z, r in ((0, 0, .15), (.26, .1, .11), (-.2, .2, .12))]; m.sphere(.26, -.13, .1, .05, 'pink', 7, .8)
m = new('stump', ao=.4); m.cyl(0, 0, 0, .24, .08, 'bark', .18, 9); m.cyl(0, .08, 0, .18, .16, 'bark', .17, 9); m.cyl(0, .24, 0, .15, .012, 'wood', seg=9)
m = new('log', ao=.4); m.push((-.55, .14, 0), rz=-90); m.cyl(0, 0, 0, .14, 1.1, 'bark', .13, 9, base=True); m.cyl(0, 1.1, 0, .11, .012, 'wood', seg=9); m.pop(); blob(m, -.1, .27, .02, .10, 'moss', .4, 7)

# --- la pierre --------------------------------------------------------------------------------------------------------

def rock(name, parts, moss=False):
    m = new(name, ao=.6)
    for x, y, z, r, sy in parts: blob(m, x, y, z, r, 'rock', sy, 7)
    if moss: blob(m, parts[0][0], parts[0][1] + parts[0][3] * parts[0][4] * .75, parts[0][2], parts[0][3] * .55, 'moss', .4, 7)
rock('rock_a', [(0, .16, 0, .32, .8), (.28, .08, .14, .17, .8)]); rock('rock_b', [(0, .26, 0, .44, .9), (-.32, .10, .18, .22, .8), (.30, .12, -.1, .24, .9)], True); rock('pebbles', [(0, .03, 0, .09, .6), (.2, .02, .1, .06, .6), (-.16, .02, .16, .07, .6), (.06, .02, -.2, .05, .6)])
rock('cliff', [(0, .55, 0, .66, 1.25), (-.34, .3, .26, .42, 1.1), (.36, .36, .2, .42, 1.2), (.1, 1.1, -.12, .42, .9)], True)
def stones(m, w, h, d, c='stone', seed=1, x0=0, z0=0, y0=0, ragged=0):
    """un mur de pierres apparentes"""
    q = random.Random(seed); y = y0; k = 0
    while y < y0 + h - .02:
        hh = min(.17, y0 + h - y); x = -w / 2 - (.12 if k % 2 else 0)
        while x < w / 2 - .02:
            ww = .22 + q.random() * .14; a, b = max(x, -w / 2), min(x + ww, w / 2); x += ww
            if b - a > .05 and not (ragged and y - y0 > h * (.35 + .65 * abs(math.sin(a * 2.3 + seed)))): m.box(x0 + (a + b) / 2, y, z0, b - a - .012, hh - .010, d * (.94 + .1 * q.random()), c, .018)
        y += hh; k += 1
m = new('ruin_wall', ao=.6); stones(m, 1.0, 1.1, .30, seed=3, ragged=1); m.box(0, 0, 0, 1, .5, .22, 'slate', 0); blob(m, .3, .55, .05, .14, 'moss', .5, 7)
m = new('ruin_corner', ao=.6); stones(m, .9, 1.5, .34, seed=8, ragged=1); m.push(ry=90); stones(m, .9, 1.2, .34, seed=5, ragged=1); m.pop(); m.box(0, 0, 0, .3, 1.0, .3, 'slate', 0)
m = new('ruin_column', ao=.6); m.box(0, 0, 0, .48, .14, .48, 'stone', .03); m.cyl(0, .14, 0, .17, .95, 'stone', .15, 10); blob(m, .02, 1.08, 0, .14, 'rock', .5, 7); m.push((.3, .10, .3), rz=78, ry=30); m.cyl(0, 0, 0, .13, .4, 'stone', seg=10, base=True); m.pop()
m = new('menhir', ao=.6); m.push(rz=4); m.box(0, -.05, 0, .42, 1.35, .28, 'rock', .09, .62); m.pop(); blob(m, 0, .02, .1, .24, 'moss', .4, 8); [m.box(x, y, .125 - y * .035, .05, .14, .03, 'neonb', 0) for x, y in ((0, .62), (0, .86), (-.07, .74), (.07, .74))]
def grave(name, tilt, cross=False):
    m = new(name, ao=.5); m.push((0, 0, -.12), rx=tilt, rz=tilt / 2)
    if cross: m.box(0, 0, 0, .11, .75, .10, 'stone', .02); m.box(0, .42, 0, .42, .11, .10, 'stone', .02)
    else: m.box(0, 0, 0, .42, .42, .12, 'stone', .02); m.push((0, .42, 0), rx=90); m.cyl(0, -.06, 0, .21, .12, 'stone', seg=14, base=True); m.pop(); m.box(0, .34, .065, .22, .03, .01, 'dark', 0); m.box(0, .26, .065, .16, .03, .01, 'dark', 0)
    m.pop(); m.box(0, 0, .22, .42, .05, .55, 'soil', .02)
grave('grave_a', -4); grave('grave_b', 7); grave('grave_c', 3, True)
m = new('crypt', ao=1.0); stones(m, 2.4, 1.35, 1.5, 'stone', 4, z0=-.35); m.box(0, 1.35, -.35, 2.7, .14, 1.8, 'slate', .03); m.prism(0, 1.49, -.35, 2.5, .62, 1.6, 'slate', .08, 'stone')
m.box(0, 0, .42, 1.0, 1.12, .10, 'black', 0); [m.box(a * .56, 0, .50, .20, 1.15, .22, 'stone', .03) for a in (-1, 1)]; m.box(0, 1.12, .50, 1.40, .20, .24, 'stone', .03); m.box(0, 0, .72, 1.3, .08, .5, 'stone', .02)
m.sphere(0, 1.66, .47, .12, 'ivory', 9); [m.sphere(a * .045, 1.68, .575, .03, 'black', 6) for a in (-1, 1)]
m = new('cave_mouth', ao=1.0); [blob(m, *p, 'rock', 1.1, 8) for *p, in ((-.85, .5, -.1, .62), (.85, .5, -.1, .62), (0, 1.15, -.25, .75), (-.5, 1.0, -.3, .6), (.55, 1.05, -.3, .6))]; m.push((0, .52, .25)); m.sphere(0, 0, 0, .50, 'black', 12, 1.15); m.pop()

# --- les constructions ------------------------------------------------------------------------------------------------

def window(m, x, y, z, ry=0): m.push((x, y, z), ry=ry); m.box(0, -.03, 0, .36, .38, .05, 'darkwood', .01); m.box(0, 0, .015, .28, .30, .05, 'glass', 0); m.box(0, 0, .035, .03, .30, .04, 'darkwood', 0); m.box(0, .135, .035, .28, .03, .04, 'darkwood', 0); m.box(0, -.10, .05, .40, .08, .12, 'wood', .01); [m.sphere(a * .12, 0, .07, .05, 'red', 6) for a in (-1, 0, 1)]; m.pop()
def cottage(name, w, d, roof, wall='plaster', chim=True, sign=False, h=.95):
    m = new(name, ao=1.1); stones(m, w + .06, .24, d + .06, 'stone', 2); m.box(0, .22, 0, w, h - .22, d, wall, 0)
    for a in (-1, 1):
        for b in (-1, 1): m.box(a * w / 2, .1, b * d / 2, .11, h - .1, .11, 'darkwood', .01)
    for b in (-1, 1): m.box(0, h - .08, b * d / 2, w, .09, .09, 'darkwood', .01); m.box(0, .24, b * d / 2, w, .07, .07, 'darkwood', .01)
    for a in (-1, 1): m.box(a * w / 2, h - .08, 0, .09, .09, d, 'darkwood', .01)
    rh = d * .62; m.prism(0, h, 0, w, rh, d, wall, 0, wall); o = .20
    for b in (-1, 1):   # deux pans epais, par rangs
        L = math.hypot(d / 2 + o, rh * (1 + o / (d / 2))); ang = math.degrees(math.atan2(rh, d / 2))
        for i in range(5):
            t = i / 5; z, y = b * (d / 2 + o) * (1 - t), h - o * rh / (d / 2) + (rh + o * rh / (d / 2)) * t
            m.push((0, y, z), rx=b * ang); m.box(0, .015, -b * L / 10, w + .34 - (.03 if i % 2 else 0), .075 + .012 * (5 - i), L / 5 + .05, roof, .018); m.pop()
    m.box(0, h + rh - .01, 0, w + .38, .10, .14, 'darkwood', .02)
    dx = -w * .20; m.box(dx, .02, d / 2 + .01, .46, .72, .07, 'darkwood', .02); m.box(dx, .04, d / 2 + .035, .36, .64, .06, 'wood', .01); m.sphere(dx + .12, .34, d / 2 + .08, .028, 'gold', 6); m.box(dx, 0, d / 2 + .16, .56, .06, .26, 'stone', .02)
    window(m, w * .24, .44, d / 2 + .02); window(m, w / 2 + .02, .44, 0, 90); window(m, -w / 2 - .02, .44, 0, -90)
    if chim: stones(m, .30, rh + .35, .30, 'stone', 6, w * .28, -d * .18, h); m.box(w * .28, h + rh + .33, -d * .18, .36, .06, .36, 'slate', .02)
    if sign: m.box(w * .5 + .02, .98, d / 2 + .2, .05, .05, .5, 'darkwood', .01); m.box(w * .5 + .02, .62, d / 2 + .24, .05, .32, .36, 'wood', .02); m.sphere(w * .5 + .02, .78, d / 2 + .24, .10, 'gold', 8)
cottage('house_a', 2.0, 1.5, 'thatch'); cottage('house_b', 1.8, 1.5, 'rooftile', chim=False); cottage('inn', 2.9, 1.9, 'rooftile', sign=True, h=1.25); cottage('chapel', 1.6, 2.0, 'slate', 'ivory', False)
m = ALL[-1]; m.box(0, 1.9, .5, .5, .55, .5, 'ivory', .02); m.pyramid(0, 2.45, .5, .66, .7, .66, 'slate'); m.box(0, 3.1, .5, .05, .34, .05, 'gold', 0); m.box(0, 3.26, .5, .2, .05, .05, 'gold', 0); m.box(0, 2.0, .76, .24, .30, .02, 'black', 0)
m = new('bridge', ao=.7)          # 5 cases d'ouest en est, 2 de large, bombe
arc = lambda x: .16 * math.cos(x / 2.75 * math.pi / 2)
for i in range(20): x = -2.62 + i * .276; y = arc(x); m.push((x, y - .05, 0), rz=-math.degrees(math.atan(.16 * math.pi / 5.5 * math.sin(x / 2.75 * math.pi / 2)))); m.box(0, 0, 0, .255, .07, 1.92 + .06 * (i % 3), ('wood', 'plank', 'wood', 'plank2')[i % 4], .012); m.pop()
for b in (-1, 1):
    m.tube([(x / 4, arc(x / 4) - .10, b * .80) for x in range(-11, 12)], .075, 'darkwood', 6); m.tube([(x / 4, arc(x / 4) + .42, b * .95) for x in range(-10, 11)], .042, 'darkwood', 6)
    for i in range(7): x = -2.5 + i * .833; m.box(x, arc(x) - .1, b * .95, .10, .60, .10, 'darkwood', .015); m.box(x, arc(x) + .49, b * .95, .13, .04, .13, 'wood', .01)
    for x in (-1.3, 1.3): m.cyl(x, -1.0, b * .75, .09, 1.05, 'darkwood', seg=8)
m = new('bridge_broken', ao=.7)
for i in range(20):
    if 7 <= i <= 12: continue
    x = -2.62 + i * .276; m.push((x, arc(x) - .05, 0), rz=R.uniform(-3, 3), ry=R.uniform(-3, 3)); m.box(0, 0, R.uniform(-.05, .05), .255, .07, 1.9 - (.5 if i in (6, 13) else 0), ('wood', 'plank', 'deadwood')[i % 3], .012); m.pop()
for b in (-1, 1):
    for r_ in (range(-10, -3), range(5, 11)): m.tube([(x / 4, arc(x / 4) - .10, b * .80) for x in r_], .075, 'darkwood', 6)
    for x in (-2.5, -1.67, 1.67, 2.5): m.push((x, arc(x) - .1, b * .95), rz=R.uniform(-8, 8)); m.box(0, 0, 0, .10, .58, .10, 'darkwood', .015); m.pop()
m = new('dock', ao=.5)
for i in range(8): m.box(-.88 + i * .25, .03, 0, .235, .06, 1.0, ('wood', 'plank')[i % 2], .01)
[m.cyl(x, -1, z, .07, 1.25, 'darkwood', seg=7) for x in (-.9, .9) for z in (-.48, .48)]
m = new('fence', ao=.4); [m.box(x, 0, 0, .09, .52, .09, 'darkwood', .015) for x in (-.46, .04)]; [m.box(0, y, .0, 1.0, .07, .05, 'wood', .01) for y in (.18, .36)]
m = new('fence_v', ao=.4); m.push(ry=90); [m.box(x, 0, 0, .09, .52, .09, 'darkwood', .015) for x in (-.46, .04)]; [m.box(0, y, .0, 1.0, .07, .05, 'wood', .01) for y in (.18, .36)]; m.pop()
m = new('well', ao=.7); m.lathe(0, 0, [(.44, 0), (.44, .42), (.32, .42), (.32, .1)], 'stone', 12, False, False); m.cyl(0, .1, 0, .32, .01, 'water', seg=12); [m.box(a * .40, .4, 0, .08, .75, .08, 'darkwood', .01) for a in (-1, 1)]; m.push((-.42, .92, 0), rz=-90); m.cyl(0, 0, 0, .04, .84, 'wood', seg=7); m.pop(); m.prism(0, 1.12, 0, .95, .34, .7, 'thatch', .08); m.cyl(0, .58, 0, .09, .15, 'wood', .10, 8, base=True); m.cyl(0, .73, 0, .012, .2, 'straw', seg=4)
def flame(m, x, y, z, s=1): m.pivot(2, x, y, z, FLAME); m.lathe(x, z, [(.02 * s, y), (.09 * s, y + .08 * s), (.05 * s, y + .20 * s), (0, y + .32 * s)], 'flame', 7); m.lathe(x + .03 * s, z + .02 * s, [(.02 * s, y), (.05 * s, y + .06 * s), (0, y + .19 * s)], 'ember', 6); m.limb = 0
m = new('lamppost', ao=.4); m.box(0, 0, 0, .2, .1, .2, 'stone', .02); m.box(0, .1, 0, .08, 1.25, .08, 'darkwood', .01); m.box(.14, 1.28, 0, .36, .05, .05, 'darkwood', .01); m.box(.26, .98, 0, .15, .03, .15, 'dark', .01); m.box(.26, 1.01, 0, .12, .16, .12, 'lamp', .01); m.pyramid(.26, 1.17, 0, .20, .10, .20, 'dark')
m = new('torchpole', ao=.3); m.cyl(0, 0, 0, .05, .95, 'darkwood', .04, 7); m.cyl(0, .92, 0, .06, .12, 'dark', .09, 8); flame(m, 0, 1.02, 0, 1.1)
m = new('campfire', ao=.4); [m.sphere(.30 * math.cos(i * .785), .04, .30 * math.sin(i * .785), .085, 'rock', 7, .8, low=True) for i in range(8)]; [m.push((0, .06, 0), ry=a, rz=68) and m.cyl(0, -.24, 0, .045, .46, 'bark', seg=6, base=True) and m.pop() for a in (0, 72, 144, 216, 288)]; flame(m, 0, .10, 0, 2.0)
m = new('tent', ao=.7); m.faces([[(-.7, 0, .75), (0, 1.0, .65), (0, 1.0, -.65), (-.7, 0, -.75)], [(.7, 0, -.75), (0, 1.0, -.65), (0, 1.0, .65), (.7, 0, .75)], [(-.7, 0, -.75), (0, 1.0, -.65), (.7, 0, -.75)]], 'cream'); m.faces([[(-.68, 0, .73), (-.12, 0, .66), (0, .98, .64)], [(.12, 0, .66), (.68, 0, .73), (0, .98, .64)]], 'sand'); m.faces([[(-.15, 0, .6), (.15, 0, .6), (0, .95, .6)]], 'black'); m.cyl(0, 0, .66, .03, 1.08, 'darkwood', seg=6)
m = new('stall', ao=.8); m.box(0, 0, 0, 1.5, .48, .5, 'wood', .02); m.box(0, .48, 0, 1.6, .05, .6, 'plank', .01); [m.box(a * .74, 0, b * .34, .07, 1.25 if b < 0 else 1.05, .07, 'darkwood', .01) for a in (-1, 1) for b in (-1, 1)]
for i in range(6): m.push((-.68 + i * .272, 1.14, .02), rx=15); m.box(0, 0, 0, .27, .04, 1.05, 'red' if i % 2 else 'white', 0); m.pop()
[m.sphere(-.55 + i * .16, .58, .02 + .14 * (i % 2), .065, ('red', 'orange', 'lime')[i % 3], 7) for i in range(8)]
m = new('hay', ao=.5); m.cyl(0, 0, 0, .48, .28, 'straw', .50, 12); m.lathe(0, 0, [(.50, .28), (.38, .55), (.12, .74), (0, .76)], 'straw', 12, smooth=False)
m = new('cart', ao=.6); m.box(0, .32, 0, 1.2, .08, .7, 'wood', .01); [m.box(0, .40, b * .33, 1.2, .22, .05, 'plank', .01) for b in (-1, 1)]; m.box(-.58, .40, 0, .05, .22, .66, 'plank', .01)
for b in (-1, 1): m.torus(.05, .28, b * .43, .25, .04, 'darkwood', 'z', 14, 6); [m.push((.05, .28, b * .43), rz=a) and m.box(0, -.24, 0, .04, .48, .03, 'wood', 0) and m.pop() for a in (0, 60, 120)]; m.push((.6, .34, b * .25), rz=-80); m.cyl(0, 0, 0, .03, .7, 'darkwood', seg=6); m.pop()
m = new('signpost', ao=.4); m.box(0, 0, 0, .09, 1.05, .09, 'darkwood', .01); m.push((.12, .74, .05), ry=-8); m.extrude([(-.30, 0), (.24, 0), (.36, .09), (.24, .18), (-.30, .18)], .04, 'wood', bevel=.008); m.pop(); m.push((-.10, .48, .05), ry=6); m.extrude([(-.36, .09), (-.24, 0), (.30, 0), (.30, .18), (-.24, .18)], .04, 'plank', bevel=.008); m.pop()
m = new('boat', ao=.5); m.push(s=(1, 1, 1)); q_ = [(-.85, .22, 0), (-.5, .16, .30), (.35, .16, .30), (.75, .20, 0), (.35, .16, -.30), (-.5, .16, -.30)]; lo = [(p[0] * .7, -.18, p[2] * .6) for p in q_]
m.faces([[lo[i], lo[(i + 1) % 6], q_[(i + 1) % 6], q_[i]] for i in range(6)] + [[q_[i], q_[(i + 1) % 6], lo[(i + 1) % 6], lo[i]] for i in range(6)], 'wood'); m.faces([lo[::-1]], 'darkwood'); m.box(-.1, .06, 0, .16, .04, .52, 'plank', .01); m.pop()
m = new('altar', ao=.7); stones(m, 1.3, .55, .6, 'stone', 12); m.box(0, .55, 0, 1.5, .10, .74, 'slate', .03); m.box(0, .652, 0, .5, .008, .76, 'purple', 0)
m = new('crow', ao=.2); m.sphere(0, .13, 0, .09, 'black', 8, .85); m.sphere(0, .23, .07, .055, 'black', 7); m.pyramid(0, .21, .12, .03, .02, .08, 'orange'); m.push((0, .13, -.08), rx=-20); m.box(0, 0, -.06, .07, .02, .14, 'black', 0); m.pop()

# --- le donjon --------------------------------------------------------------------------------------------------------

for n, src in (('wall', 'wall'), ('wall_crack', 'wall_cracked'), ('wall_shelf', 'wall_shelves'), ('wall_arch', 'wall_arched')): m = new(n, ground=0); m.kit('d', src, (0, 0, 0), (.25, .32, .32))
# un bloc plein d'une case : la roche entre les salles, deux faces de pierres appareillees et un dessus sombre
def block(name, h, seed): m = new(name, ao=.8, ground=0); stones(m, 1.0, h, 1.0, 'dstone', seed); m.box(0, h - .01, 0, 1.02, .07, 1.02, 'dcap', .02)
block('block', .95, 3); block('block_b', .95, 14)
m = new('pillar', ground=0); m.kit('d', 'pillar', (0, 0, 0), (.36, .32, .36))
for n, src, s in (('barrel', 'barrel_large', .34), ('barrels', 'barrel_small_stack', .4), ('crates', 'crates_stacked', .36), ('crate', 'box_large', .4), ('table', 'table_medium', .40), ('table_long', 'table_long_decorated_A', .42), ('chair', 'chair', .45), ('shelf', 'shelves', .4), ('bed', 'bed_decorated', .42),
                  ('candles', 'candle_triple', .6), ('rubble', 'rubble_large', .22), ('stairs', 'stairs', .25), ('coins', 'coin_stack_medium', .5), ('key', 'key', .7), ('banner_red', 'banner_red', .36), ('banner_blue', 'banner_blue', .36), ('trunk', 'trunk_medium_A', .45), ('keg', 'keg', .45)): one(n, 'd', src, s)
m = new('torch_wall', ground=0); m.kit('d', 'torch_mounted', (0, .55, .5), .5); flame(m, 0, .72, .72, .9)
m = new('spikes', ao=.4); m.box(0, .0, 0, .94, .025, .94, 'dark', .01); m.pivot(1, 0, 0, 0, GATE); [m.pyramid(-.32 + .213 * i, -.42, -.32 + .213 * j, .09, .44, .09, 'silver') for i in range(4) for j in range(4)]; m.limb = 0
def chest(name, k):
    m = new(name); g = [q for q in load('%s/%s/Models/GLB format/%s.glb' % (KITS, KIT['d'], k))[1]]; nm = [q[0] for q in g]; lid = [q for q in nm if 'lid' in q.lower()]
    m.kit('d', k, (0, 0, 0), .42, skip=lid); V = np.concatenate([q[2] for q in g if q[0] in lid]) if lid else np.zeros((1, 3)); m.pivot(1, 0, V[:, 1].min() * .42, V[:, 2].min() * .42, LID); m.kit('d', k, (0, 0, 0), .42, only=lid); m.limb = 0
chest('chest', 'chest'); chest('chest_gold', 'chest_gold')
m = new('sarcophagus', ao=.6); m.box(0, 0, 0, .75, .12, 1.6, 'dcap', .02); m.box(0, .12, 0, .66, .36, 1.5, 'stone', .02); m.pivot(1, -.35, .48, 0, 47); m.box(0, .48, 0, .74, .12, 1.58, 'slate', .03); m.box(0, .60, .1, .12, .03, .9, 'stone', .01); m.box(0, .60, -.18, .44, .03, .12, 'stone', .01); m.limb = 0
m = new('throne', ao=.6); m.box(0, 0, 0, 1.1, .16, 1.0, 'dcap', .02); m.box(0, .16, 0, .7, .3, .6, 'stone', .03); m.box(0, .46, -.26, .74, 1.0, .16, 'stone', .03); [m.box(a * .36, .46, .02, .12, .24, .54, 'stone', .02) for a in (-1, 1)]; [m.sphere(x, 1.5, -.26, .11, 'ivory', 8) for x in (-.24, 0, .24)]; m.box(0, .46, .02, .52, .05, .46, 'purple', .01)
m = new('gate', ao=.4, ground=0); [m.box(a * .5, 0, 0, .14, 1.25, .26, 'dstone', .02) for a in (-1, 1)]; m.box(0, 1.2, 0, 1.2, .16, .28, 'dcap', .02); m.pivot(1, 0, 0, 0, GATE); [m.cyl(-.34 + i * .17, 0, 0, .028, 1.18, 'dark', seg=6) for i in range(5)]; [m.box(0, y, 0, .86, .05, .05, 'dark', 0) for y in (.3, .8)]; m.limb = 0
m = new('door', ao=.4, ground=0); [m.box(a * .5, 0, 0, .14, 1.15, .26, 'dstone', .02) for a in (-1, 1)]; m.box(0, 1.1, 0, 1.2, .16, .28, 'dcap', .02); m.pivot(1, -.42, 0, 0, DOOR); m.box(0, 0, 0, .84, 1.08, .08, 'wood', .01); [m.box(0, y, .0, .86, .08, .10, 'dark', 0) for y in (.2, .75)]; m.sphere(.3, .52, .07, .035, 'gold', 6); m.limb = 0

# --- ce que le moteur demande : le de, l'anneau du joueur qui parle ---------------------------------------------------

m = new('d20', ao=0); m.pivot(1, 0, 0, 0, DIE); g_ = (1 + 5 ** .5) / 2; r_ = .23 / math.hypot(1, g_)
P_ = [np.array(p) * r_ for p in ((-1, g_, 0), (1, g_, 0), (-1, -g_, 0), (1, -g_, 0), (0, -1, g_), (0, 1, g_), (0, -1, -g_), (0, 1, -g_), (g_, 0, -1), (g_, 0, 1), (-g_, 0, -1), (-g_, 0, 1))]
F_ = ((0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6), (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1))
for i, f in enumerate(F_):
    p = [P_[k] for k in f]; c = sum(p) / 3; m.faces([p], 'gold'); m.faces([[c + (q - c) * .84 + c / np.linalg.norm(c) * .004 for q in p]], 'die')
m = new('ring', ao=0); m.torus(0, .03, 0, .40, .028, 'neony', 'y', 28, 5)

CLIPS = ('idle', 'idle2', 'walk', 'run', 'use', 'interact', 'pick', 'throw', 'hit', 'ko', 'swing', 'slash', 'cast', 'block', 'ready', 'cheer', 'talk', 'think', 'look', 'sit', 'kneel', 'scared', 'laugh', 'sulk', 'wave', 'bow', 'lie', 'getup', 'fall0', 'pile0', 'rise0', 'jump', 'triumph', 'sneak')

# --- les icones des sacs (rules.json, « icon » d'un objet) : de petits objets vus de pres --------------------------------
m = new('i_potion', ao=.2); m.sphere(0, .24, 0, .23, 'die', 16); m.cyl(0, .42, 0, .075, .16, 'cream', seg=12); m.torus(0, .57, 0, .085, .022, 'cream'); m.cyl(0, .56, 0, .06, .10, 'wood', seg=10); m.sphere(-.09, .33, .17, .045, 'white', 8)
m = new('i_rope', ao=.3); [m.torus(0, .06 + i * .085, 0, .27 - .012 * (i % 2), .052, 'thatch' if i % 2 else 'plank', seg=20) for i in range(4)]; m.tube([(.26, .32, 0), (.36, .20, .12), (.34, .05, .26), (.18, .04, .38)], .045, 'thatch', 8)
m = new('i_bread', ao=.3); m.push((0, 0, 0), s=(1.5, .8, 1)); m.sphere(0, .20, 0, .25, 'plank', 14); m.pop()
for x in (-.18, 0, .18): m.push((x, .37, 0), ry=28); m.box(0, 0, 0, .05, .04, .30, 'cream', .015); m.pop()
m = new('i_seal', ao=.2); m.push((0, .3, 0), rx=62); m.cyl(0, 0, 0, .27, .07, 'die', .25, 18); m.torus(0, .075, 0, .19, .022, 'autumn2'); m.box(0, .07, 0, .20, .03, .06, 'gold', .01); m.box(0, .07, 0, .06, .03, .20, 'gold', .01); m.pop()
m = new('i_amulet', ao=.2); m.push((0, .42, 0), rx=80); m.torus(0, 0, 0, .24, .02, 'bark'); m.pop(); m.sphere(0, .13, .06, .13, 'moss', 12, 1.15); m.sphere(0, .13, .15, .055, 'gold', 10)
m = new('i_torch', ao=.2); m.push((0, 0, 0), rz=-24); m.cyl(0, 0, 0, .05, .52, 'bark', .06, 10); m.cyl(0, .50, 0, .09, .10, 'thatch', .10, 10); m.lathe(0, 0, [(.09, .58), (.15, .68), (.07, .88), (0, 1.0)], 'flame', 10); m.pop()
m = new('i_book', ao=.2); m.push((0, .28, 0), rx=62, ry=0); m.box(0, 0, 0, .42, .05, .54, 'die', .015); m.box(.015, .05, 0, .39, .08, .50, 'cream', .01); m.box(0, .13, 0, .42, .05, .54, 'die', .015); m.box(0, .18, 0, .22, .01, .10, 'gold', 0); m.pop()
for n, k, src in (('i_sword', 'kn', 'sword_1handed'), ('i_axe', 'ba', 'axe_2handed'), ('i_staff', 'ma', 'staff'), ('i_dagger', 'ro', 'dagger'), ('i_bow', 'ra', 'bow_withString'), ('i_crossbow', 'ro', 'crossbow_1handed'), ('i_mace', 't', 'mallet')):
    m = new(n, ao=.2); m.push((0, 0, 0), ry=35 if n != 'i_crossbow' else 0, rz=0); m.push((0, 0, 0), rz=-42 if n != 'i_crossbow' else 0, rx=0 if n != 'i_crossbow' else -50); m.kit(k, src, (0, 0, 0), 1, rx=90 if n == 'i_bow' else 0); m.pop(); m.pop()
def frame_icons():      # toutes a la meme taille, au milieu de leur case
    for m in ALL:
        if not m.name.startswith('i_') or getattr(m, 'framed', False): continue
        V = np.concatenate(m.V); lo, hi = V.min(0), V.max(0); k = .74 / max(hi - lo); m.framed = True
        for i in range(len(m.V)): m.V[i] = (m.V[i] - (lo + hi) / 2) * k + np.array([0, .37, 0])
frame_icons()
