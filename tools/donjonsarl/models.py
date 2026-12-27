"""models.py -- tous les modeles de Donjon SARL : kits de KayKit et de Kenney (CC0), et pieces faites ici avec meshlib.

Les corps (rig.py) sont a l'echelle B, le decor de KayKit a l'echelle D (un mur de 4 fait 2 cases), les pieces faites ici
en cases. Une piece est posee en y = 0, sa face vers +z. Les membres 1 a 15 bougent selon i_tint.g, de 0 a 1 (world.cpp) :
30 couvercle, 31 pointes, 32 et 37 portes, 33 levier, 34 demi-tour, 35 herse, 36 planche qui tombe, 38 roue, 39 flamme,
40 objet qui flotte, 41 machoire, 5 vent.
"""
import math, os, random
import numpy as np
from meshlib import *
from meshlib import KITS, KIT
import rig, icons
from rig import character, held, worn, simplify
from icons import text, quad, disc, star

B, D = .44, .5
ALL = []
R = random.Random(5)
LID, SPIKE, DOOR, LEVER, HALF, GATE, FALL, DOOR2, WHEEL, FLAME, FLOAT, JAW, WIND = 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 5


class Piece(Model):
    """(rien n'est rendu : les appels s'enchainent par « or » dans une liste)"""


for _f in ('push', 'pop', 'pivot', 'kit', 'faces', 'box', 'cyl', 'lathe', 'sphere', 'torus', 'tube', 'prism', 'pyramid', 'extrude'):
    def _w(self, *a, _g=getattr(Model, _f), **k): _g(self, *a, **k)
    setattr(Piece, _f, _w)


def new(name, s=1, **k): m = Piece(name, **k); m.push(s=s); ALL.append(m); return m
def body(name, s=B): m = new(name, s, ao=.35); m.ground = 0; m.scale = s; return m
def fix(m): m.piv[0] = [m.scale, 0, 0, 100]
def put(m, k, name, x=0, z=0, y=0, s=D, ry=0, **q): m.kit(k, name, (x, y, z), s, ry, **q)
def one(name, k, src, s=D, y=0, ao=.5, ground=1, **q): m = new(name, ao=ao, ground=ground); m.kit(k, src, (0, y, 0), s, **q); return m


# --- les corps -------------------------------------------------------------------------------------------------------

rig.body('sk', 'Skeleton_Minion')
def cast(name, k, src, extra=None, **q):
    m = body(name); character(m, k, src, **q)
    if extra: extra(m)
    fix(m); return m
def head(m): worn(m, 'head')
def chest(m): worn(m, 'chest')
def ears(m):
    head(m)
    for a in (-1, 1): m.push((a * .40, 1.62, 0), rz=-a * 72, rx=-14); m.pyramid(0, 0, 0, .22, .50, .12, 'goblin'); m.pop()
    m.sphere(0, 1.55, .47, .085, 'goblin', 7)
def cap(m, c='orange'): head(m); m.lathe(0, 0, [(.50, 1.80), (.49, 1.98), (.34, 2.16), (0, 2.22)], c, 12); m.push((0, 1.80, .44), rx=8); m.box(0, 0, 0, .62, .05, .36, c, .02); m.pop()
def helmet(m): head(m); m.lathe(0, 0, [(.56, 1.78), (.52, 2.02), (.34, 2.22), (0, 2.30)], 'yellow', 14); m.cyl(0, 1.76, 0, .64, .05, 'yellow', seg=16); m.box(0, 2.1, 0, .12, .2, .8, 'orange', .03)
def apron(m, c='cream'): chest(m); m.box(0, .42, .33, .52, .62, .05, c, .02)
def beard(m, c): head(m); m.sphere(0, 1.36, .30, .30, c, 10, 1.15); [m.sphere(a * .13, 1.56, .47, .10, c, 7, .6) for a in (-1, 1)]
def specs(m): head(m); [m.torus(a * .17, 1.66, .47, .12, .022, 'gold', 'z', 12, 5) for a in (-1, 1)]; m.box(0, 1.65, .49, .10, .03, .02, 'gold', 0)
def tophat(m, c='black'): head(m); m.cyl(0, 2.04, 0, .56, .05, c, seg=18); m.cyl(0, 2.08, 0, .36, .46, c, .40, 16); m.cyl(0, 2.10, 0, .37, .10, 'red', .375, 16)
def crown(m, s=1, c='gold', y=2.06): head(m); m.lathe(0, 0, [(.34 * s, y), (.40 * s, y + .18)], c, 12, True); [m.push((0, 0, 0), ry=i * 60) or m.pyramid(.37 * s, y + .15, 0, .16, .22, .08, c) or m.pop() for i in range(6)]
def nurse(m): head(m); m.box(0, 2.02, .1, .6, .24, .3, 'white', .06); m.box(0, 2.08, .26, .06, .14, .02, 'red', 0); m.box(0, 2.12, .26, .14, .05, .02, 'red', 0)
def feather(m): head(m); m.lathe(0, 0, [(.66, 1.92), (.44, 2.0), (.36, 2.22), (0, 2.28)], 'purple', 14); m.push((.34, 2.06, -.1), rz=-32, rx=-20); m.box(0, 0, 0, .14, .62, .03, 'yellow', .02, .3); m.pop()
def straw(m): head(m); m.lathe(0, 0, [(.74, 1.92), (.42, 1.99), (.36, 2.2), (0, 2.26)], 'straw', 14); m.cyl(0, 2.0, 0, .43, .08, 'red', .40, 14)
def paper(m): head(m); m.lathe(0, 0, [(.44, 1.98), (.46, 2.14)], 'yellow', 12, False); [m.push((0, 0, 0), ry=i * 60) or m.pyramid(.44, 2.10, 0, .2, .22, .04, 'yellow') or m.pop() for i in range(6)]
def eyepatch(m): head(m); m.box(.17, 1.57, .455, .22, .19, .05, 'black', .02); m.torus(0, 1.72, 0, .50, .02, 'black', 'y', 18, 5)
cast('sk_minion', 'sk', 'Skeleton_Minion', bones=True); cast('sk_warrior', 'sk', 'Skeleton_Warrior', bones=True); cast('sk_mage', 'sk', 'Skeleton_Mage', bones=True); cast('sk_rogue', 'sk', 'Skeleton_Rogue', bones=True)
cast('knight', 'kn', 'Knight'); cast('knight2', 'kn', 'Knight', skip=('Helmet', 'HelmetVisor', 'Cape')); cast('mage', 'ma', 'Mage'); cast('mage2', 'ma', 'Mage', skip=('Hat',)); cast('barbarian', 'ba', 'Barbarian'); cast('barbarian2', 'ba', 'Barbarian', skip=('BearHat',))
cast('ranger', 'ra', 'Ranger'); cast('rogue', 'ro', 'Rogue'); cast('hooded', 'ro', 'Rogue_Hooded')
cast('bard', 'ro', 'Rogue', feather); cast('dad', 'ro', 'Rogue', straw, skip=('Cape',)); cast('kid_a', 'ra', 'Ranger', paper, skip=('Quiver',)); cast('kid_b', 'ro', 'Rogue', paper, skip=()); cast('veteran', 'ba', 'Barbarian', eyepatch, skip=('BearHat',))
def gob(m): ears(m); cap(m)
def gobh(m): ears(m); helmet(m)
def gobf(m): ears(m); paper(m)
cast('gob_a', 'ro', 'Rogue', gob, skip=('Cape',)); cast('gob_b', 'ra', 'Ranger', gobh, skip=('Cape', 'Quiver')); cast('gob_c', 'ba', 'Barbarian', ears, skip=('BearHat',)); cast('gob_d', 'ro', 'Rogue', gobf, skip=('Cape',))
def innk(m): apron(m); beard(m, 'orange')
def dwarf(m): beard(m, 'silver'); specs(m); tophat(m, 'navy')
def aldric(m): beard(m, 'silver'); specs(m)
def rival(m): tophat(m, 'purple'); head(m); m.tube([(-.26, 1.44, .46), (-.10, 1.50, .52), (0, 1.46, .53), (.10, 1.50, .52), (.26, 1.44, .46)], .035, 'black', 5)
def insp(m): head(m); [m.torus(a * .17, 1.66, .47, .13, .03, 'black', 'z', 12, 5) for a in (-1, 1)]; m.sphere(0, 1.52, .50, .11, 'coral', 8); m.tube([(-.2, 1.42, .47), (0, 1.47, .52), (.2, 1.42, .47)], .05, 'black', 6)
cast('innkeeper', 'ba', 'Barbarian', innk, skip=('BearHat',)); cast('seller', 'ma', 'Mage', lambda m: (specs(m), apron(m, 'red')), skip=('Hat', 'Cape')); cast('nurse', 'ma', 'Mage', nurse, skip=('Hat', 'Cape')); cast('clerk', 'ro', 'Rogue', specs, skip=('Cape',))
cast('aldric', 'ma', 'Mage', aldric); cast('dwarf', 'ba', 'Barbarian', dwarf, skip=('BearHat',)); cast('rival', 'ro', 'Rogue', rival); cast('inspector', 'kn', 'Knight', insp, skip=('Helmet', 'HelmetVisor')); cast('princess', 'ra', 'Ranger', lambda m: crown(m, 1), skip=('Quiver',)); cast('romeo', 'kn', 'Knight', lambda m: (head(m), m.sphere(0, 2.36, 0, .10, 'red', 8)), skip=('HelmetVisor',))
# le golem : des blocs sur les os d'un homme
m = body('golem'); character(m, 'kn', 'Knight', only=('Nothing',))
for j, bx in (('hips', (0, .34, 0, .56, .26, .42)), ('chest', (0, .62, 0, .92, .62, .60)), ('head', (0, 1.30, .04, .62, .50, .54)), ('upperarm.l', (.40, .94, 0, .32, .32, .34)), ('upperarm.r', (-.40, .94, 0, .32, .32, .34)), ('lowerarm.l', (.70, .90, 0, .40, .42, .42)), ('lowerarm.r', (-.70, .90, 0, .40, .42, .42)),
              ('hand.l', (.98, .88, 0, .26, .46, .46)), ('hand.r', (-.98, .88, 0, .26, .46, .46)), ('upperleg.l', (.18, .26, 0, .26, .26, .30)), ('upperleg.r', (-.18, .26, 0, .26, .26, .30)), ('foot.l', (.18, 0, .05, .32, .22, .42)), ('foot.r', (-.18, 0, .05, .32, .22, .42))):
    worn(m, j); m.box(*bx, 'card', .05)
worn(m, 'head'); [m.box(a * .15, 1.52, .31, .13, .09, .03, 'neonb', 0) for a in (-1, 1)]; m.box(0, 1.38, .31, .30, .04, .03, 'dark', 0); m.box(.1, 1.79, 0, .3, .05, .3, 'olive', .02); worn(m, 'chest'); m.box(.24, 1.22, .05, .36, .06, .4, 'olive', .02); m.box(-.1, .7, .31, .34, .24, .01, 'cream', 0); text(m, 'HAUT', -.1, .78, .32, .09, 'red', .01)
fix(m)

# --- le dragon : ses os a lui
BD = dict(body=(None, (0, .5, -.1)), neck=('body', (0, .95, .45)), head=('neck', (0, 1.62, .95)), jaw=('head', (0, 1.58, 1.0)), wl=('body', (.38, 1.05, 0)), wr=('body', (-.38, 1.05, 0)), wl2=('wl', (1.15, 1.45, -.1)), wr2=('wr', (-1.15, 1.45, -.1)), t1=('body', (0, .45, -.75)), t2=('t1', (0, .30, -1.45)), al=('body', (.36, .72, .5)), ar=('body', (-.36, .72, .5)))
ids = {k: rig.bone('dr.' + k, 'dr.' + p if p else None, c) for k, (p, c) in BD.items()}
m = body('dragon', 1)
def on(k): m.limb = ids[k]
on('body'); m.push((0, .72, -.15), rx=-16); m.sphere(0, 0, 0, .62, 'dscale', 14, .92); m.pop(); m.push((0, .70, .10), rx=-12); m.sphere(0, 0, 0, .52, 'dbelly', 12, .95); m.pop()
for a in (-1, 1): m.sphere(a * .44, .40, -.22, .34, 'dscale', 10, 1.1); m.box(a * .48, 0, .02, .30, .14, .52, 'dscale', .05); [m.push((a * .48 + (i - 1) * .10, .02, .28)) or m.pyramid(0, 0, 0, .07, .10, .10, 'ivory') or m.pop() for i in range(3)]
for i, (y, z, s) in enumerate(((1.30, -.10, .22), (1.18, -.42, .20), (.92, -.68, .16))): m.push((0, y, z), rx=-30 - i * 22); m.pyramid(0, 0, 0, .07, s, s, 'dwing'); m.pop()
on('neck'); m.tube([(0, .92, .38), (0, 1.22, .62), (0, 1.45, .76), (0, 1.66, .84)], .24, 'dscale', 10); m.tube([(0, .90, .52), (0, 1.18, .74), (0, 1.40, .88), (0, 1.54, .94)], .17, 'dbelly', 8); [m.push((0, y, z), rx=-52) or m.pyramid(0, 0, 0, .06, .18, .18, 'dwing') or m.pop() for y, z in ((1.28, .48), (1.52, .60), (1.74, .66))]
on('head'); m.sphere(0, 1.76, .96, .32, 'dscale', 12, .88); m.box(0, 1.62, 1.24, .38, .22, .46, 'dscale', .08, .86); [m.sphere(a * .10, 1.84, 1.44, .05, 'dark', 6) for a in (-1, 1)]
for a in (-1, 1): m.sphere(a * .19, 1.90, 1.14, .10, 'white', 9); m.sphere(a * .205, 1.90, 1.205, .05, 'black', 7); m.box(a * .20, 1.96, 1.15, .20, .05, .16, 'dscale', .02); m.push((a * .16, 1.98, .82), rx=-48, rz=-a * 14); m.cyl(0, 0, 0, .06, .36, 'ivory', .008, 8); m.pop(); m.push((a * .30, 1.80, .80), rz=-a * 70, rx=-30); m.pyramid(0, 0, 0, .18, .30, .05, 'dwing'); m.pop(); [m.pyramid(a * .15, 1.56, 1.26 + i * .10, .05, .08, .05, 'white') for i in range(2)]
on('jaw'); m.box(0, 1.50, 1.20, .34, .10, .46, 'dscale', .04); m.box(0, 1.585, 1.20, .22, .03, .38, 'coral', .01)
for s, (w, w2) in ((1, ('wl', 'wl2')), (-1, ('wr', 'wr2'))):
    on(w); A, Bq, C, E = (s * .34, 1.05, .05), (s * 1.15, 1.45, -.10), (s * 1.02, .88, -.55), (s * .34, .72, -.45); m.tube([A, Bq], .055, 'dscale', 7); m.faces([[A, Bq, C, E], [E, C, Bq, A]], 'dwing')
    on(w2); F, H = (s * 1.95, 1.72, -.35), (s * 1.62, 1.02, -.80); m.tube([Bq, F], .042, 'dscale', 6); m.tube([Bq, C], .03, 'dscale', 5); m.tube([Bq, H], .03, 'dscale', 5); m.faces([[Bq, F, H, C], [C, H, F, Bq]], 'dwing')
on('t1'); m.tube([(0, .52, -.55), (0, .36, -1.0), (0, .28, -1.5)], .25, 'dscale', 9); [m.push((0, y, z), rx=-20) or m.pyramid(0, 0, 0, .06, .15, .17, 'dwing') or m.pop() for y, z in ((.72, -.85), (.56, -1.2))]
on('t2'); m.lathe(0, 0, [(0, 0), (0, 0)], 'dscale') if False else m.tube([(0, .28, -1.45), (.06, .25, -1.85), (.16, .28, -2.2)], .15, 'dscale', 8); m.push((.18, .28, -2.2), rx=-90, ry=10); m.pyramid(0, 0, 0, .34, .34, .09, 'dwing'); m.pop()
for s, k in ((1, 'al'), (-1, 'ar')): on(k); m.tube([(s * .34, .74, .46), (s * .42, .58, .70), (s * .36, .58, .90)], .08, 'dscale', 7); m.sphere(s * .35, .59, .93, .10, 'dscale', 7)
fix(m); m.limb = 0
sn = rig.sn; keys = rig.keys
def wings(a, b=0): return {'dr.wl': [('z', a)], 'dr.wr': [('z', -a)], 'dr.wl2': [('z', b)], 'dr.wr2': [('z', -b)]}
def dragon_clips():
    X = rig.xclip
    X('dr_idle', 3.0, lambda u: {'dr.body': [('m', (0, .02 * sn(u), 0))], 'dr.neck': [('y', 9 * sn(u)), ('x', 4 * sn(u, 1, .2))], 'dr.head': [('y', 8 * sn(u, 1, .1)), ('z', 5 * sn(u))], 'dr.t1': [('y', 14 * sn(u))], 'dr.t2': [('y', 18 * sn(u, 1, -.15))], **wings(-10 + 7 * sn(u), -12 + 6 * sn(u, 1, -.1)), 'dr.jaw': [('x', 3)]})
    X('dr_roar', 1.8, lambda u: {'dr.body': [('x', -10 * float(keys(u, (0, 0), (.3, 1), (.75, 1), (1, 0))))], 'dr.neck': [('x', -20 * float(keys(u, (0, 0), (.3, 1), (.75, 1), (1, 0))))], 'dr.head': [('x', -16 * float(keys(u, (0, 0), (.3, 1), (.75, 1), (1, 0)))), ('y', 6 * sn(u, 8))], 'dr.jaw': [('x', 40 * float(keys(u, (0, 0), (.25, 1), (.75, 1), (1, 0))))], **wings(float(keys(u, (0, -10), (.3, 34), (.75, 28 + 5 * sn(u, 6)), (1, -10))), 12), 'dr.t1': [('y', 26 * sn(u, 2))]}, False)
    X('dr_fire', 2.2, lambda u: {'dr.neck': [('x', float(keys(u, (0, 0), (.22, -26), (.38, 22), (.85, 20), (1, 0)))), ('y', 24 * sn(max(0, u - .38), 1.7))], 'dr.head': [('x', float(keys(u, (0, 0), (.22, -10), (.38, 12), (.85, 12), (1, 0))))], 'dr.jaw': [('x', float(keys(u, (0, 0), (.22, 4), (.38, 36), (.85, 36), (1, 0))))], **wings(float(keys(u, (0, -10), (.25, 24), (.5, -4), (1, -10))), 6), 'dr.t1': [('y', 12 * sn(u))]}, False)
    X('dr_hit', .6, lambda u: {'dr.body': [('z', 8 * sn(u, 2) * (1 - u))], 'dr.neck': [('y', 30 * sn(u, 1.5) * (1 - u))], 'dr.jaw': [('x', 22 * (1 - u))], **wings(-10 + 30 * (1 - u) * abs(sn(u, 2)), 0)}, False)
    die = lambda k, u=0: {'dr.body': [('m', (0, -.16 * k, 0)), ('z', 10 * k)], 'dr.neck': [('x', 62 * k), ('y', 16 * k)], 'dr.head': [('x', -34 * k), ('z', 24 * k + 2 * sn(u))], 'dr.jaw': [('x', 16 * k)], **wings(-10 - 34 * k, -34 * k), 'dr.t1': [('y', 20 * k + 6 * sn(u, 2) * k)], 'dr.t2': [('y', 26 * k)]}
    def fall(u):
        k = float(keys(u, (0, 0), (.62, .15), (.86, 1), (1, 1))); d = die(k); d['dr.body'] = [('z', 9 * sn(u, 2.5) * (1 - k))] + d['dr.body']; d['dr.neck'] = [('y', 26 * sn(u, 2) * (1 - k))] + d['dr.neck']; return d
    X('dr_fall', 2.6, fall, False); X('dr_dead', 2.0, lambda u: die(1, u)); X('dr_rise', 1.2, lambda u: die(1 - float(keys(u, (0, 0), (1, 1)))), False)


# --- ce qu'on tient ---------------------------------------------------------------------------------------------------

def hold(name, k, src, side='r', bones=False, s=1, extra=None, **q):
    m = body(name); held(m, side, bones)
    if src: m.kit(k, src, (0, 0, 0), s, **q)
    if extra: extra(m)
    m.pop(); fix(m); return m
for n, k, src, side in (('h_sword', 'kn', 'sword_1handed', 'r'), ('h_sword2', 'kn', 'sword_2handed_color', 'r'), ('h_shield', 'kn', 'shield_badge_color', 'l'), ('h_shield2', 'kn', 'shield_round_color', 'l'), ('h_axe2', 'ba', 'axe_2handed', 'r'), ('h_axe', 'ba', 'axe_1handed', 'r'), ('h_mug', 'ba', 'mug_full', 'r'),
                        ('h_staff', 'ma', 'staff', 'r'), ('h_book', 'ma', 'spellbook_open', 'l'), ('h_wand', 'ma', 'wand', 'r'), ('h_dagger', 'ro', 'dagger', 'r'), ('h_crossbow', 'ro', 'crossbow_1handed', 'r'), ('h_bow', 'ra', 'bow_withString', 'l'),
                        ('h_halberd', 'w', 'halberd', 'r'), ('h_hammerw', 'w', 'hammer_B', 'r'), ('h_spear', 'w', 'spear_A', 'r'), ('h_swordk', 'w', 'sword_E', 'r'), ('h_swordg', 'w', 'sword_D', 'r'), ('h_shieldk', 'w', 'shield_C', 'l'),
                        ('h_hammer', 't', 'hammer', 'r'), ('h_wrench', 't', 'wrench_A', 'r'), ('h_bucket', 't', 'bucket_metal', 'l'), ('h_magn', 't', 'magnifying_glass', 'r'), ('h_map', 't', 'map_rolled', 'l'), ('h_journal', 't', 'journal_open', 'l'), ('h_lantern', 't', 'lantern', 'l'), ('h_scroll', 't', 'map_rolled', 'r')): hold(n, k, src, side)
ALL[-6].name = 'h_bucket'
for n, src, side in (('hb_axe', 'Skeleton_Axe', 'r'), ('hb_blade', 'Skeleton_Blade', 'r'), ('hb_staff', 'Skeleton_Staff', 'r'), ('hb_crossbow', 'Skeleton_Crossbow', 'r'), ('hb_shield', 'Skeleton_Shield_Large_A', 'l'), ('hb_shield2', 'Skeleton_Shield_Small_B', 'l')): hold(n, 'sk', src, side, True)
hold('h_broom', None, None, extra=lambda m: (m.cyl(0, -.9, 0, .04, 1.9, 'wood', seg=7), m.box(0, -1.25, 0, .5, .38, .16, 'straw', .02)))
hold('h_lute', None, None, 'l', extra=lambda m: (m.push((0, .1, .12), rz=60, rx=0), m.sphere(0, 0, 0, .34, 'wood', 12, 1.2), m.cyl(0, .02, .27, .10, .02, 'darkwood', seg=10), m.box(0, .3, 0, .10, .72, .08, 'darkwood', .02), m.box(0, 1.0, 0, .2, .16, .07, 'darkwood', .02), m.pop()))
hold('h_cup', None, None, extra=lambda m: (m.cyl(0, -.02, .05, .12, .24, 'white', .14, 10, base=True), m.cyl(0, .20, .05, .12, .02, 'choco', seg=10)))
hold('h_flowers', None, None, extra=lambda m: [m.push((0, 0, 0), rz=a, rx=b) or m.cyl(0, 0, 0, .02, .5, 'green', seg=5) or m.sphere(0, .54, 0, .11, c, 7) or m.pop() for a, b, c in ((-22, 0, 'red'), (0, 16, 'pink'), (22, 0, 'red'), (8, -18, 'coral'))])
def carried(name, f): m = body(name); worn(m, 'chest'); m.push((0, .74, .72)); f(m); m.pop(); fix(m)
carried('h_box', lambda m: (m.box(0, 0, 0, .74, .56, .56, 'sand', .02), m.box(0, .005, 0, .14, .56, .57, 'wood', 0)))
carried('h_chest', lambda m: m.kit('d', 'coin_stack_medium', (0, 0, 0), 1.1))
def onhead(name, f): m = body(name); worn(m, 'head'); f(m); fix(m)
onhead('x_arrow', lambda m: (m.push((.06, 1.72, .46), rx=78, rz=6), m.cyl(0, 0, 0, .12, .06, 'red', .07, 10), m.cyl(0, .05, 0, .025, .72, 'wood', seg=6), [m.push((0, .62, 0), ry=a) or m.box(0, 0, 0, .18, .18, .015, 'red', 0) or m.pop() for a in (0, 90)], m.pop()))
onhead('x_crown', lambda m: crown(m, 1.1)); onhead('x_soot', lambda m: [m.sphere(x, y, z, r, 'black', 7) for x, y, z, r in ((.2, 1.62, .42, .12), (-.22, 1.5, .4, .1), (0, 1.95, .3, .16))])
onhead('x_prize', lambda m: (m.box(0, 2.12, 0, .3, .2, .3, 'gum', .02), m.box(0, 2.12, 0, .06, .205, .305, 'yellow', 0)))

# --- les murs et les portes -------------------------------------------------------------------------------------------

CUT = .66
def lowwall(name, src, h=CUT):
    """un mur du kit coupe a hauteur h (en cases), avec son chapeau"""
    from glb import load
    m = new(name, ground=0); H = h / D; f = '%s/%s/Models/GLB format/%s.glb' % (KITS, KIT['d'], src)
    for nm, M, V, N, UV, I, mt in load(f)[1]:
        if nm.endswith('door'): continue
        T = np.concatenate([V, N, UV], 1); o, ix = [], []
        for t in I:
            p = [T[q] for q in t]; r = []
            for a, b in zip(p, p[1:] + p[:1]):
                if a[1] <= H: r.append(a)
                if (a[1] - H) * (b[1] - H) < 0: k = (H - a[1]) / (b[1] - a[1]); r.append(a + (b - a) * k)
            if len(r) >= 3: n = len(o); o += r; ix += [[n, n + i, n + i + 1] for i in range(1, len(r) - 1)]
        o = np.array(o); I = np.array(ix); u = np.clip((o[:, 6] % 1.0001) * 16, 0, 15.99).astype(int); v = np.clip(o[:, 7] * 256, 0, 255); row = np.zeros(len(o), int); row[I.ravel()] = np.repeat((v[I].mean(1) // 64).astype(int), 3); v = np.clip(v, row * 64 + 1, row * 64 + 62)
        m.push(s=D); m.add(o[:, :3], o[:, 3:6], np.c_[np.full(len(o), LAYER['d']), u, v], I); m.pop()
    return m
def captop(m, x0, x1, h=CUT):  # le chapeau : la pierre sombre du haut des murs
    c = (x0 + x1) / 2; n = len(m.V); m.box(c, h, 0, x1 - x0, .06, .42, 'dark', .02); C = m.C[-1]; C[:, 0] = LAYER['d']; C[:, 1] = 9; C[:, 2] = 20 + (C[:, 2] % 64) * .5
def side_beams(m, h=1.36, w=1.12, c='darkwood'): [m.box(a * w / 2, 0, 0, .12, h, .36, c, .02) for a in (-1, 1)]; m.box(0, h - .02, 0, w + .34, .14, .40, c, .03)
one('w_a', 'd', 'wall', ground=0); one('w_b', 'd', 'wall_cracked', ground=0); one('w_c', 'd', 'wall_arched', ground=0); one('w_d', 'd', 'wall_shelves', ground=0); one('w_e', 'd', 'wall_archedwindow_gated', ground=0); one('w_f', 'd', 'wall_window_closed', ground=0); one('w_g', 'd', 'wall_pillar', ground=0)
one('w_h', 'd', 'wall_half', ground=0); one('w_door', 'd', 'wall_doorway', ground=0, only=('wall_doorway',)); one('w_post', 'd', 'pillar', .5, ground=0)
m = lowwall('l_a', 'wall'); captop(m, -1, 1); m = lowwall('l_h', 'wall_half'); captop(m, 0, 1); m = lowwall('l_door', 'wall_doorway'); captop(m, -1, -.5); captop(m, .5, 1); side_beams(m)
m = new('l_post', ground=0); m.kit('d', 'column', (0, 0, 0), (.62, .54, .62))
m = new('leaf', ground=0); m.pivot(1, -.45, 0, 0, DOOR); m.kit('d', 'wall_doorway', (0, 0, 0), (.47, .47, .47), only=('wall_doorway_door',)); m.limb = 0      # le battant de la scene
m = new('sdoor', ground=0); side_beams(m, 1.2, .86, 'slate'); m.pivot(1, -.38, 0, 0, DOOR); m.box(0, 0, 0, .76, 1.14, .07, 'silver', .01); m.box(0, .62, .04, .30, .26, .01, 'glassd', 0); m.box(0, .62, -.04, .30, .26, .01, 'glassd', 0); m.limb = 0      # la porte de service
m = new('lampok', ao=0); m.sphere(0, 0, 0, .075, 'neong', 9); m = new('lampbad', ao=0); m.sphere(0, 0, 0, .075, 'neonr', 9); m = new('lampbusy', ao=0); m.sphere(0, 0, 0, .075, 'neony', 9)
m = new('bw_a', ground=0); m.box(0, 0, 0, 2, CUT, .14, 'cream', 0); m.box(0, .22, 0, 2, .05, .155, 'teal', 0); m.box(0, CUT, 0, 2, .05, .20, 'slate', .01)        # cloison des coulisses : platre et cimaise
m = new('bw_h', ground=0); m.box(.5, 0, 0, 1, CUT, .14, 'cream', 0); m.box(.5, .22, 0, 1, .05, .155, 'teal', 0); m.box(.5, CUT, 0, 1, .05, .20, 'slate', .01)

# --- le mobilier des kits ---------------------------------------------------------------------------------------------

for n, k, src, s in (('barrel', 'd', 'barrel_large', .42), ('barrels', 'd', 'barrel_small_stack', .45), ('barreld', 'd', 'barrel_large_decorated', .42), ('crates', 'd', 'crates_stacked', .42), ('boxes', 'd', 'box_stacked', .36), ('boxsm', 'd', 'box_small', .42), ('keg', 'd', 'keg', .45), ('kegd', 'd', 'keg_decorated', .42), ('rubble', 'd', 'rubble_half', .34),
                     ('tablel', 'd', 'table_long', .45), ('feast', 'd', 'table_long_tablecloth_decorated_A', .45), ('tablem', 'd', 'table_medium', .42), ('tablet', 'd', 'table_medium_tablecloth_decorated_B', .42), ('tables', 'd', 'table_small', .45), ('tablesd', 'd', 'table_small_decorated_A', .45), ('broken', 'd', 'table_medium_broken', .42), ('chairw', 'd', 'chair', .45), ('stool', 'd', 'stool', .45),
                     ('trunk', 'd', 'trunk_large_A', .45), ('trunkb', 'd', 'trunk_medium_B', .45), ('pillar', 'd', 'pillar', .5), ('pillard', 'd', 'pillar_decorated', .5), ('bed', 'd', 'bed_decorated', .40), ('coins1', 'd', 'coin_stack_small', .5), ('coins2', 'd', 'coin_stack_medium', .55), ('coins3', 'd', 'coin_stack_large', .55), ('swords', 'd', 'sword_shield', .45), ('swordsg', 'd', 'sword_shield_gold', .45), ('swordsb', 'd', 'sword_shield_broken', .45), ('keyring', 'd', 'keyring', .5), ('candles', 'd', 'candle_triple', .5), ('platef', 'd', 'plate_food_A', .42), ('bottle', 'd', 'bottle_B_green', .42), ('bottleb', 'd', 'bottle_A_labeled_brown', .42),
                     ('column', 'd', 'column', .5), ('barrier', 'd', 'barrier', .5), ('grate', 'd', 'floor_tile_big_grate', .5), ('stairs', 'd', 'stairs_wide', .36), ('stairsw', 'd', 'stairs_wood', .36),
                     ('grave_a', 'h', 'grave_A', .45), ('grave_b', 'h', 'grave_B', .45), ('gravestone', 'h', 'gravestone', .45), ('gravex', 'h', 'grave_A_destroyed', .45), ('cross', 'h', 'gravemarker_A', .45), ('fence', 'h', 'fence', .5), ('fenceb', 'h', 'fence_broken', .5), ('postl', 'h', 'post_lantern', .45), ('postsk', 'h', 'post_skull', .45), ('lanternst', 'h', 'lantern_standing', .5), ('pumpkin', 'h', 'pumpkin_orange_jackolantern', .45), ('pumpkins', 'h', 'pumpkin_orange_small', .45), ('pumpkiny', 'h', 'pumpkin_yellow', .45), ('ribcage', 'h', 'ribcage', .45), ('skull', 'h', 'skull', .36), ('skullc', 'h', 'skull_candle', .36), ('bonea', 'h', 'bone_A', .45), ('boneb', 'h', 'bone_C', .45), ('shrine', 'h', 'shrine_candles', .45), ('plaque', 'h', 'plaque_candles', .42), ('bench', 'h', 'bench', .5), ('benchd', 'h', 'bench_decorated', .5),
                     ('arch', 'h', 'arch', .5), ('pillarh', 'h', 'pillar', .45), ('crypt', 'h', 'crypt', .5), ('dead_a', 'h', 'tree_dead_large_decorated', .6), ('dead_b', 'h', 'tree_dead_medium', .6), ('dead_c', 'h', 'tree_dead_small', .6),
                     ('anvil', 't', 'anvil', .45), ('blueprint', 't', 'blueprint', .45), ('map', 't', 'map', .45), ('bucket', 't', 'bucket_metal', .36), ('journal', 't', 'journal_open', .5), ('rope', 't', 'rope_bundle_B', .5), ('saw', 't', 'saw', .4), ('lantern', 't', 'lantern', .4),
                     ('stove', 'k', 'stove_multi_decorated', .42), ('counterk', 'k', 'kitchencounter_straight_A_decorated', .42), ('fridge', 'k', 'fridge_A', .42), ('sink', 'k', 'kitchencounter_sink', .42), ('stew', 'k', 'pot_B_stew', .5), ('menub', 'k', 'menu', .5), ('kt_table', 'k', 'table_round_A', .40), ('stewbowl', 'k', 'food_stew', .5), ('crateh', 'k', 'crate_ham', .42), ('cratec', 'k', 'crate_cheese', .42),
                     ('couch', 'u', 'couch_pillows', .42), ('armchair', 'u', 'armchair_pillows', .42), ('lamp', 'u', 'lamp_standing', .42), ('cabinet', 'u', 'cabinet_medium_decorated', .42), ('shelfb', 'u', 'shelf_B_large_decorated', .45), ('cactus', 'u', 'cactus_medium_A', .5), ('frame', 'u', 'pictureframe_large_A', .5), ('bookset', 'u', 'book_set', .5)): one(n, k, src, s)
for v, c in enumerate(('red', 'blue', 'green', 'yellow', 'white')): one('ban%d' % v, 'd', 'banner_shield_' + c, .5, ao=.3); one('bat%d' % v, 'd', 'banner_triple_' + c, .5, ao=.3)
for n, src, s in (('pine_a', 'tree_pine_orange_medium', .55), ('pine_b', 'tree_pine_yellow_medium', .55), ('pine_c', 'tree_pine_orange_small', .55)): m = new(n); m.piv[15] = [0, 0, 0, WIND]; m.limb = 15; m.kit('h', src, (0, 0, 0), s); m.limb = 0
for n, src, s in (('tree_a', 'tree-large', 1.7), ('tree_b', 'tree-small', 1.7)): m = new(n); m.piv[15] = [0, 0, 0, WIND]; m.limb = 15; m.kit('s', src, (0, 0, 0), s); m.limb = 0
def rug(name, w, d, base, trim, inner):   # un tapis : un galon, un cadre, des franges
    m = new(name, ground=0, ao=0); m.box(0, 0, 0, w, .012, d, trim, .004); m.box(0, .004, 0, w - .10, .014, d - .10, base, 0); m.box(0, .008, 0, w - .26, .014, d - .26, trim, 0); m.box(0, .012, 0, w - .30, .014, d - .30, inner, 0)
    for i in range(3): m.push(((i - 1) * w * .24, .016, 0), ry=45); m.box(0, 0, 0, .15, .014, .15, trim, 0); m.box(0, .003, 0, .10, .014, .10, base, 0); m.pop()
    for i in range(int(d / .07)): [m.box(q * (w / 2 + .025), 0, -d / 2 + .05 + i * .07, .05, .008, .03, 'cream', 0) for q in (-1, 1)]
rug('rug_a', 1.36, .92, 'brick', 'gold', 'brick'); rug('rug_b', 1.5, 1.0, 'navy', 'sand', 'slate')
m = new('bush'); m.piv[15] = [0, 0, 0, WIND]; m.limb = 15; [m.sphere(x, .13, z, r, 'leaf', 9, .85) for x, z, r in ((-.3, 0, .24), (0, .05, .27), (.3, -.03, .23))]; m.limb = 0
def flame(m, x, y, z, s=1): m.pivot(9, x, y, z, FLAME); m.lathe(x, z, [(.05 * s, y), (.09 * s, y + .08 * s), (.05 * s, y + .20 * s), (0, y + .32 * s)], 'flame', 8); m.limb = 0
m = new('torch'); m.kit('d', 'torch_mounted', (0, 1.05, 0), .5); flame(m, 0, 1.32, .16, 1)
m = new('brazier'); m.lathe(0, 0, [(.16, 0), (.06, .10), (.06, .5), (.24, .66), (.26, .72)], 'dark', 12); m.cyl(0, .68, 0, .22, .04, 'ember', seg=12); flame(m, 0, .70, 0, 1.7)
m = new('candelabra'); m.cyl(0, 0, 0, .14, .04, 'gold', seg=12); m.cyl(0, 0, 0, .025, .8, 'gold', seg=7); m.box(0, .76, 0, .5, .03, .03, 'gold', .01); [m.cyl(x, .79, 0, .03, .14, 'ivory', seg=7) or flame(m, x, .92, 0, .45) for x in (-.23, 0, .23)]

# --- ce qui bouge -----------------------------------------------------------------------------------------------------

def chest_(name, src, s=.55):
    m = new(name); m.kit('d', src, (0, 0, 0), s, only=(src,)); m.pivot(1, 0, .5 * s, -.56 * s, LID); m.kit('d', src, (0, 0, 0), s, only=(src + '_lid',)); m.limb = 0; m.box(0, .30 * s, 0, 1.3 * s, .22 * s, .8 * s, 'gold' if 'gold' in src else 'darkwood', .02); return m
chest_('chest', 'chest'); chest_('chestg', 'chest_gold', .62)
m = new('chestfill', ao=0); [m.push((R.uniform(-.24, .24), .30 + R.uniform(0, .07), R.uniform(-.14, .14)), rx=R.uniform(-40, 40), rz=R.uniform(-40, 40)) or m.cyl(0, 0, 0, .05, .018, 'gold', seg=9, base=True) or m.pop() for _ in range(18)]; m.sphere(.12, .37, .04, .05, 'neonr', 6); m.sphere(-.14, .37, -.03, .045, 'neonb', 6)
m = new('mimic'); s = .62; m.kit('d', 'chest', (0, .06, 0), s, only=('chest',)); [m.box(x, 0, z, .11, .09, .13, 'darkwood', .02) for x in (-.36, .36) for z in (-.22, .24)]; m.box(0, .36, 0, .86, .04, .60, 'berry', .01); [m.push((x, .40, .36), rx=8) or m.pyramid(0, 0, 0, .10, .14, .06, 'ivory') or m.pop() for x in (-.36, -.18, 0, .18, .36)]
m.push((0, .42, .20), rx=22); m.box(0, 0, .24, .26, .05, .52, 'coral', .02); m.pop(); m.pivot(1, 0, .06 + .5 * s, -.56 * s, LID); m.kit('d', 'chest', (0, .06, 0), s, only=('chest_lid',)); [m.push((x, .40, .40), rx=180) or m.pyramid(0, -.02, 0, .10, .15, .06, 'ivory') or m.pop() for x in (-.27, -.09, .09, .27)]
[m.sphere(a * .20, .84, .28, .11, 'white', 9) or m.sphere(a * .20, .85, .37, .05, 'black', 7) for a in (-1, 1)]; m.limb = 0
m = new('coffin'); m.kit('h', 'coffin', (0, 0, 0), .5, only=('coffin',)); m.box(0, .06, 0, .78, .1, 1.3, 'choco', .02); m.pivot(1, .5, .2, 0, HALF - 4); m.piv[1] = [-.5, .40, 0, 42]; m.kit('h', 'coffin', (0, 0, 0), .5, only=('coffin_lid',)); m.limb = 0      # le couvercle glisse de cote
m = new('spikes'); m.box(0, 0, 0, 1.72, .05, 1.72, 'dark', .02)
[m.cyl(x * .4, .05, z * .4, .10, .012, 'black', seg=10) for x in (-1.5, -.5, .5, 1.5) for z in (-1.5, -.5, .5, 1.5)]
m.pivot(1, 0, 0, 0, SPIKE); [m.cyl(x * .4, .06, z * .4, .075, .62, 'gum', .012, 9) or m.cyl(x * .4, .50, z * .4, .028, .19, 'white', .004, 7) for x in (-1.5, -.5, .5, 1.5) for z in (-1.5, -.5, .5, 1.5)]; m.limb = 0
m = new('boulder', ao=.2); m.pivot(1, 0, .72, 0, WHEEL); m.sphere(0, .72, 0, .72, 'card', 14, low=True); [m.push((0, .72, 0), rx=a, rz=b) or m.box(0, .69, 0, .30, .035, .22, 'cream', .01) or m.pop() for a, b in ((30, 20), (150, -40), (-80, 60), (200, 100))]; m.push((0, .72, 0), rx=-95, rz=-20); m.box(0, .68, 0, .5, .05, .12, 'silver', 0); m.pop(); m.limb = 0      # du carton, et son ruban adhesif
m = new('ramp'); m.faces([[(-.8, 0, .9), (.8, 0, .9), (.8, 1.0, -.6), (-.8, 1.0, -.6)], [(-.8, 0, .9), (-.8, 1.0, -.6), (-.8, 0, -.6)], [(.8, 0, .9), (.8, 0, -.6), (.8, 1.0, -.6)], [(.8, 0, -.6), (-.8, 0, -.6), (-.8, 1.0, -.6), (.8, 1.0, -.6)]], 'wood'); [m.box(x, 0, -.55, .12, 1.12, .12, 'darkwood', .01) for x in (-.8, .8)]; [m.box(a * .74, .02, .1, .1, .1, 1.5, 'darkwood', .01) for a in ()]
m = new('arrowface'); m.box(0, 0, 0, 1.0, 1.25, .28, 'stone', .05); m.box(0, .62, .15, .62, .10, .06, 'stone', .02); [m.sphere(a * .22, .82, .13, .10, 'black', 8) for a in (-1, 1)]; m.push((0, .34, .14), rx=90); m.cyl(0, -.02, 0, .20, .05, 'black', seg=14); m.torus(0, .02, 0, .20, .045, 'grey', 'y', 16, 6); m.pop(); m.pyramid(0, .52, .17, .18, .16, .1, 'stone')      # la face qui crache des fleches a ventouse
m = new('dart', ao=0); m.push((0, 0, 0), rx=90); m.cyl(0, .22, 0, .035, .05, 'red', .06, 8, base=True); m.cyl(0, -.22, 0, .012, .45, 'wood', seg=5); [m.push(ry=a) or m.box(0, -.24, 0, .09, .11, .008, 'red', 0) or m.pop() for a in (0, 90)]; m.pop()
m = new('firehead'); m.box(0, 0, 0, .5, .34, .4, 'dark', .04); m.sphere(0, .52, 0, .26, 'copper', 11, .95); m.box(0, .40, .24, .30, .20, .26, 'copper', .05); m.box(0, .46, .37, .20, .08, .02, 'black', 0); [m.sphere(a * .12, .64, .20, .05, 'neony', 6) or m.push((a * .12, .70, -.05), rx=-40) or m.cyl(0, 0, 0, .05, .24, 'gold', .01, 7) or m.pop() for a in (-1, 1)]; m.cyl(.30, .1, -.1, .09, .16, 'silver', seg=9); m.tube([(.30, .26, -.1), (.30, .5, -.12), (.15, .55, -.1)], .025, 'copper', 5)
for i in range(5):       # le pont : cinq planches qui tombent, chacune son tour (le jeu donne une instance par planche)
    pass
m = new('plank'); m.pivot(1, 0, 0, 0, FALL); m.box(0, .0, 0, .42, .07, 1.7, 'wood', .015); [m.box(0, .07, z, .43, .02, .05, 'darkwood', 0) for z in (-.7, .7)]; m.limb = 0
m = new('pit', ao=0); m.box(0, .004, 0, 2.6, .012, 3.4, 'black', 0); m.box(0, .010, 0, 2.4, .012, 3.2, 'night', 0); [m.push((x, .02, z), ry=a) or m.box(0, 0, 0, .5, .05, .34, c, .02) or m.pop() for x, z, a, c in ((-.8, -1.1, 20, 'cream'), (.5, -.9, -30, 'rose'), (-.3, 1.2, 60, 'sky'), (.8, 1.1, 10, 'cream'), (0, -.1, 80, 'mint'))]        # au fond, des matelas
m = new('bridgeside'); [m.box(x, 0, 0, .12, .62, .12, 'darkwood', .01) for x in (-1.25, 1.25)]; m.tube([(-1.25, .55, 0), (-.6, .42, 0), (0, .38, 0), (.6, .42, 0), (1.25, .55, 0)], .022, 'sand', 5)
m = new('lever'); m.box(0, 0, 0, .42, .30, .42, 'stone', .04); m.box(0, .30, 0, .26, .04, .26, 'dark', .01); m.pivot(1, 0, .32, 0, LEVER); m.cyl(0, .30, 0, .03, .52, 'silver', seg=8); m.sphere(0, .84, 0, .085, 'red', 9); m.limb = 0
m = new('pedestal'); m.cyl(0, 0, 0, .46, .12, 'stone', seg=20, bevel=.02); m.cyl(0, .12, 0, .38, .08, 'grey', seg=20, bevel=.02); m.box(0, .13, .42, .10, .05, .05, 'gold', 0)
m = new('talkdoor'); m.box(0, 0, 0, 1.9, 1.72, .22, 'darkwood', .05); m.box(0, .06, .04, 1.62, 1.54, .2, 'wood', .05); [m.box(x, .06, .145, .025, 1.5, .012, 'darkwood', 0) for x in (-.4, 0, .4)]; [m.sphere(a * .36, 1.18, .14, .17, 'ivory', 11, .8) or m.sphere(a * .33, 1.16, .27, .07, 'black', 8) or m.push((a * .36, 1.36, .20), rz=a * 10) or m.box(0, 0, 0, .40, .08, .09, 'choco', .02) or m.pop() for a in (-1, 1)]; m.sphere(0, .93, .20, .12, 'terra', 9); m.torus(0, .84, .28, .10, .025, 'gold', 'z', 14, 6)
m.box(0, .50, .13, .84, .16, .06, 'berry', .02); [m.pyramid(x, .62, .17, .09, -.07, .03, 'ivory') for x in ()]; m.pivot(1, 0, .40, .16, JAW); m.box(0, .34, .16, .92, .16, .12, 'choco', .03); m.limb = 0
m = new('cauldron'); m.lathe(0, 0, [(.18, .06), (.36, .18), (.40, .36), (.32, .52), (.36, .58)], 'dark', 16); m.cyl(0, .48, 0, .31, .04, 'neong', seg=16); [m.sphere(.28 * math.cos(a), .05, .28 * math.sin(a), .05, 'dark', 6) for a in (0.5, 2.6, 4.7)]
m = new('labtable'); m.kit('d', 'table_long', (0, 0, 0), .45, 90); [m.kit('d', n, (x, .45, z), .45) for n, x, z in (('bottle_A_green', -.6, -.1), ('bottle_C_brown', -.25, .12), ('bottle_B_green', .1, -.14), ('candle_triple', .7, 0))]; m.sphere(.42, .58, .08, .11, 'neonp', 9); m.cyl(.42, .45, .08, .05, .05, 'silver', seg=8); m.tube([(.42, .68, .08), (.5, .82, .06), (.2, .80, 0), (.12, .72, -.1)], .015, 'glass', 5)
m = new('books'); [m.pivot(i + 1, x, y, z, FLOAT) or m.push((x, y, z), ry=a, rz=12) or m.box(0, 0, 0, .30, .07, .22, c, .01) or m.box(.005, .01, .005, .30, .05, .21, 'ivory', 0) or m.pop() for i, (x, y, z, a, c) in enumerate(((-1.4, 1.1, .2, 20, 'red'), (-.5, 1.4, -.3, 70, 'blue'), (.4, 1.2, .4, 120, 'green'), (1.3, 1.45, 0, 200, 'purple'), (0, 1.7, .1, 260, 'orange')))]; m.limb = 0
m = new('fountain'); m.cyl(0, 0, 0, .95, .30, 'stone', seg=24, cap=False); m.torus(0, .30, 0, .92, .07, 'stone', 'y', 24, 7); m.cyl(0, .05, 0, .88, .16, 'water', seg=24); m.lathe(0, 0, [(.16, .1), (.10, .5), (.42, .74), (.44, .80)], 'stone', 16); m.cyl(0, .74, 0, .39, .03, 'water', seg=16); m.sphere(0, .92, 0, .12, 'gold', 9)
m = new('campfire'); [m.push((0, .04, 0), ry=a) or m.push((.20, .06, 0), rz=74) or m.cyl(0, -.3, 0, .055, .6, 'darkwood', seg=7, base=True) or m.pop() or m.pop() for a in (0, 72, 144, 216, 288)]; [m.sphere(.44 * math.cos(a), .05, .44 * math.sin(a), .09, 'grey', 6, low=True) for a in [i * .785 for i in range(8)]]; flame(m, 0, .08, 0, 2.6); m.box(.05, .05, .05, .1, .05, .1, 'ember', .01)
m = new('log'); m.push((0, .15, 0), rz=90); m.cyl(0, -.55, 0, .15, 1.1, 'brown', seg=10, base=True); m.cyl(0, .55, 0, .12, .005, 'sand', seg=10); m.pop()
def stall(name, a, b, goods):
    m = new(name); [m.box(x, 0, z, .07, 1.5 if z > 0 else 1.7, .07, 'darkwood', .01) for x in (-.85, .85) for z in (-.35, .35)]; m.box(0, 0, .30, 1.7, .50, .34, 'wood', .02); m.box(0, .50, .30, 1.8, .05, .44, 'darkwood', .01)
    for i in range(6): x = -.77 + i * .308; m.faces([[(x - .154, 1.72, -.42), (x - .154, 1.44, .62), (x + .154, 1.44, .62), (x + .154, 1.72, -.42)], [(x - .154, 1.44, .62), (x - .154, 1.34, .64), (x + .154, 1.34, .64), (x + .154, 1.44, .62)], [(x + .154, 1.72, -.42), (x + .154, 1.44, .62), (x - .154, 1.44, .62), (x - .154, 1.72, -.42)]], (a, b)[i % 2])
    goods(m); return m
def plush(m, x, y, z, s=.5): m.push((x, y, z), s=s); m.sphere(0, .16, 0, .17, 'dscale', 8); m.sphere(0, .15, .05, .14, 'dbelly', 7); m.sphere(0, .40, .04, .14, 'dscale', 8); m.box(0, .33, .16, .12, .09, .12, 'dscale', .03); [m.sphere(a * .07, .46, .15, .03, 'black', 5) or m.push((a * .16, .26, -.08), rz=-a * 50) or m.pyramid(0, 0, 0, .16, .22, .03, 'dwing') or m.pop() for a in (-1, 1)]; m.pop()
stall('merchant', 'red', 'cream', lambda m: ([m.kit('d', n, (x, .55, .3), .42) for n, x in (('bottle_A_brown', -.65), ('bottle_C_green', -.35), ('keyring', .0))], m.kit('t', 'compass_base', (.4, .60, .3), .5), m.kit('t', 'lantern', (.7, .55, .3), .35)))
stall('souvenirs', 'purple', 'yellow', lambda m: ([plush(m, x, .55, .3) for x in (-.62, -.3, .02)], [m.cyl(x, .55, .28, .06, .14, c, seg=9) for x, c in ((.35, 'red'), (.52, 'blue'), (.69, 'green'))]))
m = new('plushbin'); m.box(0, 0, 0, .8, .4, .6, 'gum', .02); m.box(0, .36, 0, .72, .05, .52, 'dark', 0); [plush(m, x, .36, z, .6) for x, z in ((-.2, -.1), (.17, .05), (-.05, .14))]
m = new('postcards'); m.cyl(0, 0, 0, .22, .04, 'dark', seg=12); m.cyl(0, 0, 0, .03, 1.2, 'silver', seg=7); m.pivot(1, 0, 0, 0, 1); [m.push(ry=a) or m.box(0, y, .16, .20, .15, .015, c, 0) or m.pop() for a in (0, 90, 180, 270) for y, c in ((.4, 'sky'), (.62, 'coral'), (.84, 'lime'))]; m.limb = 0
m = new('panorama')        # la toile peinte du balcon
m.box(0, .10, 0, 4.2, 1.7, .05, 'sky', 0); m.faces([[(-2.1, .1, .03), (2.1, .1, .03), (2.1, .55, .03), (.9, .85, .03), (0, .60, .03), (-1.1, .95, .03), (-2.1, .6, .03)]], 'purple'); m.faces([[(-2.1, .1, .035), (2.1, .1, .035), (2.1, .38, .035), (1.0, .52, .035), (-.4, .34, .035), (-2.1, .46, .035)]], 'leaf'); disc(m, 1.35, 1.35, .032, .20, 'neony', 16)
[disc(m, x, y, .033, r, 'white', 10) for x, y, r in ((-1.2, 1.45, .13), (-1.05, 1.48, .17), (-.86, 1.44, .12), (.3, 1.3, .1), (.42, 1.32, .13))]; m.box(-.1, .52, .04, .16, .34, .01, 'cream', 0); m.push((-.1, .86, .04)); m.faces([[(-.12, 0, 0), (.12, 0, 0), (0, .2, 0)]], 'red'); m.pop(); m.box(0, 1.78, 0, 4.4, .09, .10, 'darkwood', .01); m.box(0, .04, 0, 4.4, .09, .10, 'darkwood', .01); [m.push((a * 1.7, 0, -.02), rx=16) or m.box(0, 0, -.1, .09, 1.6, .07, 'wood', 0) or m.pop() for a in (-1, 1)]
m = new('rail'); [m.box(x, 0, 0, .12, .5, .12, 'stone', .02) for x in (-1.9, -.95, 0, .95, 1.9)]; m.box(0, .5, 0, 4.1, .09, .2, 'stone', .02)
m = new('telescope'); [m.push(ry=a) or m.push((0, .62, 0), rx=20) or m.box(0, -.64, 0, .05, .64, .05, 'wood', 0) or m.pop() or m.pop() for a in (0, 120, 240)]; m.push((0, .70, 0), rx=-76); m.cyl(0, -.32, 0, .05, .30, 'gold', seg=10, base=True); m.cyl(0, -.05, 0, .075, .42, 'copper', seg=10, base=True); m.pop(); m.box(.12, .36, .06, .13, .17, .1, 'red', .01)       # (un sou la minute)
m = new('goldheap'); m.lathe(0, 0, [(1.1, 0), (.8, .22), (.42, .55), (0, .78)], 'gold', 16); [m.push((q * math.cos(a), .80 * (1 - q / 1.12) + .02, q * math.sin(a)), rx=R.uniform(-50, 50), rz=R.uniform(-50, 50)) or m.cyl(0, 0, 0, .085, .03, R.choice(['gold', 'yellow', 'gold']), seg=9, base=True) or m.pop() for a, q in [(R.uniform(0, 6.28), R.uniform(.15, 1.1)) for _ in range(34)]]; m.sphere(.4, .45, .3, .1, 'neonr', 7); m.sphere(-.3, .5, .35, .09, 'neonb', 7); m.sphere(0, .3, .8, .09, 'neong', 7); m.kit('d', 'chest', (-.75, 0, -.35), .42, 40); m.box(.75, .32, .62, .34, .20, .02, 'cream', 0); m.box(.75, 0, .61, .04, .36, .03, 'wood', 0); text(m, 'LOUE', .75, .38, .635, .08, 'red', .01)
m = new('arenaring'); [m.push((1.75 * math.cos(a), 0, 1.75 * math.sin(a)), ry=-math.degrees(a) + 90) or m.box(0, 0, 0, .80, .34, .10, 'wood', .01) or m.box(0, .34, 0, .84, .05, .14, 'darkwood', .01) or m.box(-.4, 0, 0, .1, .5, .14, 'darkwood', .01) or m.pop() for a in [i * math.pi / 7 for i in range(14)] if abs(math.sin(a)) > .5]
m = new('bleachers'); [m.box(0, i * .22, -i * .34, 3.6, .22, .36, 'wood', .01) for i in range(3)]; [m.kit('h', 'skull', (x, (i + 1) * .22, -i * .34), .22, R.uniform(-20, 20)) for i in range(3) for x in (-1.5, -1.0, -.45, .1, .7, 1.3) if R.random() < .75]
m = new('throne'); m.box(0, 0, 0, .9, .34, .8, 'purple', .04); m.box(0, .34, -.32, .92, 1.15, .16, 'purple', .04); m.box(0, .40, -.24, .66, .9, .06, 'berry', .03); [m.box(a * .42, .34, 0, .14, .26, .7, 'purple', .03) or m.sphere(a * .42, 1.52, -.32, .09, 'gold', 8) or m.kit('h', 'skull', (a * .42, .58, .28), .22) for a in (-1, 1)]; m.box(0, .33, .06, .64, .06, .6, 'berry', .02)
m = new('divan'); m.box(0, .14, 0, 1.7, .22, .72, 'berry', .06); m.push((-.62, .30, 0), rz=22); m.box(0, 0, 0, .5, .20, .70, 'berry', .06); m.pop(); [m.cyl(x, 0, z, .05, .16, 'gold', seg=7) for x in (-.7, .7) for z in (-.26, .26)]; m.box(.55, .36, 0, .3, .10, .26, 'white', .02); m.box(.55, .44, 0, .12, .08, .04, 'white', 0)       # et sa boite de mouchoirs
m = new('tissues', ao=.1); [m.push((x, .02, z), ry=a, rx=10) or m.sphere(0, .05, 0, .08, 'white', 6, .7, low=True) or m.pop() for x, z, a in ((0, 0, 0), (.25, .1, 30), (-.2, .18, 60), (.1, -.22, 10))]
m = new('drapes'); [m.push((x, 0, 0)) or m.lathe(0, 0, [(.13, 0), (.10, .8), (.12, 1.75)], 'berry', 8) or m.pop() for x in (-1.4, -1.2, -1.0, 1.0, 1.2, 1.4)]; m.box(0, 1.70, 0, 3.2, .26, .24, 'berry', .04); m.box(0, 1.66, .02, 3.2, .06, .26, 'gold', .01)      # le rideau du final
m = new('gatebars', ground=0); m.pivot(1, 0, 0, 0, GATE); [m.box(x, 0, 0, .06, 1.24, .06, 'dark', .01) or m.pyramid(x, 0, 0, .06, -.08, .06, 'dark') for x in (-.4, -.2, 0, .2, .4)]; [m.box(0, y, 0, .96, .06, .05, 'dark', .01) for y in (.3, .8)]; m.limb = 0
m = new('hay'); m.box(0, 0, 0, .9, .42, .5, 'straw', .04); [m.box(x, -.005, 0, .04, .435, .515, 'brown', 0) for x in (-.25, .25)]
m = new('dirt', ao=.1); [m.sphere(x, .01, z, r, 'soil', 7, .35, low=True) for x, z, r in ((0, 0, .13), (.16, .08, .09), (-.14, .1, .08))]; m.push((.05, .05, -.12), ry=30); m.box(0, 0, 0, .16, .012, .11, 'ivory', 0); m.pop()
m = new('gear', ao=.1); m.push((0, .16, 0), rx=-62); m.torus(0, 0, 0, .11, .035, 'silver', 'y', 14, 6); [m.push(ry=a) or m.box(.15, -.03, 0, .06, .06, .05, 'silver', .01) or m.pop() for a in range(0, 360, 45)]; m.pop()

# --- les coulisses ----------------------------------------------------------------------------------------------------

m = new('lockers'); [m.box(x, 0, 0, .40, 1.05, .34, c, .015) or [m.box(x, .84 + i * .05, .175, .22, .018, .01, 'dark', 0) for i in range(3)] or m.box(x + .13, .5, .175, .03, .09, .02, 'silver', 0) for x, c in ((-.62, 'teal'), (-.21, 'teal'), (.20, 'orange'), (.61, 'teal'))]; m.kit('h', 'skull', (.2, 1.05, 0), .24)
m = new('coffee'); m.box(0, 0, 0, .56, 1.15, .44, 'red', .04); m.box(0, .40, .20, .36, .30, .06, 'black', .01); m.cyl(0, .41, .19, .05, .10, 'white', .06, 8); m.box(0, .82, .225, .40, .18, .01, 'neony', 0); text(m, 'CAFE', 0, .86, .235, .09, 'choco', .008)
m = new('clockin'); m.box(0, .5, 0, .30, .42, .14, 'slate', .02); disc(m, 0, .78, .075, .10, 'white', 16); m.box(0, .78, .08, .015, .07, .008, 'black', 0); m.box(.02, .78, .08, .05, .015, .008, 'black', 0); m.box(0, .56, .075, .20, .04, .01, 'black', 0); m.box(0, 0, -.02, .08, .5, .06, 'dark', 0)       # la pointeuse
m = new('board'); m.box(0, .40, 0, 1.3, .62, .05, 'wood', .01); m.box(0, .45, .02, 1.2, .52, .03, 'green', 0); text(m, '0', -.36, .56, .045, .28, 'white', .01); [m.box(.16, .80 - i * .10, .04, .52 - .1 * (i % 2), .03, .008, 'white', 0) for i in range(3)]      # « 0 jour sans accident »
m = new('vanity'); m.box(0, 0, 0, 1.2, .44, .42, 'rose', .03); m.box(0, .5, -.16, .92, .62, .05, 'gold', .02); m.box(0, .54, -.13, .80, .54, .02, 'cyan', 0); [m.sphere(x, y, -.10, .035, 'lamp', 6) for x, y in [(-.44, .56 + i * .16) for i in range(4)] + [(.44, .56 + i * .16) for i in range(4)] + [(-.2 + i * .2, 1.13) for i in range(3)]]; m.cyl(.3, .44, .05, .05, .09, 'gum', seg=8); m.kit('h', 'skull', (-.3, .44, .06), .22, 15)
m = new('rack'); [m.box(x, 0, 0, .05, 1.1, .05, 'silver', 0) or m.box(x, 0, 0, .06, .05, .5, 'silver', 0) for x in (-.75, .75)]; m.box(0, 1.08, 0, 1.55, .04, .04, 'silver', 0); [m.push((x, .36, 0), rz=R.uniform(-3, 3)) or m.box(0, 0, 0, .12, .68, .38, c, .03, .8) or m.pop() for x, c in zip((-.6, -.42, -.24, -.06, .12, .30, .48, .64), ('red', 'navy', 'purple', 'green', 'dark', 'orange', 'cream', 'berry'))]
m = new('workbench'); m.box(0, .36, 0, 1.5, .08, .6, 'wood', .02); [m.box(x, 0, z, .09, .36, .09, 'darkwood', .01) for x in (-.65, .65) for z in (-.22, .22)]; m.kit('t', 'blueprint', (-.35, .44, .02), .34); m.kit('t', 'saw', (.35, .47, .05), .36, 20, rx=90); m.kit('t', 'hammer', (.1, .48, -.15), .36, 0, rx=90); m.box(.55, .44, -.12, .22, .16, .2, 'red', .02)
m = new('grind'); m.kit('t', 'grindstone', (0, 0, 0), .42, only=('grindstone',)); m.pivot(1, 0, .336, 0, 6); m.kit('t', 'grindstone', (0, 0, 0), .42, only=('grindstone_wheel',)); m.limb = 0
m = new('cot'); m.box(0, .22, 0, .62, .08, 1.4, 'white', .03); [m.box(x, 0, z, .05, .26, .05, 'silver', 0) for x in (-.26, .26) for z in (-.62, .62)]; m.box(0, .30, -.48, .46, .08, .28, 'sky', .03); m.box(0, .29, .2, .64, .04, .9, 'mint', .015); m.box(0, .22, -.70, .62, .42, .04, 'silver', .01)
m = new('aid'); m.box(0, .55, 0, .5, .46, .16, 'white', .02); m.box(0, .62, .085, .10, .30, .01, 'red', 0); m.box(0, .72, .085, .30, .10, .01, 'red', 0); m.box(0, 0, -.03, .3, .55, .1, 'silver', .01)
m = new('desk'); m.box(0, .42, 0, 1.3, .06, .62, 'wood', .02); [m.box(a * .48, 0, 0, .30, .42, .56, 'darkwood', .01) for a in (-1, 1)]; [m.box(-.38 + R.uniform(-.02, .02), .48 + i * .025, .02, .30, .022, .40, ('white', 'cream')[i % 2], 0) for i in range(12)]; [m.box(.0 + R.uniform(-.02, .02), .48 + i * .025, -.05, .28, .022, .36, ('cream', 'rose')[i % 2], 0) for i in range(6)]; m.cyl(.42, .48, .1, .05, .10, 'red', seg=8); m.box(.40, .48, -.14, .20, .13, .10, 'brass' if False else 'gold', .02)
m = new('crystals'); m.box(0, .36, 0, 1.6, .06, .5, 'purple', .02); [m.box(x, 0, 0, .1, .36, .4, 'purple', .01) for x in (-.7, .7)]; [m.cyl(x, .42, 0, .13, .07, 'gold', .10, 10) or m.sphere(x, .62, 0, .16, c, 11) for x, c in ((-.5, 'neonb'), (0, 'neonp'), (.5, 'neong'))]      # la regie : trois boules de cristal
m = new('blackboard'); [m.push((x, 0, 0), rz=-a) or m.box(0, 0, 0, .05, 1.2, .05, 'wood', 0) or m.pop() for x, a in ((-.55, 4), (.55, -4))]; m.box(0, .42, .03, 1.2, .68, .04, 'darkwood', .01); m.box(0, .46, .05, 1.1, .60, .02, 'slate', 0); m.push((-.28, .52, .065), s=.4); [m.tube([(0, .1, 0), (0, .7, 0)], .03, 'white', 4), m.tube([(-.3, .55, 0), (.3, .55, 0)], .03, 'white', 4), m.torus(0, .9, 0, .16, .03, 'white', 'z', 12, 4), m.tube([(-.22, -.2, 0), (0, .1, 0), (.22, -.2, 0)], .03, 'white', 4)]; m.pop(); [m.box(.25, .92 - i * .12, .065, .4, .025, .008, 'white', 0) for i in range(4)]
m = new('spot'); [m.push(ry=a) or m.push((0, .9, 0), rx=16) or m.box(0, -.92, 0, .04, .92, .04, 'dark', 0) or m.pop() or m.pop() for a in (0, 120, 240)]; m.push((0, 1.0, 0), rx=60); m.cyl(0, -.12, 0, .14, .28, 'black', .18, 12, base=True); m.cyl(0, .16, 0, .15, .01, 'lamp', seg=12); m.pop()
m = new('smoke'); m.box(0, 0, 0, .5, .32, .7, 'dark', .04); m.push((0, .20, .36), rx=90); m.cyl(0, 0, 0, .10, .16, 'silver', .13, 10); m.pop(); m.box(0, .32, -.1, .2, .05, .3, 'yellow', .01)
m = new('tunnel', ground=0); [m.box(a * .62, 0, 0, .12, 1.2, 3.0, 'berry', .02) for a in (-1, 1)]; [m.box(0, 1.2, z, 1.36, .10, .12, 'gold', .02) for z in (-1.4, 0, 1.4)]       # le raccourci : deux rideaux
m = new('sofa_b'); m.kit('u', 'couch_pillows', (0, 0, 0), .42); m.kit('d', 'plate_food_B', (.3, .24, .05), .3)
m = new('wetfloor'); m.push((0, 0, 0), rx=0); m.faces([[(-.16, 0, .14), (.16, 0, .14), (.09, .46, 0), (-.09, .46, 0)], [(.16, 0, -.14), (-.16, 0, -.14), (-.09, .46, 0), (.09, .46, 0)]], 'yellow'); m.pop(); text(m, '!', 0, .10, .125, .20, 'black', .02)
m = new('propbin'); m.box(0, 0, 0, 1.0, .46, .6, 'wood', .02); m.box(0, .42, 0, .9, .05, .5, 'dark', 0); m.kit('kn', 'sword_1handed', (-.25, .40, 0), .4, 20, rz=18); m.kit('ba', 'axe_1handed', (.1, .46, .05), .4, 0, rz=-14); m.kit('kn', 'shield_round_color', (.32, .50, 0), .4, 30, rx=-20)
m = new('sleepcat'); m.sphere(0, .13, 0, .18, 'orange', 9, .7); m.sphere(.16, .16, .08, .10, 'orange', 8); [m.pyramid(.16 + a * .05, .23, .08, .05, .07, .03, 'orange') for a in (-1, 1)]; m.torus(-.05, .06, .1, .16, .035, 'orange', 'y', 14, 5, 60, 260)

# --- la taverne, la boutique, dehors ----------------------------------------------------------------------------------

m = new('bar'); m.box(0, 0, 0, 2.6, .50, .42, 'wood', .02); [m.box(x, .04, .215, .56, .40, .02, 'darkwood', .01) for x in (-.95, -.32, .32, .95)]; m.box(0, .50, 0, 2.75, .06, .56, 'darkwood', .02); [m.kit('ba', 'mug_full', (x, .56, .08), .42) for x in (-.9, -.6, .5)]; m.kit('d', 'plate_food_A', (.95, .56, 0), .36)
m = new('booth'); m.box(0, 0, 0, 1.3, .55, .7, 'red', .03); m.box(0, .55, 0, 1.36, .05, .78, 'gold', .02); [m.box(a * .6, .6, 0, .09, .85, .6, 'red', .02) for a in (-1, 1)]; m.prism(0, 1.45, 0, 1.5, .42, .9, 'purple', side='yellow'); m.box(0, .10, .36, .9, .32, .02, 'yellow', 0); text(m, 'TICKETS', 0, .19, .375, .13, 'red', .012); m.box(.3, .60, .2, .26, .12, .2, 'silver', .02)
m = new('till'); m.box(0, 0, 0, 1.6, .5, .5, 'purple', .02); m.box(0, .5, 0, 1.7, .05, .6, 'gold', .02); m.box(-.3, .55, 0, .36, .20, .28, 'gold', .03); m.box(-.3, .70, -.1, .30, .16, .08, 'gold', .02); m.box(-.3, .73, -.055, .22, .09, .01, 'neong', 0); plush(m, .4, .55, 0, .6)
m = new('photoboard')       # on passe la tete dans le trou
m.box(0, .06, 0, 1.4, 1.35, .06, 'sky', .02); m.push((0, .06, .04)); m.faces([[(-.7, 0, 0), (.7, 0, 0), (.7, .3, 0), (-.7, .42, 0)]], 'leaf'); m.sphere(-.3, .5, 0, .30, 'dscale', 12, 1.2) if False else None; m.pop(); disc(m, .28, 1.02, .034, .15, 'black', 14); m.box(.28, .30, .035, .34, .56, .012, 'silver', 0); m.box(.28, .34, .045, .08, .46, .006, 'red', 0); [disc(m, -.3, y, .036, r, c, 14) for y, r, c in ((.5, .30, 'dscale'), (.46, .20, 'dbelly'), (.98, .20, 'dscale'))]; [disc(m, -.3 + a * .08, 1.04, .040, .04, 'black', 8) for a in (-1, 1)]; [m.push((a * .5, 0, -.1), rx=14) or m.box(0, 0, 0, .06, 1.1, .05, 'wood', 0) or m.pop() for a in (-1, 1)]
m = new('signpost'); m.box(0, 0, 0, .10, 1.7, .10, 'darkwood', .01); m.push((.32, 1.25, .04), rz=4); m.box(0, 0, 0, .95, .30, .06, 'wood', .02); text(m, 'DONJON', 0, .08, .04, .15, 'cream', .012); m.pop(); m.push((-.28, .86, .04), rz=-5); m.box(0, 0, 0, .78, .24, .06, 'wood', .02); text(m, 'SORTIE', 0, .06, .04, .12, 'cream', .012); m.pop()
m = new('bigsign'); [m.box(x, 0, 0, .16, 2.5, .16, 'darkwood', .02) for x in (-1.8, 1.8)]; m.box(0, 1.75, 0, 4.0, .85, .14, 'darkwood', .04); m.box(0, 1.82, .05, 3.8, .70, .08, 'berry', .02); text(m, 'DONJON SARL', 0, 1.98, .11, .38, 'neony', .05); [m.sphere(-1.8 + i * .3, y, .10, .035, 'lamp', 5) for i in range(13) for y in (1.84, 2.50)]
m = new('torchpole'); m.box(0, 0, 0, .10, 1.2, .10, 'darkwood', .01); m.cyl(0, 1.2, 0, .09, .12, 'dark', .12, 9); flame(m, 0, 1.28, 0, 1.2)
m = new('cart'); m.box(0, .34, 0, 1.3, .10, .8, 'wood', .02); [m.box(0, .44, z, 1.3, .26, .06, 'wood', .01) for z in (-.38, .38)]; m.box(-.63, .44, 0, .06, .26, .8, 'wood', .01); [m.push((x, .28, z), rx=90) or m.torus(0, 0, 0, .26, .035, 'darkwood', 'y', 16, 5) or [m.push(ry=a) or m.box(0, -.02, 0, .5, .035, .04, 'darkwood', 0) or m.pop() for a in (0, 45, 90, 135)] or m.pop() for x in (-.38, .38) for z in (-.47, .47)]; m.box(.95, .36, 0, .8, .06, .06, 'darkwood', .01); [m.kit('d', 'barrel_small', (x, .44, z), .42) for x, z in ((-.3, -.12), (.2, .1))]
for i, (k, src, s) in enumerate((('s', 'building-type-b', 2.3), ('s', 'building-type-h', 2.3), ('s', 'building-type-m', 2.3), ('s', 'building-type-e', 2.3))): one('bld%d' % i, k, src, s)
one('rock_a', 'v', 'rock-a', 2.2); one('rock_b', 'v', 'rock-b', 2.2)
one('tent', 'v', 'tent-canvas', 2.0)
m = new('forsale'); m.box(0, 0, 0, .08, .9, .08, 'wood', .01); m.box(0, .5, .05, 1.0, .5, .05, 'white', .02); quad(m, 0, .56, .078, .84, .38, 'neony'); text(m, 'CHANTIER', 0, .70, .085, .085, 'red', .01)
m = new('digsite'); [m.sphere(x, 0, z, r, c, 8, .6, low=True) for x, z, r, c in ((-.5, 0, .5, 'soil'), (.2, .2, .4, 'soil'), (.1, -.3, .36, 'grey'))]; m.kit('t', 'pickaxe', (.5, .35, 0), .5, 0, rz=24); m.kit('t', 'shovel', (-.4, .55, .1), .5, 40, rz=-14)
m = new('cave'); [m.sphere(x, y, z, r, c, 9, .8, low=True) for x, y, z, r, c in ((-1.4, .3, 0, 1.0, 'stone'), (1.4, .3, 0, 1.0, 'grey'), (0, 1.7, -.2, 1.1, 'stone'), (-.8, 1.3, -.1, .8, 'grey'), (.8, 1.3, -.1, .8, 'stone'), (-2.1, .1, .3, .6, 'grey'), (2.1, .1, .3, .7, 'stone'))]; m.box(0, 0, .28, 1.3, 1.25, .5, 'black', .1); m.box(.5, 1.7, .5, .8, .1, .6, 'olive', .04)
# la grande lettre de chaque salle, les bulles
m = new('bat', ao=0); m.sphere(0, 0, 0, .10, 'purple', 7); [m.pivot(1 if a < 0 else 2, 0, 0, 0, 43 if a < 0 else 44) or m.faces([[(a * .05, .03, .05), (a * .40, .12, 0), (a * .34, -.02, -.12), (a * .05, 0, -.08)], [(a * .05, 0, -.08), (a * .34, -.02, -.12), (a * .40, .12, 0), (a * .05, .03, .05)]], 'purple') for a in (-1, 1)]; m.limb = 0; [m.sphere(a * .04, .03, .09, .018, 'neony', 4) for a in (-1, 1)]
m = new('truemonster'); [m.sphere(0, y, 0, r, 'grape', 12, 1.0) for y, r in ((.55, .55),)]; m.sphere(0, .66, .40, .22, 'white', 12); m.sphere(0, .66, .57, .10, 'black', 9); m.box(0, .26, .44, .5, .12, .12, 'black', .03); [m.pyramid(x, .34, .50, .08, -.10, .04, 'white') for x in (-.16, 0, .16)]; [m.push((a * .3, 1.0, 0), rz=-a * 24) or m.cyl(0, 0, 0, .08, .3, 'ivory', .01, 8) or m.pop() or m.sphere(a * .56, .4, .1, .16, 'grape', 8) or m.sphere(a * .26, .08, .12, .18, 'grape', 8, .7) for a in (-1, 1)]

# --- les icones -------------------------------------------------------------------------------------------------------

icons.make(new); icon = icons.icon
icon('skull', lambda m: m.kit('h', 'skull', (0, .06, 0), .95)); icon('bones', lambda m: (m.push((0, .5, 0), rz=38), m.kit('h', 'bone_C', (0, 0, 0), .85), m.pop(), m.push((0, .5, .05), rz=-38), m.kit('h', 'bone_C', (0, 0, 0), .85), m.pop()))
icon('fight', lambda m: [m.push((0, .5, 0), rz=a) or m.kit('kn', 'sword_1handed', (0, -.32, 0), .62) or m.pop() for a in (-42, 42)]); icon('trap', lambda m: (m.box(0, .02, 0, .9, .12, .5, 'dark', .03), [m.cyl(x, .14, 0, .13, .66, 'gum', .02, 10) for x in (-.29, 0, .29)]))
icon('puzzle', lambda m: (m.box(-.02, .12, 0, .62, .62, .22, 'purple', .04), m.sphere(-.02, .80, 0, .14, 'purple', 10), m.sphere(.38, .42, 0, .14, 'purple', 10))); icon('rest', lambda m: (m.lathe(0, 0, [(.2, .06), (.32, .2), (.34, .56)], 'terra', 16), m.cyl(0, .5, 0, .31, .03, 'choco', seg=16), m.torus(.38, .34, 0, .13, .045, 'terra', 'z', 12, 6, -90, 90), [m.tube([(x, .62, 0), (x + .05, .74, 0), (x - .03, .86, 0), (x + .02, .98, 0)], .028, 'white', 5) for x in (-.12, .12)]))
icon('loot', lambda m: (m.kit('d', 'chest', (0, .05, 0), .52), m.cyl(0, .52, .33, .001, .001, 'gold') if False else None)); icon('final', lambda m: (m.push((0, .06, -.5), s=.62), m.sphere(0, .70, .5, .5, 'dscale', 14, .9), m.box(0, .42, .92, .56, .34, .5, 'dscale', .10, .85), [m.sphere(a * .28, .92, .86, .16, 'white', 10) or m.sphere(a * .30, .92, 1.0, .08, 'black', 8) or m.sphere(a * .13, .70, 1.16, .06, 'dark', 6) or m.push((a * .26, 1.08, .3), rx=-20, rz=-a * 18) or m.cyl(0, 0, 0, .09, .44, 'ivory', .01, 8) or m.pop() for a in (-1, 1)], m.pop()))
icon('eye', lambda m: (m.push((0, .5, 0), s=(1, .62, .5)), m.sphere(0, 0, 0, .48, 'white', 16), m.pop(), m.sphere(0, .5, .16, .18, 'blue', 12), m.sphere(0, .5, .29, .09, 'black', 9))); icon('doubt', lambda m: (m.torus(0, .72, 0, .2, .075, 'orange', 'z', 16, 7, -80, 170), m.box(0, .3, 0, .15, .24, .15, 'orange', .03), m.sphere(0, .13, 0, .10, 'orange', 9)))
icon('mask', lambda m: [m.push((x, .5, z), rz=r, s=(1, 1.25, .5)) or m.sphere(0, 0, 0, .29, c, 14) or m.pop() or m.push((x, .5, z), rz=r) or [m.sphere(a * .11, .10, .13, .045, 'black', 7) for a in (-1, 1)] and None or m.tube([(.14 * math.cos(q), (-.04 + .11 * math.sin(q)) if k else (-.20 - .11 * math.sin(q)), .145) for q in [math.pi + math.pi * i / 6 for i in range(7)]], .022, 'black', 5) or m.pop() for x, z, r, c, k in ((-.18, 0, 10, 'gold', 1), (.22, -.1, -12, 'sky', 0))])
icon('bubble', lambda m: (m.push((0, .56, 0), s=(1.2, .9, .5)), m.sphere(0, 0, 0, .36, 'white', 16), m.pop(), m.push((-.18, .28, 0), rz=150), m.pyramid(0, 0, 0, .18, .26, .1, 'white'), m.pop(), [m.sphere(x, .56, .18, .05, 'dark', 7) for x in (-.18, 0, .18)])); icon('bat', lambda m: (m.sphere(0, .46, 0, .2, 'purple', 10), [m.faces([[(a * .1, .52, 0), (a * .62, .82, 0), (a * .54, .42, 0), (a * .36, .5, 0), (a * .24, .32, 0)][::a], [(a * .1, .52, 0), (a * .62, .82, 0), (a * .54, .42, 0), (a * .36, .5, 0), (a * .24, .32, 0)][::-a]], 'purple') or m.sphere(a * .08, .52, .17, .045, 'neony', 6) or m.pyramid(a * .10, .60, 0, .09, .16, .05, 'purple') for a in (-1, 1)]))
icon('ko', lambda m: (icons.face_(m, 'coral', 0), [m.push((a * .14, .6, .40), rz=q) or m.box(0, -.09, 0, .04, .18, .03, 'black', 0) or m.pop() for a in (-1, 1) for q in (45, -45)])); icon('fear', lambda m: (icons.face_(m, 'cyan', -1), [m.box(a * .30, .74, .28, .05, .20, .05, 'white', 0) for a in (-1, 1)])); icon('zzz', lambda m: [m.push((x, y, 0), rz=-8) or text(m, 'Z', 0, 0, 0, h, 'cyan', .08) or m.pop() for x, y, h in ((-.28, .06, .32), (.02, .34, .28), (.28, .66, .22))]); icon('wow', lambda m: (icons.face_(m, 'yellow', 1), [m.push((a * .14, .60, .38)) or m.extrude(star(5, .11, .05), .04, 'neonr', bevel=.008) or m.pop() for a in (-1, 1)]))
icon('gem', lambda m: m.lathe(0, 0, [(0, .08), (.36, .58), (.24, .82), (0, .82)], 'neonp', 8, smooth=False)); icon('house', lambda m: (m.box(0, .02, 0, .7, .46, .5, 'cream', .02), m.prism(0, .48, 0, .7, .36, .5, 'red', .08, 'cream'), m.box(0, .02, .25, .18, .3, .02, 'darkwood', 0))); icon('chain', lambda m: [m.push((x, .5, 0), rx=q, rz=0) or m.torus(0, 0, 0, .18, .055, 'gold', 'z', 16, 7) or m.pop() for x, q in ((-.27, 0), (0, 62), (.27, 0))]); icon('plan', lambda m: m.kit('t', 'blueprint', (0, .5, 0), .62, 0, rx=70)); icon('book', lambda m: (m.push((0, .5, 0), rx=60), m.box(0, -.05, 0, .86, .06, .6, 'red', .02), [m.box(a * .2, .0, 0, .38, .07, .54, 'ivory', .02) for a in (-1, 1)], m.pop()))
icon('beer', lambda m: m.kit('ba', 'mug_full', (0, .12, 0), 1.3)); icon('bag', lambda m: plush(m, 0, .05, 0, 1.6)); icon('crystal', lambda m: (m.cyl(0, .04, 0, .3, .16, 'gold', .2, 12), m.sphere(0, .56, 0, .38, 'neonp', 16))); icon('torch', lambda m: (m.push((0, .42, 0), rz=-14), m.cyl(0, -.4, 0, .06, .55, 'brown', seg=8), m.cyl(0, .12, 0, .13, .14, 'dark', .16, 10), m.lathe(0, 0, [(.12, .24), (.2, .38), (.1, .6), (0, .82)], 'flame', 10), m.pop()))
icon('gear', icons.gear); icon('flag', lambda m: (m.box(-.3, 0, 0, .06, 1.0, .06, 'wood', .01), m.box(.05, .5, 0, .66, .42, .04, 'red', .01), m.kit('h', 'skull', (.05, .52, .03), .36)))


# --- moins de triangles pour les pieces fixes des kits ----------------------------------------------------------------

def lighten():
    for m in ALL:
        n = sum(len(i) for i in m.I)
        if m.piv[0][3] == 100 or n < 350 or m.name.startswith('i_'): continue
        V, N, C, L, I = m.arrays(); K = C.copy(); K[:, 2] += 0
        V, N, C, L, I = simplify(V, N, C, L, I, max(.30, min(.75, 420 / n)), .012); m.V, m.N, m.C, m.L, m.I = [V], [N], [C], [L], [I]
lighten()
_bc = rig.build_clips
def clips(): _bc(); dragon_clips()
rig.build_clips = clips
