"""models.py -- tous les modeles de Korin Arcade : kits de Kenney et de KayKit (CC0), et pieces faites ici avec meshlib.

Une piece est centree sur son emprise, posee en y = 0, sa face vers +z. Elle est dessinee a l'echelle des kits, puis tout
est agrandi de S : une case du jeu fait 1. Membres : 1 a 4 jambes et bras (world.cpp, poses), 8 et 9 les personnages des
ecrans qui bougent, 5 a 7 selon la piece.
"""
import math, os, random
import numpy as np
from meshlib import *
from meshlib import KITS, KIT
from glb import GLB

S = 1.3
ALL = []


class Piece(Model):
    """(rien n'est rendu : les appels s'enchainent par « or » dans une liste)"""


for _f in ('push', 'pop', 'pivot', 'kit', 'faces', 'box', 'cyl', 'lathe', 'sphere', 'torus', 'tube', 'prism', 'pyramid', 'extrude'):
    def _w(self, *a, _g=getattr(Model, _f), **k): _g(self, *a, **k)
    setattr(Piece, _f, _w)


_kit = Piece.kit
def _soft(self, k, *a, **q):    # (un kit absent : la piece est notee incomplete, pack.py --add la refuse)
    if os.path.isdir('%s/%s' % (KITS, KIT[k])): _kit(self, k, *a, **q)
    else: self.partial = True
Piece.kit = _soft; Piece.partial = False


def new(name, s=S, **k):
    m = Piece(name, **k); m.push(s=s); ALL.append(m)
    m.piv[8] = [0, 0, 0, 20]; m.piv[9] = [0, 0, 0, 21]; m.piv[15] = [0, 0, 0, 5]
    return m


# --- lettres et dessins a plat ---------------------------------------------------------------------------------------
GL = {c: r.split('/') for c, r in (l.split(' ') for l in '''A .##./#..#/####/#..#/#..#
B ###./#..#/###./#..#/###.
C .###/#.../#.../#.../.###
D ###./#..#/#..#/#..#/###.
E ####/#.../###./#.../####
F ####/#.../###./#.../#...
G .###/#.../#.##/#..#/.###
H #..#/#..#/####/#..#/#..#
I ###./.#../.#../.#../###.
J ..##/...#/...#/#..#/.##.
K #..#/#.#./##../#.#./#..#
L #.../#.../#.../#.../####
M #...#/##.##/#.#.#/#...#/#...#
N #..#/##.#/#.##/#..#/#..#
O .##./#..#/#..#/#..#/.##.
P ###./#..#/###./#.../#...
Q .##./#..#/#..#/#.##/.###
R ###./#..#/###./#.#./#..#
S .###/#.../.##./...#/###.
T ####/.##./.##./.##./.##.
U #..#/#..#/#..#/#..#/.##.
V #..#/#..#/#..#/.##./.##.
W #...#/#...#/#.#.#/##.##/#...#
X #..#/.##./.##./.##./#..#
Y #..#/#..#/.##./.##./.##.
Z ####/...#/.##./#.../####
0 .##./#..#/#..#/#..#/.##.
1 .#../##../.#../.#../###.
2 ###./...#/.##./#.../####
3 ###./...#/.##./...#/###.
4 #..#/#..#/####/...#/...#
5 ####/#.../###./...#/###.
6 .###/#.../####/#..#/####
7 ####/...#/..#./.#../.#..
8 .##./#..#/.##./#..#/.##.
9 ####/#..#/####/...#/###.
! .##./.##./.##./..../.##.
- ..../..../####/..../....'''.split('\n'))}


def text(m, s, x, y, z, h, c, d=.03):
    u = h / 5; g = [GL.get(ch, ['....'] * 5) for ch in s]; x0 = x - (sum(len(q[0]) + 1 for q in g) - 1) * u / 2
    for q in g:
        w = len(q[0])
        for r, l in enumerate(q):
            i = 0
            while i < w:
                j = i
                while j < w and l[j] == '#': j += 1
                if j > i: m.box(x0 + (i + j) / 2 * u, y + (4 - r) * u, z, (j - i) * u, u, d, c, 0)
                i = j + 1
        x0 += (w + 1) * u


def quad(m, x, y, z, w, h, c): m.faces([[(x - w / 2, y, z), (x + w / 2, y, z), (x + w / 2, y + h, z), (x - w / 2, y + h, z)]], c)
def disc(m, x, y, z, r, c, n=14): m.faces([[(x + r * math.cos(2 * math.pi * i / n), y + r * math.sin(2 * math.pi * i / n), z) for i in range(n)]], c)
def star(n, a, b): return [((a if i % 2 == 0 else b) * math.sin(math.pi * i / n), (a if i % 2 == 0 else b) * math.cos(math.pi * i / n)) for i in range(2 * n)][::-1]


def screen(m, x, y, z, w, h, kind, tilt=0):
    """un ecran de jeu, face a +z ; les membres 8 (va et vient) et 9 (saute) bougent"""
    m.push((x, y, z), rx=-tilt); quad(m, 0, 0, 0, w, h, 'screen'); R = random.Random(kind); e = .004; lim = m.limb
    pal = ['neonb', 'neonp', 'neony', 'neong', 'neonr']
    def mv(l): m.limb = l
    q = lambda X, Y, W, H, c, k=1: quad(m, X * w, Y * h, e * k, W * w, H * h, c)
    if kind == 0:    # course
        q(0, .5, 1, .5, 'neonb'); q(0, 0, 1, .5, 'leaf'); m.faces([[(-w * .42, 0, 2 * e), (w * .42, 0, 2 * e), (w * .05, h * .5, 2 * e), (-w * .05, h * .5, 2 * e)]], 'dark')
        m.faces([[(-w * .02, 0, 3 * e), (w * .02, 0, 3 * e), (0, h * .5, 3 * e)]], 'neony'); q(-.22, .7, .2, .1, 'white', 2); mv(8); q(0, .06, .17, .15, 'neonr', 4)
    elif kind == 1:  # tir
        mv(8); [q((i - 2) * .17, .5 + j * .15, .1, .08, pal[j + 1]) for i in range(5) for j in range(3)]; mv(lim); q(-.1, .08, .14, .07, 'neonb'); q(-.1, .24, .02, .12, 'white')
    elif kind == 2:  # blocs
        for i in range(8):
            for j in range(1 + R.randint(0, 4)): q((i - 3.5) * .11, .03 + j * .105, .1, .095, pal[R.randint(0, 4)])
        mv(9); q(.05, .68, .32, .1, 'neony'); q(.05, .78, .1, .1, 'neony')
    elif kind == 3:  # duel
        q(0, 0, 1, .2, 'neonp'); q(0, .2, 1, .8, 'purple'); q(-.24, .86, .4, .06, 'neong', 2); q(.2, .86, .3, .06, 'neong', 2); mv(9); q(-.22, .18, .14, .4, 'neony', 2); mv(8); q(.22, .18, .14, .36, 'neonr', 2); q(.1, .44, .2, .06, 'white', 2)
    elif kind == 4:  # labyrinthe
        [q(0, .1 + j * .25, .8, .03, 'neonb') for j in range(4)]; [q((i - 3) * .11, .21, .03, .03, 'white') for i in range(7)]; mv(8); q(-.2, .42, .12, .12, 'neony'); q(.15, .66, .12, .12, 'neonr'); mv(9); q(.3, .17, .12, .12, 'neonp')
    elif kind == 5:  # danse : des fleches
        for i in range(4):
            q((i - 1.5) * .22, 0, .19, 1, 'night'); mv(9 if i % 2 else lim)
            for j in range(3): X, Y = (i - 1.5) * .22 * w, (.12 + j * .3 + (i * .13) % .2) * h; r = w * .075; m.faces([[(X - r, Y, 2 * e), (X + r, Y, 2 * e), (X, Y + r * 1.6, 2 * e)]], pal[(i + j) % 5])
            mv(lim)
    elif kind == 6:  # plates-formes
        q(0, 0, 1, 1, 'neonb'); q(0, 0, 1, .14, 'leaf', 2); [q(a, b, .28, .06, 'orange', 2) for a, b in ((-.25, .36), (.22, .55), (-.1, .74))]; [q(a, b, .06, .08, 'neony', 2) for a, b in ((-.3, .48), (-.18, .48), (.22, .67))]; mv(9); q(.2, .14, .12, .16, 'neonr', 3)
    elif kind == 7:  # aventure
        q(0, 0, 1, 1, 'soil'); [q((i - 2) * .22, (j * .24), .2, .22, 'stone' if (i * 3 + j) % 4 else 'dark') for i in range(5) for j in range(4)]; q(-.32, .76, .3, .07, 'neonr', 2); mv(8); q(-.05, .3, .12, .18, 'neong', 3); mv(9); q(.28, .5, .14, .16, 'neonp', 3)
    elif kind == 8:  # sport
        q(0, 0, 1, 1, 'leaf'); q(0, 0, .015, 1, 'white', 2); q(-.44, .33, .06, .34, 'white', 2); q(.44, .33, .06, .34, 'white', 2); mv(8); disc(m, 0, .5 * h, 3 * e, w * .05, 'white', 8); mv(9); q(-.25, .4, .09, .14, 'neonr', 3); q(.25, .55, .09, .14, 'neonb', 3)
    m.limb = lim; m.pop()


def cab(name, side, body, mark, k, wide=0.0, top=None):
    """une borne : flancs profiles, meuble, ecran, pupitre, monnayeur"""
    m = new(name); hw = .215 + wide / 2; P_ = [(-.27, 0), (.27, 0), (.27, .34), (.33, .37), (.33, .43), (.13, .49), (.05, .80), (.17, .86), (.17, 1.0), (-.21, 1.0), (-.27, .9)]; w = .022
    for x in (-hw, hw):
        m.push((x, 0, 0), ry=90); q = []
        for t in ((0, 1, 2, 10), (2, 3, 4, 5), (10, 2, 5, 6), (10, 6, 7, 9), (7, 8, 9)): q.append([(-P_[i][0], P_[i][1], w) for i in t][::-1]); q.append([(-P_[i][0], P_[i][1], -w) for i in t])
        for i in range(len(P_)): a, b = P_[i], P_[(i + 1) % len(P_)]; q.append([(-a[0], a[1], -w), (-a[0], a[1], w), (-b[0], b[1], w), (-b[0], b[1], -w)][::-1])
        m.faces(q, side); m.pop()
    W = hw * 2 - .02
    m.box(0, .02, -.02, W, .33, .5, body, 0); m.box(0, .34, 0, W, .1, .56, 'black', .01); m.box(0, .44, -.1, W, .46, .3, 'black', 0); m.box(0, .86, -.03, W, .13, .36, body, 0)
    quad(m, 0, .875, .155, W - .02, .11, mark); quad(m, -.07, .9, .159, W * .5, .035, body); quad(m, W * .28, .895, .159, .05, .05, side)
    screen(m, 0, .475, .115, W - .05, .34, k, 14)
    m.push((0, .442, .2), rx=17); m.box(0, -.012, 0, W - .01, .02, .2, body, .004)
    for p in ((-.1,) if not wide else (-.27, .06)): m.cyl(p, 0, .01, .012, .06, 'silver', seg=6); m.sphere(p, .07, .01, .028, 'red', 8); [m.cyl(p + .13 + .055 * (i % 2) + .02 * (i // 2), .006, -.025 + .055 * (i // 2), .019, .014, c, seg=8) for i, c in enumerate(('yellow', 'cyan', 'lime', 'red'))]
    m.pop()
    for x in (-.07, .07): m.box(x, .12, .235, .08, .12, .012, 'dark', .004); m.box(x, .2, .243, .02, .02, .01, 'neonr', 0)
    quad(m, 0, .27, .232, W * .75, .05, mark)
    if top: m.push((0, 1.0, -.03)); top(m); m.pop()
    return m


def bear(m, x, y, z, s, c, c2='cream', ry=0):
    m.push((x, y, z), s=s, ry=ry); m.sphere(0, .2, 0, .2, c, 9); m.sphere(0, .48, .02, .17, c, 9); m.sphere(0, .44, .16, .07, c2, 6); m.sphere(0, .47, .225, .025, 'black', 5); m.sphere(0, .2, .1, .13, c2, 7)
    for a in (-1, 1): m.sphere(a * .13, .62, 0, .06, c, 6); m.sphere(a * .2, .27, .08, .075, c, 6); m.sphere(a * .12, .06, .17, .09, c, 6); m.sphere(a * .065, .52, .165, .02, 'black', 4)
    m.pop()
def toy(m, x, y, z, s, c): m.push((x, y, z), s=s); m.sphere(0, .16, 0, .16, c, 7); m.sphere(0, .4, .02, .13, c, 7); [m.sphere(a * .1, .52, 0, .045, c, 5) for a in (-1, 1)]; [m.sphere(a * .05, .43, .13, .02, 'black', 4) for a in (-1, 1)]; m.pop()
def lights(m, pts, r=.016, cs=('neony', 'neonp', 'neonb')): [m.sphere(*p, r, cs[i % len(cs)], 5, rings=4) for i, p in enumerate(pts)]


# === les machines =====================================================================================================
cab('cab_shoot', 'blue', 'navy', 'neonb', 1); cab('cab_maze', 'yellow', 'orange', 'neony', 4); cab('cab_block', 'teal', 'dark', 'neong', 2); cab('cab_race', 'red', 'dark', 'neony', 0); cab('cab_fight', 'purple', 'navy', 'neonp', 3, .3)
for i, k in enumerate((3, 0, 2, 5, 1, 6, 7, 8)): cab('stu%d' % i, 'skA', 'skB', 'skM', k)     # les jeux du studio, un ecran par genre
def crown(m): m.lathe(0, 0, [(.1, .02), (.12, .14)], 'gold', 10); [m.sphere(.12 * math.cos(a), .16, .12 * math.sin(a), .022, 'neonr', 5) for a in [i * 1.0472 for i in range(6)]]
def horn(m): m.push((0, .02, 0), rz=0); m.box(0, 0, 0, .2, .05, .12, 'skB', .01); m.sphere(0, .13, 0, .09, 'skM', 10); m.pop()
def rocket(m): m.lathe(0, 0, [(.05, .0), (.075, .1), (.06, .22), (0, .32)], 'silver', 10); [m.push(ry=a) or m.box(.08, 0, 0, .06, .1, .015, 'red', 0) or m.pop() for a in (0, 120, 240)]
def bolt(m): m.extrude([(-.02, -.02), (.09, .16), (.02, .16), (.06, .3), (-.09, .1), (-.02, .1)][::1], .05, 'neony', (0, .03, 0), .008)
for i, k in enumerate((1, 3, 4, 0)): cab('rare%d' % i, 'skA', 'skB', 'skM', k, top=(crown, horn, rocket, bolt)[i])
m = new('cab_table'); m.box(0, .06, 0, .5, .3, .42, 'wood', .02); m.box(0, 0, 0, .4, .07, .32, 'dark', 0); m.box(0, .36, 0, .66, .05, .52, 'darkwood', .02); m.box(0, .41, 0, .56, .012, .42, 'black', .004); m.push((0, .424, .17), rx=-90); screen(m, 0, 0, 0, .44, .34, 4); m.pop()
for z in (-1, 1): m.box(.12, .3, z * .27, .26, .03, .09, 'dark', .008); m.sphere(.05, .36, z * .28, .024, 'red', 7); m.cyl(.16, .33, z * .28, .017, .012, 'yellow', seg=7)
for i, v in enumerate(('pin_a', 'pin_b', 'pin_c')):
    m = new(v); c1, c2, n = (('red', 'orange', 'neony'), ('teal', 'darkwood', 'neong'), ('purple', 'navy', 'neonp'))[i]
    for x in (-.2, .2):
        for z in (-.3, .36): m.box(x, 0, z, .045, .36, .045, 'silver', .006)
    m.push((0, .33, .04), rx=6); m.box(0, 0, 0, .5, .16, .82, c1, .015); m.box(0, .16, 0, .5, .02, .82, 'silver', .004); m.box(0, .172, 0, .43, .012, .75, 'screen', 0)
    for a, b, c in ((-.1, -.2, 'neonr'), (.1, -.18, 'neonb'), (0, -.05, 'neony')): m.cyl(a, .184, b, .05, .035, 'white', seg=10); m.cyl(a, .219, b, .04, .014, c, seg=10)
    [m.box(a, .184, .08, .025, .02, .14, 'neonp', 0) for a in (-.19, .19)]; [m.push((a * .1, .184, .25), ry=a * 28) or m.box(-a * .035, 0, 0, .1, .025, .028, 'red', .006) or m.pop() for a in (-1, 1)]; m.sphere(.04, .2, .12, .018, 'silver', 7); quad(m, 0, .03, .412, .3, .08, c2); m.cyl(.2, .06, .42, .02, .02, 'red', seg=6); m.pop()
    m.box(0, .5, -.32, .5, .46, .14, c2, .015); quad(m, 0, .56, -.247, .44, .34, 'screen'); quad(m, 0, .8, -.243, .4, .08, n)
    if i == 0: m.faces([[(-.18, .56, -.243), (.18, .56, -.243), (.05, .74, -.243), (-.05, .74, -.243)]], 'orange'); disc(m, 0, .76, -.24, .045, 'neonr')
    elif i == 1: quad(m, 0, .58, -.243, .3, .06, 'darkwood'); quad(m, 0, .64, -.243, .02, .14, 'white'); m.faces([[(.02, .66, -.242), (.14, .66, -.242), (.02, .78, -.242)]], 'white')
    else: disc(m, -.06, .67, -.243, .09, 'orange'); m.push((-.06, .67, -.24), rz=18, s=(1, .25, 1)); disc(m, 0, 0, .002, .16, 'gold'); m.pop(); [disc(m, a, b, -.242, .012, 'white', 5) for a, b in ((.14, .74), (.1, .6), (.17, .65), (-.18, .77))]

m = new('hockey', 1.9); m.kit('a', 'air-hockey')
def pole_men(m, z, c, n, y=.4):
    m.push((0, y, z)); m.push(rz=90); m.cyl(0, -.36, 0, .008, .72, 'silver', seg=6, base=True); m.pop()
    for i in range(n): x = (i - (n - 1) / 2) * .4 / max(1, n - 1) if n > 1 else 0; m.box(x, -.1, 0, .035, .12, .025, c, .005); m.sphere(x, .035, 0, .02, 'skin', 6)
    m.pop()
m = new('foosball'); m.box(0, .2, 0, .56, .1, .9, 'darkwood', .02); m.box(0, .3, 0, .48, .012, .82, 'leaf', 0); m.box(0, .313, 0, .48, .002, .015, 'white', 0); [m.box(x, .3, 0, .04, .14, .9, 'wood', .01) for x in (-.26, .26)]; [m.box(0, .3, z, .56, .14, .04, 'wood', .01) for z in (-.43, .43)]; [m.box(x, 0, z, .07, .23, .07, 'darkwood', .01) for x in (-.23, .23) for z in (-.38, .38)]
for i, (z, n) in enumerate(((-.33, 1), (-.2, 2), (-.06, 4), (.06, 4), (.2, 2), (.33, 1))): m.limb = 5 if i % 2 else 0; pole_men(m, z, 'red' if i % 2 else 'blue', n); m.box((.4 if i % 2 else -.4), .388, z, .08, .025, .025, 'black', .006); m.limb = 0
m.piv[5] = [0, .52, 0, 20]
m = new('billiard'); m.box(0, .3, 0, .74, .1, 1.3, 'darkwood', .02); m.box(0, .385, 0, .62, .02, 1.18, 'green', 0); [m.box(x, .39, 0, .06, .035, 1.3, 'wood', .01) for x in (-.34, .34)]; [m.box(0, .39, z, .74, .035, .06, 'wood', .01) for z in (-.62, .62)]; [m.lathe(x, z, [(.05, 0), (.035, .12), (.06, .3)], 'darkwood', 8) for x in (-.28, .28) for z in (-.5, .5)]
[m.cyl(x, .421, z, .035, .006, 'black', seg=8) for x in (-.31, .31) for z in (-.59, 0, .59)]; cs = ['red', 'yellow', 'blue', 'orange', 'purple', 'green', 'black', 'pink', 'cyan', 'choco']; i = 0
for r in range(4):
    for k in range(r + 1): m.sphere((k - r / 2) * .05, .425, -.25 - r * .044, .023, cs[i], 7); i += 1
m.sphere(.05, .425, .3, .023, 'white', 7); m.push((.14, .44, .42), ry=12, rx=84); m.cyl(0, -.3, 0, .008, .6, 'sand', .005, 6); m.pop()
m = new('bowling'); m.box(0, 0, 0, .72, .12, 2.9, 'navy', .02); m.box(0, .12, .1, .44, .02, 2.6, 'wood', 0); [m.box(x, .12, 0, .1, .1, 2.9, 'purple', .02) for x in (-.31, .31)]; [m.box(x, .222, 0, .02, .012, 2.8, 'neonp', 0) for x in (-.31, .31)]; m.box(0, .12, -1.3, .72, .95, .26, 'navy', .03); m.box(0, .45, -1.28, .5, .02, .28, 'black', 0); quad(m, 0, .16, -1.165, .5, .4, 'black'); quad(m, 0, .72, -1.165, .6, .26, 'screen'); disc(m, -.15, .85, -1.16, .08, 'neonr'); [quad(m, .05 + i * .07, .78, -1.16, .035, .13, 'white') for i in range(3)]
for r in range(4):
    for k in range(r + 1): x, z = (k - r / 2) * .1, -.8 - r * .08; m.lathe(x, z, [(.022, .14), (.032, .19), (.014, .25), (.02, .28), (0, .30)], 'white', 7); m.torus(x, .25, z, .015, .005, 'red', 'y', 7, 4)
m.sphere(.05, .2, .8, .065, 'neonb', 10); [m.sphere(-.31, .27, 1.0 + i * .13, .06, c, 9) for i, c in enumerate(('red', 'cyan', 'yellow'))]

# --- jeux a tickets
m = new('mole'); m.box(0, 0, 0, .68, .38, .5, 'green', .03); m.box(0, .38, 0, .72, .05, .54, 'leaf', .02); quad(m, 0, .08, .252, .5, .2, 'neony'); quad(m, 0, .13, .256, .34, .1, 'green'); m.box(0, .38, -.26, .72, .72, .1, 'brown', .02); quad(m, 0, .72, -.206, .62, .32, 'screen'); text(m, 'TOC!', 0, .8, -.2, .16, 'neony', .012); lights(m, [(x, 1.1, -.21) for x in (-.3, -.15, 0, .15, .3)])
for i, (x, z) in enumerate(((-.2, -.1), (.2, -.1), (0, .04), (-.2, .16), (.2, .16))):
    m.cyl(x, .43, z, .085, .012, 'black', seg=12); m.limb = 8 + i % 2
    m.limb = 5 + i % 3; m.piv[m.limb] = [0, .4, 0, 27 + i % 3]; m.sphere(x, .46, z, .062, 'brown', 9, 1.3); m.sphere(x, .5, z + .055, .018, 'pink', 5); [m.sphere(x + a * .025, .53, z + .045, .01, 'black', 4) for a in (-1, 1)]; m.limb = 0
m.push((.28, .5, .24), rz=-35); m.cyl(0, 0, 0, .014, .2, 'wood', seg=6); m.box(0, .18, 0, .12, .08, .08, 'red', .02); m.pop()
m = new('skee'); m.box(0, 0, .28, .56, .3, 1.26, 'purple', .02); m.box(0, .3, .28, .38, .02, 1.22, 'wood', 0); [m.box(x, .3, .28, .05, .07, 1.26, 'yellow', .01) for x in (-.24, .24)]; m.box(0, 0, -.5, .6, 1.08, .32, 'purple', .03); m.push((0, .36, -.33), rx=-28); m.box(0, 0, 0, .46, .56, .03, 'cream', .01)
for y, r in ((.12, .1), (.27, .075), (.42, .05)): m.torus(0, y, .03, r, .014, 'red', 'z', 14, 5); disc(m, 0, y, .024, r * .9, 'black')
m.pop(); m.box(0, 1.06, -.47, .64, .24, .16, 'dark', .03); text(m, '100', 0, 1.1, -.38, .13, 'neony', .012); lights(m, [(-.3 + i * .1, 1.32, -.42) for i in range(7)]); m.sphere(.05, .35, .62, .04, 'ivory', 8); m.sphere(-.09, .35, .74, .04, 'ivory', 8); m.sphere(.05, .35, .2, .04, 'ivory', 8)
m = new('basket', 1.55); m.kit('a', 'basketball-game', skip=['ball'])
m = new('wheel'); m.box(0, 0, 0, .8, .14, .5, 'navy', .03); [m.box(x, .14, 0, .09, .8, .1, 'gold', .02) for x in (-.34, .34)]; m.pivot(5, 0, .72, .08, 2)
for i in range(12): a0, a1 = 2 * math.pi * i / 12, 2 * math.pi * (i + 1) / 12; q = lambda r, a, z: (r * math.cos(a), .72 + r * math.sin(a), z); m.faces([[(0, .72, .1), q(.42, a0, .1), q(.42, a1, .1)]], ['red', 'yellow', 'blue', 'green', 'purple', 'orange'][i % 6]); m.sphere(*q(.42, a0, .1), .022, 'neony', 5)
m.torus(0, .72, .08, .42, .03, 'gold', 'z', 24, 6); m.push((0, .72, .1), rx=90); m.cyl(0, 0, 0, .07, .04, 'gold', seg=12); m.pop(); m.push((0, .72, .06), rx=-90); m.cyl(0, 0, 0, .43, .02, 'navy', seg=24); m.pop(); m.limb = 0; m.extrude([(-.05, .1), (0, -.04), (.05, .1)], .05, 'red', (0, 1.14, .1)); quad(m, 0, .03, .252, .6, .08, 'neonp')
for n, c, c2, c3 in (('claw', 'red', 'neony', 'gum'), ('claw_b', 'blue', 'neonb', 'navy'), ('claw_c', 'purple', 'neonp', 'navy')):
    m = new(n); m.box(0, 0, 0, .7, .4, .7, c, .03); m.box(0, .4, 0, .66, .03, .66, 'white', 0); [m.box(x, .4, z, .045, .72, .045, 'silver', .008) for x in (-.31, .31) for z in (-.31, .31)]; m.box(0, .42, -.315, .6, .7, .02, c3, 0); m.box(0, 1.1, 0, .74, .2, .74, c, .03); quad(m, 0, 1.12, .372, .62, .14, c2); text(m, 'PINCE', 0, 1.145, .38, .09, c3, .008)
    cs = ('pink', 'sky', 'gold', 'mint', 'lav', 'coral', 'choco'); [toy(m, -.2 + (i % 4) * .13 + (i // 4 % 2) * .05, .42 + (i // 4 % 3) * .02 + (.07 if i > 9 else 0), -.2 + (i // 4) * .15, .3, cs[(i * 3) % 7]) for i in range(13)]
    m.piv[5] = [0, 0, 0, 26]; m.limb = 5; m.box(0, 1.05, -.02, .12, .05, .12, 'dark', .01); m.cyl(0, .86, -.02, .01, .2, 'silver', seg=6); m.sphere(0, .85, -.02, .04, 'silver', 8); [m.tube([(0, .84, -.02), (.07 * math.cos(a), .8, -.02 + .07 * math.sin(a)), (.04 * math.cos(a), .73, -.02 + .04 * math.sin(a))], .01, 'silver', 5) for a in (0, 2.1, 4.2)]; m.limb = 0
    m.push((0, .36, .37), rx=15); m.box(0, 0, 0, .4, .05, .14, 'black', .01); m.cyl(-.08, .05, 0, .012, .07, 'silver', seg=6); m.sphere(-.08, .13, 0, .03, 'red', 8); m.cyl(.08, .05, 0, .03, .015, 'neong', seg=9); m.pop(); quad(m, 0, .07, .352, .3, .2, 'black')
m = new('pusher'); m.box(0, 0, 0, .72, .42, .6, 'gold', .03); m.box(0, .42, 0, .68, .05, .56, 'black', .01); [m.box(x, .47, z, .04, .42, .04, 'gold', .008) for x in (-.32, .32) for z in (-.26, .26)]; m.box(0, .47, -.27, .64, .42, .03, 'purple', 0); m.box(0, .89, 0, .74, .16, .6, 'red', .03); quad(m, 0, .91, .302, .6, .11, 'neony'); text(m, 'JACKPOT', 0, .925, .31, .08, 'red', .01); m.box(0, .47, .05, .6, .04, .4, 'silver', .005); m.piv[5] = [0, .6, 0, 23]
R = random.Random(5); [m.cyl(R.uniform(-.26, .26), .511 + (i % 3) * .012, R.uniform(-.1, .22), .036, .012, 'yellow', seg=9) for i in range(26)]; m.box(0, .51, -.14, .6, .06, .2, 'silver', .005); [m.cyl(R.uniform(-.26, .26), .571, R.uniform(-.21, -.07), .036, .012, 'yellow', seg=9) for i in range(9)]; quad(m, 0, .1, .302, .4, .12, 'black'); lights(m, [(-.3 + i * .12, 1.06, .28) for i in range(6)])
m = new('hammer'); m.box(0, 0, 0, .8, .1, .7, 'brick', .02); m.box(0, .1, -.25, .3, 1.35, .1, 'cream', .02); [quad(m, 0, .3 + i * .13, -.197, .22, .1, c) for i, c in enumerate(('neong', 'neong', 'neony', 'neony', 'neony', 'orange', 'neonr', 'neonr'))]; m.sphere(0, 1.52, -.25, .1, 'neony', 10); m.cyl(0, .1, .1, .13, .1, 'dark', seg=12); m.cyl(0, .2, .1, .1, .04, 'red', seg=12); m.push((.28, .1, .15), rz=-12); m.cyl(0, 0, 0, .018, .5, 'wood', seg=6); m.box(0, .46, 0, .2, .13, .13, 'red', .03); m.pop(); lights(m, [(s * .16, .3 + i * .18, -.21) for i in range(6) for s in (-1, 1)])

# --- simulateurs
def wheel_(m, y, z, r=.12): m.push((0, y, z), rx=60); m.torus(0, 0, 0, r, .022, 'black', 'y', 14, 5); m.box(0, -.01, 0, r * 1.7, .02, .05, 'silver', .004); m.pop(); m.tube([(0, y - .1, z - .12), (0, y, z)], .03, 'dark')
def bucket(m, y, z, c, w=.36): m.box(0, y, z, w, .13, .36, c, .04); m.push((0, y + .1, z + .17), rx=12); m.box(0, 0, 0, w, .45, .1, c, .04); m.box(0, .42, 0, w * .6, .14, .1, 'white', .03); m.pop(); [m.box(s * w / 2, y + .1, z, .06, .08, .34, 'black', .02) for s in (-1, 1)]
m = new('racer'); m.box(0, 0, .02, .66, .09, 1.3, 'dark', .02); [m.box(x, .09, .02, .02, .012, 1.2, 'neonb', 0) for x in (-.3, .3)]; m.box(0, .09, -.42, .6, .42, .34, 'red', .03); m.box(0, .5, -.52, .74, .62, .09, 'black', .02); screen(m, 0, .55, -.47, .66, .5, 0); m.box(0, 1.12, -.49, .74, .13, .14, 'red', .02); quad(m, 0, 1.14, -.415, .6, .09, 'neony'); wheel_(m, .55, -.22); bucket(m, .1, .3, 'red')
m = new('moto'); m.box(0, 0, .02, .66, .08, 1.3, 'dark', .02); m.box(0, .08, -.42, .4, .4, .3, 'navy', .03); m.box(0, .5, -.52, .74, .62, .09, 'black', .02); screen(m, 0, .55, -.47, .66, .5, 0); m.box(0, 1.12, -.49, .74, .13, .14, 'blue', .02); quad(m, 0, 1.14, -.415, .6, .09, 'neonb')
m.pivot(5, 0, .08, .2, 24); m.box(0, .1, .2, .1, .22, .5, 'slate', .02); m.box(0, .3, .1, .2, .16, .34, 'orange', .05); m.box(0, .32, .42, .16, .09, .3, 'black', .03); m.push((0, .36, -.1), rx=25); m.box(0, 0, 0, .18, .2, .06, 'orange', .02); m.pop(); m.tube([(-.2, .5, 0), (-.08, .48, -.06), (.08, .48, -.06), (.2, .5, 0)], .016, 'black', 6); [m.push((0, .12, z), rz=90) or m.cyl(0, -.04, 0, .12, .08, 'black', seg=14, base=True) or m.cyl(0, -.045, 0, .06, .09, 'silver', seg=10, base=True) or m.pop() for z in (-.08, .52)]; m.limb = 0
m = new('cockpit'); m.cyl(0, 0, 0, .5, .1, 'dark', .46, 18); m.torus(0, .1, 0, .46, .015, 'neonb', 'y', 24, 5); m.pivot(5, 0, .1, 0, 24); m.lathe(0, 0, [(.12, .1), (.5, .3), (.52, .5), (.44, .62)], 'white', 16); m.lathe(0, 0, [(.44, .62), (.4, .5), (.3, .4), (0, .38)], 'navy', 16, False); bucket(m, .4, .16, 'slate', .34); m.box(0, .55, -.34, .6, .4, .07, 'black', .02); screen(m, 0, .58, -.3, .52, .33, 1); m.box(-.2, .5, -.05, .06, .12, .06, 'black', .01); m.sphere(-.2, .64, -.05, .03, 'red', 7)
[m.push(ry=a) or m.box(.5, .3, .1, .2, .03, .28, 'red', .01) or m.pop() for a in (0, 180)]; m.torus(0, .62, 0, .45, .02, 'orange', 'y', 20, 5); m.limb = 0
m = new('ski'); m.box(0, 0, .02, .7, .08, 1.3, 'white', .02); m.box(0, .08, -.45, .5, .4, .22, 'cyan', .03); m.box(0, .48, -.52, .78, .66, .09, 'black', .02); m.push((0, .53, -.47)); quad(m, 0, 0, 0, .7, .54, 'neonb'); m.faces([[(-.35, 0, .004), (.35, 0, .004), (.35, .2, .004), (-.35, .34, .004)]], 'white'); m.faces([[(.05, .25, .003), (.35, .2, .003), (.22, .45, .003)]], 'lav'); m.limb = 8; quad(m, -.02, .1, .008, .06, .12, 'neonr'); m.limb = 0; m.pop(); m.box(0, 1.14, -.49, .78, .13, .14, 'cyan', .02); quad(m, 0, 1.16, -.415, .6, .09, 'neonb'); m.pivot(5, 0, .1, .2, 24); [m.box(x, .14, .2, .1, .03, .7, 'red', .01) for x in (-.11, .11)]; m.limb = 0; [m.tube([(x, .08, -.2), (x, .55, -.12)], .014, 'silver', 6) for x in (-.28, .28)]; [m.sphere(x, .56, -.12, .03, 'black', 6) for x in (-.28, .28)]
m = new('vr'); m.cyl(0, 0, 0, .56, .08, 'slate', .53, 20); m.torus(0, .085, 0, .5, .018, 'neonp', 'y', 26, 5); m.torus(0, .55, 0, .4, .028, 'silver', 'y', 22, 6, -60, 240); [m.tube([(.4 * math.cos(a), .08, .4 * math.sin(a)), (.4 * math.cos(a), .55, .4 * math.sin(a))], .018, 'silver', 6) for a in (-1.0, math.pi / 2 * 3, 4.15)]; m.box(0, .08, -.44, .16, 1.2, .1, 'dark', .02); m.box(0, 1.2, -.2, .1, .06, .5, 'dark', .02); m.torus(0, 1.12, 0, .16, .02, 'neonb', 'y', 16, 5); m.box(0, .75, -.37, .3, .2, .02, 'black', 0); screen(m, 0, .76, -.355, .27, .17, 7)

# --- musique
m = new('dance', 1.55); m.kit('a', 'dance-machine')
m = new('drums'); m.box(0, 0, -.1, 1.05, .1, .6, 'darkwood', .02); m.box(0, .1, -.34, 1.05, 1.0, .1, 'red', .03); screen(m, 0, .56, -.285, .6, .4, 5); quad(m, 0, 1.0, -.285, .8, .08, 'neony')
for x in (-.27, .27): m.push((x, .1, .0)); m.lathe(0, 0, [(.12, 0), (.2, .14), (.19, .3)], 'brown', 14, False); m.push((0, .3, 0), rx=14); m.cyl(0, 0, 0, .2, .02, 'ivory', seg=16); m.torus(0, .015, 0, .195, .018, 'red', 'y', 18, 5); m.pop(); m.pop()
lights(m, [(-.45 + i * .15, 1.13, -.32) for i in range(7)])
m = new('guitar'); m.box(0, 0, -.12, .9, .1, .5, 'dark', .02); m.box(0, .1, -.32, .86, 1.02, .1, 'navy', .03); screen(m, 0, .52, -.265, .7, .46, 5); quad(m, 0, 1.02, -.265, .7, .07, 'neonp')
for x, c in ((-.24, 'red'), (.24, 'cyan')): m.push((x, .16, -.02), rx=-14, rz=8, s=.8); m.sphere(0, .08, 0, .12, c, 9, 1.1); m.sphere(0, .24, 0, .09, c, 9); m.box(0, .3, 0, .035, .4, .03, 'darkwood', .005); m.box(0, .68, 0, .07, .1, .035, 'black', .01); m.pop()
[m.box(x, .1, -.2, .14, .5, .16, 'black', .02) for x in (-.5, .5)]; [disc(m, x, y, -.117, .05, 'slate') for x in (-.5, .5) for y in (.25, .45)]
m = new('karaoke'); m.box(0, 0, 0, 1.44, .14, 1.4, 'purple', .03); m.box(0, .14, 0, 1.36, .012, 1.32, 'darkwood', 0); [m.box(x, .03, .702, .1, .06, .012, c, 0) for x, c in zip((-.6, -.4, -.2, 0, .2, .4, .6), ('neony', 'neonp', 'neonb') * 3)]; m.box(0, .14, -.6, 1.3, 1.2, .1, 'navy', .02); screen(m, 0, .5, -.545, .8, .56, 5); quad(m, 0, 1.16, -.545, 1.0, .1, 'neonp')
for x in (-.55, .55): m.box(x, .14, -.42, .24, .7, .22, 'black', .02); disc(m, x, .36, -.305, .08, 'slate'); disc(m, x, .6, -.305, .05, 'slate')
for x in (-.25, .25): m.cyl(x, .15, .1, .07, .015, 'dark', seg=10); m.cyl(x, .15, .1, .01, .45, 'silver', seg=6); m.sphere(x, .62, .1, .035, 'dark', 8)
[m.push((x, 1.3, -.45), rx=35) or m.cyl(0, 0, 0, .05, .1, 'dark', .07, 10, base=True) or m.cyl(0, -.012, 0, .045, .012, c, seg=10, base=True) or m.pop() for x, c in ((-.5, 'neonr'), (-.17, 'neony'), (.17, 'neonb'), (.5, 'neong'))]

# === le snack =========================================================================================================
m = new('vending', 1.55); m.kit('a', 'vending-machine')
m = new('popcorn'); m.box(0, .1, 0, .46, .3, .36, 'red', .02); [m.push((x, .1, .12), rz=90) or m.cyl(0, -.02, 0, .1, .04, 'gold', seg=12, base=True) or m.pop() for x in (-.24, .24)]; m.box(0, 0, -.12, .1, .1, .05, 'dark', 0); m.box(0, .4, 0, .4, .12, .3, 'corn', .04); [m.box(x, .4, z, .025, .34, .025, 'gold', 0) for x in (-.2, .2) for z in (-.15, .15)]; m.box(0, .74, 0, .5, .08, .4, 'red', .03); m.prism(0, .82, 0, .5, .1, .4, 'red'); quad(m, 0, .755, .202, .34, .05, 'neony'); R = random.Random(2); [m.sphere(R.uniform(-.16, .16), .52 + R.uniform(0, .05), R.uniform(-.11, .11), .028, 'ivory', 5, rings=3) for _ in range(22)]; quad(m, 0, .18, .182, .3, .14, 'white')
def counter(m, x, c1='red', c2='silver'): m.box(x, 0, 0, .77, .4, .42, c1, .006); m.box(x, .4, 0, .775, .04, .48, c2, .006); m.box(x, .16, .215, .77, .025, .01, 'white', 0); m.box(x, .23, .215, .77, .025, .01, 'white', 0)
m = new('snackbar'); [counter(m, x) for x in (-.77, 0, .77)]; m.kit('a', 'cash-register', (.0, .44, -.02), .42); m.kit('f', 'burger-cheese-double', (-.6, .44, .05), .7); m.kit('f', 'fries', (-.38, .44, .05), .55); m.kit('f', 'soda', (.42, .44, .08), .55); m.kit('f', 'donut-sprinkles', (.66, .44, .05), .55); m.box(0, .03, .22, 1.9, .015, .01, 'neony', 0)
m = new('snacksign', ao=0); text(m, 'SNACK', 0, 0, 0, .24, 'neonr', .03)
m = new('menuboard', ao=0); m.box(0, 0, .02, 1.1, .4, .04, 'black', .01)
for i in range(3): x = (i - 1) * .35; quad(m, x, .03, .045, .31, .34, ('neony', 'coral', 'cream')[i]); quad(m, x, .2, .05, .22, .13, ('red', 'white', 'orange')[i]); quad(m, x, .08, .05, .22, .03, 'dark')
for n, f in (('stove', 'stove_multi_decorated'), ('oven', 'oven'), ('fridge', 'fridge_A'), ('kitchen', 'kitchencounter_sink')): m = new(n); m.kit('k', f, (0, 0, 0), .37)
m = new('fountain_s'); m.kit('k', 'kitchencounter_straight_A', (0, 0, 0), .37); m.box(0, .36, -.05, .5, .42, .28, 'red', .03); quad(m, 0, .62, .092, .42, .12, 'neonb'); [m.box(x, .5, .1, .05, .08, .06, c, .01) for x, c in ((-.15, 'orange'), (0, 'lime'), (.15, 'cyan'))]
m = new('icecart'); m.box(0, .12, 0, .62, .3, .38, 'mint', .03); m.box(0, .42, 0, .66, .04, .42, 'white', .01); [m.push((x, .1, .14), rz=90) or m.cyl(0, -.02, 0, .1, .04, 'pink', seg=12, base=True) or m.pop() for x in (-.32, .32)]; m.box(0, 0, -.12, .1, .12, .05, 'dark', 0); [m.cyl(x, .46, .02, .07, .05, 'silver', seg=10) or m.sphere(x, .5, .02, .062, c, 8, .8) for x, c in ((-.2, 'pink'), (0, 'cream'), (.2, 'choco'))]; m.cyl(-.27, .4, -.15, .014, .75, 'white', seg=6); m.lathe(-.0, -.02, [(.42, .98), (.2, 1.12), (0, 1.18)], 'pink', 10, False, False); m.lathe(0, -.02, [(0, .975), (.42, .98)], 'white', 10, False); m.kit('f', 'ice-cream', (.0, .1, .22), .9)
def chair_(m, x, z, ry): m.kit('k', 'chair_A', (x, 0, z), .36, ry)
m = new('table2'); m.kit('k', 'table_round_A_small_decorated', (0, 0, 0), .36); chair_(m, .46, 0, -90); chair_(m, -.46, 0, 90)
m = new('booth'); [(m.push((x, 0, 0), ry=r), m.box(0, 0, 0, .7, .22, .3, 'red', .03), m.box(0, .18, -.15, .7, .42, .1, 'red', .04), m.box(0, .58, -.15, .7, .03, .12, 'cream', .01), m.pop()) for x, r in ((-.44, 90), (.44, -90))]; m.cyl(0, 0, 0, .1, .03, 'silver', seg=10); m.cyl(0, .03, 0, .03, .32, 'silver', seg=8); m.box(0, .35, 0, .42, .04, .66, 'white', .015); m.box(0, .36, 0, .43, .015, .67, 'silver', .006); m.kit('k', 'ketchup', (.0, .39, -.24), .4); m.kit('k', 'mustard', (.08, .39, -.25), .4)
m = new('stools'); m.box(0, .42, -.2, .74, .05, .3, 'cream', .015); m.box(0, 0, -.2, .66, .42, .06, 'teal', .01); [m.cyl(x, 0, .16, .09, .02, 'silver', seg=10) or m.cyl(x, .02, .16, .02, .24, 'silver', seg=6) or m.cyl(x, .26, .16, .11, .05, 'red', seg=12, bevel=.015) for x in (-.2, .2)]

# === tickets et lots ==================================================================================================
m = new('prizebar'); cs = ['choco', 'pink', 'sky', 'gold', 'mint', 'lav', 'rose', 'coral']
m.box(0, 0, -.98, 2.24, .1, .28, 'darkwood', .01); [m.box(0, y, -.98, 2.24, .035, .28, 'wood', .008) for y in (.42, .74, 1.05)]; m.box(0, .1, -1.11, 2.24, .96, .03, 'purple', 0); i = 0
for y in (.1, .455, .775):
    for k in range(9): bear(m, -.98 + k * .245, y, -.96, .4, cs[(i * 3 + i // 9) % 8]) if (k + i // 9) % 3 != 2 else toy(m, -.98 + k * .245, y, -.96, .42, cs[(i * 5) % 8]); i += 1
bear(m, -.75, 1.085, -.98, .62, 'choco'); bear(m, .75, 1.085, -.98, .62, 'pink'); m.box(0, 1.085, -1.0, .8, .3, .06, 'navy', .02); text(m, 'LOTS', 0, 1.13, -.96, .2, 'neony', .02)
for x in (-.75, 0, .75): m.box(x, 0, 0, .745, .34, .4, 'wood', .008); m.box(x, .34, 0, .75, .045, .44, 'cream', .008); m.box(x, .06, .205, .68, .22, .012, 'glass', 0)
[m.sphere(x, .42, .05, .036, c, 7) for x, c in ((-.9, 'red'), (-.8, 'yellow'), (.55, 'cyan'))]; m.kit('a', 'cash-register', (.05, .385, -.02), .34); m.box(0, .02, .215, 2.2, .015, .01, 'neonp', 0)
def prize(name, f): m = new('p_' + name, ao=.2); f(m)
prize('candy', lambda m: (m.sphere(0, .14, 0, .11, 'red', 10), m.torus(0, .14, 0, .11, .02, 'white', 'z', 14, 5), [m.push((a * .16, .14, 0), rz=a * 90) or m.cyl(0, -.04, 0, .015, .09, 'pink', .06, 8) or m.pop() for a in (-1, 1)]))
prize('sticker', lambda m: (m.push((0, .16, 0), rx=-12), m.extrude(star(5, .17, .085), .03, 'yellow', bevel=.01), m.sphere(-.04, .03, .02, .015, 'black', 5), m.sphere(.04, .03, .02, .015, 'black', 5), m.pop()))
prize('ball', lambda m: (m.sphere(0, .13, 0, .13, 'neong', 12), m.torus(0, .13, 0, .128, .012, 'neonp', 'y', 18, 5)))
prize('yoyo', lambda m: (m.push((0, .16, 0), rx=90), m.cyl(0, .02, 0, .15, .05, 'red', .12, 14, base=True), m.cyl(0, -.07, 0, .12, .05, 'red', .15, 14, base=True), m.cyl(0, .07, 0, .06, .012, 'yellow', seg=10), m.pop(), m.tube([(0, .3, 0), (0, .42, 0), (.05, .47, 0), (0, .5, 0), (-.05, .47, 0), (0, .42, 0)], .008, 'white', 5)))
prize('keyring', lambda m: (m.torus(0, .34, 0, .07, .012, 'silver', 'z', 16, 5), m.box(0, .24, 0, .02, .05, .02, 'silver', 0), toy(m, 0, 0, 0, .42, 'sky')))
prize('bear', lambda m: bear(m, 0, 0, 0, .6, 'choco'))
prize('glasses', lambda m: ([m.push((a * .1, .14, 0)) or m.torus(0, 0, 0, .08, .018, 'gum', 'z', 14, 6) or disc(m, 0, 0, 0, .075, 'black') or m.pop() for a in (-1, 1)], m.box(0, .14, 0, .06, .02, .02, 'gum', 0), [m.box(a * .185, .13, -.1, .015, .025, .22, 'gum', .004) for a in (-1, 1)]))
prize('frisbee', lambda m: (m.push((0, .16, 0), rx=60), m.lathe(0, 0, [(.2, 0), (.19, .04), (.1, .055), (0, .055)], 'orange', 18, base=True), m.torus(0, .05, 0, .11, .01, 'white', 'y', 16, 4), m.pop()))
prize('cap', lambda m: (m.sphere(0, .03, 0, .16, 'blue', 14, half=True, sy=.9), m.push((0, .04, .16), rx=8), m.box(0, 0, 0, .22, .02, .18, 'red', .008), m.pop(), m.sphere(0, .18, 0, .02, 'red', 6), quad(m, 0, .07, .155, .1, .06, 'white')))
prize('lava', lambda m: (m.lathe(0, 0, [(.1, 0), (.06, .12)], 'silver', 12), m.lathe(0, 0, [(.06, .12), (.09, .2), (.05, .42)], 'neonp', 12), m.lathe(0, 0, [(.052, .42), (.02, .5)], 'silver', 10)))
prize('bigbear', lambda m: (bear(m, 0, 0, 0, .85, 'pink'), m.box(0, .27, .12, .14, .05, .03, 'red', .01)))
prize('skate', lambda m: (m.push((0, .12, 0), ry=30), m.box(0, 0, 0, .15, .025, .46, 'gum', .02), [m.push((x, -.03, z), rz=90) or m.cyl(0, -.015, 0, .035, .03, 'yellow', seg=9, base=True) or m.pop() for x in (-.06, .06) for z in (-.16, .16)], m.pop()))
prize('headset', lambda m: (m.torus(0, .2, 0, .15, .02, 'black', 'z', 18, 6, 0, 180), [m.push((a * .15, .18, 0), rz=90) or m.cyl(0, -.03, 0, .07, .06, 'neonb', seg=12, base=True) or m.pop() for a in (-1, 1)], m.tube([(-.15, .15, .03), (-.1, .08, .12), (-.03, .07, .13)], .008, 'dark', 5)))
prize('console', lambda m: (m.push((0, .16, 0), rx=-14), m.box(0, -.12, 0, .46, .22, .05, 'purple', .03), quad(m, 0, -.08, .027, .22, .14, 'neonb'), m.box(-.17, -.03, .02, .07, .022, .02, 'black', .003), m.box(-.17, -.05, .02, .022, .07, .02, 'black', .003), [m.sphere(.15 + a, -.02 + b, .027, .014, c, 6) for a, b, c in ((0, .03, 'red'), (.035, 0, 'yellow'))], m.pop()))
prize('drone', lambda m: (m.box(0, .12, 0, .16, .06, .2, 'white', .02), [m.tube([(0, .15, 0), (x, .17, z)], .012, 'dark', 5) or m.torus(x, .17, z, .075, .01, 'orange', 'y', 14, 5) or m.box(x, .17, z, .13, .008, .02, 'silver', 0) for x in (-.16, .16) for z in (-.16, .16)], m.sphere(0, .12, .1, .03, 'black', 8), [m.box(x, .06, 0, .015, .07, .16, 'dark', 0) for x in (-.06, .06)]))
prize('guitar', lambda m: (m.push((0, .03, 0), rz=14), m.sphere(0, .12, 0, .13, 'red', 10, 1), m.sphere(0, .28, 0, .1, 'red', 10), m.box(0, .3, .0, .045, .42, .04, 'darkwood', .005), m.box(0, .7, 0, .08, .1, .04, 'black', .01), m.box(0, .1, .12, .08, .03, .02, 'white', 0), m.pop()))
prize('scooter', lambda m: (m.box(0, .06, 0, .1, .025, .42, 'lime', .01), m.push((0, .06, .22), rx=-10), m.cyl(0, 0, 0, .014, .46, 'silver', seg=7), m.box(0, .44, 0, .26, .025, .025, 'black', .008), m.pop(), [m.push((0, .05, z), rz=90) or m.cyl(0, -.015, 0, .05, .03, 'black', seg=12, base=True) or m.pop() for z in (-.22, .25)]))
prize('tv', lambda m: (m.box(0, .06, 0, .62, .38, .05, 'black', .015), m.box(0, 0, 0, .24, .06, .12, 'dark', .01), screen(m, 0, .085, .027, .57, .33, 6)))
for n, f, s in (('hotdog', 'hot-dog', 1), ('fries', 'fries', 1), ('burger', 'burger-cheese', 1), ('double', 'burger-double', 1), ('pizza', 'pizza', .8), ('soda', 'soda', 1), ('donut', 'donut-sprinkles', 1), ('icecream', 'ice-cream', 1), ('waffle', 'waffle', 1), ('taco', 'taco', 1), ('nachos', 'bag-flat', 1), ('sushi', 'sushi-salmon', 1), ('sundae', 'sundae', 1), ('shake', 'frappe', 1), ('salad', 'salad', 1), ('ribs', 'meat-ribs', 1), ('cake', 'cake-birthday', .8), ('can', 'soda-can', 1), ('cup', 'cup', 1)): m = new('f_' + n, 1, ao=.2); m.kit('f', f, (0, 0, 0), s)
m = new('f_popcorn', ao=.2); m.lathe(0, 0, [(.08, 0), (.12, .22)], 'red', 4, False); [m.sphere(.06 * math.cos(a) * (a % 2), .23 + .02 * (i % 3), .06 * math.sin(a) * (a % 2), .035, 'ivory', 5) for i, a in enumerate([.7 * k for k in range(12)])]
m = new('tray', 1); m.box(0, 0, 0, .3, .015, .2, 'red', .006); m.kit('f', 'burger-cheese', (-.05, .015, 0), .42); m.kit('f', 'soda', (.09, .015, .02), .42)
m = new('pcoins', ao=.2); [m.cyl(x, 0, z, .07, h, 'gold', seg=12, bevel=.01) for x, z, h in ((0, 0, .16), (.13, .05, .09), (-.11, .07, .06))]

# === l'atelier et le studio ===========================================================================================
m = new('bench'); m.box(0, .36, 0, 1.44, .06, .5, 'wood', .01); [m.box(x, 0, z, .06, .36, .06, 'dark', 0) for x in (-.66, .66) for z in (-.2, .2)]; m.box(0, .08, 0, 1.36, .03, .44, 'slate', 0); m.box(-.42, .42, -.05, .34, .24, .2, 'dark', .02); screen(m, -.42, .45, .055, .28, .18, 2); m.box(.1, .42, .05, .2, .03, .16, 'green', 0); m.box(.1, .45, .05, .05, .02, .05, 'black', 0); m.box(.5, .42, -.05, .26, .12, .18, 'red', .02); m.tube([(.27, .44, .1), (.32, .44, -.1)], .012, 'yellow', 5); m.cyl(-.08, .42, -.1, .04, .09, 'blue', seg=8); m.box(0, .42, -.24, 1.3, .5, .03, 'sand', 0); [m.box(-.55 + i * .16, .55 + (i % 3) * .05, -.215, .03, .22, .02, c, 0) for i, c in enumerate(['red', 'silver', 'yellow', 'silver', 'blue', 'silver', 'orange', 'silver'])]
m = new('rack'); [m.box(x, 0, z, .04, 1.0, .04, 'orange', 0) for x in (-.34, .34) for z in (-.16, .16)]; R = random.Random(3)
for y in (.12, .44, .76): m.box(0, y, 0, .72, .03, .36, 'slate', 0); [m.box(-.22 + i * .22, y + .03, 0, R.uniform(.14, .19), R.uniform(.12, .22), .25, R.choice(['wood', 'sand', 'blue', 'wood', 'teal']), .01) for i in range(3)]
m = new('press'); m.box(0, 0, 0, .7, .3, .6, 'slate', .02); m.box(0, .3, -.2, .7, .8, .18, 'blue', .03); m.box(0, .86, .02, .6, .2, .4, 'blue', .03); m.piv[5] = [0, .6, 0, 25]; m.limb = 5; m.cyl(0, .55, .05, .06, .32, 'silver', seg=10); m.box(0, .5, .05, .34, .06, .3, 'dark', .01); m.limb = 0; m.box(0, .3, .05, .5, .06, .42, 'dark', .01); m.box(0, .36, .05, .34, .05, .28, 'wood', .005); [m.sphere(.28, .7 + i * .09, -.1, .022, c, 6) for i, c in enumerate(('neonr', 'neony', 'neong'))]; [m.box(-.3 + i * .12, .02, .302, .07, .08, .01, 'yellow', 0) for i in range(6)]
m = new('kitcab'); m.box(0, .02, -.02, .41, .9, .42, 'wood', 0); m.box(0, .45, .2, .36, .34, .02, 'black', 0); m.box(0, .1, .2, .32, .25, .02, 'dark', 0); [m.box(x, 0, 0, .03, 1.0, .5, 'sand', 0) for x in (-.21, .21)]; m.tube([(-.1, .2, .22), (0, .12, .28), (.1, .22, .22)], .01, 'red', 5); m.tube([(-.05, .25, .22), (.03, .1, .3), (.12, .28, .22)], .01, 'yellow', 5)
def desk_top(m, x, k, w=.42): m.box(x, .41, -.14, .12, .02, .1, 'dark', 0); m.box(x, .43, -.16, .03, .08, .02, 'dark', 0); m.box(x, .47, -.15, w, .28, .03, 'black', .01); screen(m, x, .485, -.132, w - .04, .25, k)
m = new('desk'); m.push((0, 0, -.42)); m.box(0, .36, 0, 1.1, .05, .5, 'white', .01); [m.box(x, 0, 0, .05, .36, .44, 'slate', 0) for x in (-.5, .5)]; desk_top(m, -.22, 6); desk_top(m, .24, 1); m.box(0, .41, .08, .32, .015, .11, 'silver', 0); m.cyl(.44, .41, .08, .03, .06, 'coral', seg=8); toy(m, -.46, .41, .05, .2, 'mint'); m.pop(); m.push((0, 0, .22)); m.cyl(0, 0, 0, .13, .03, 'black', seg=8); m.cyl(0, .03, 0, .02, .2, 'silver', seg=6); m.box(0, .22, 0, .27, .06, .27, 'blue', .03); m.box(0, .3, .13, .26, .3, .05, 'blue', .03); m.pop()
m = new('whiteboard', ao=.2); m.box(0, .3, 0, 1.0, .62, .03, 'white', 0); m.box(0, .29, 0, 1.04, .025, .06, 'slate', 0); [m.box(x, 0, 0, .03, .3, .03, 'slate', 0) or m.box(x, 0, 0, .04, .02, .3, 'slate', 0) for x in (-.42, .42)]; [quad(m, -.36 + i * .18, .4 + (i % 2) * .25, .017, .13, .12, c) for i, c in enumerate(['yellow', 'pink', 'cyan', 'lime', 'orange'])]
m = new('coffee'); m.box(0, 0, 0, .56, .38, .4, 'darkwood', .02); m.box(0, .38, 0, .6, .03, .44, 'cream', .01); m.box(-.08, .41, -.05, .24, .3, .22, 'red', .03); m.box(-.08, .46, .07, .14, .1, .05, 'black', .01); [m.cyl(.14 + i * .07, .41, .06, .026, .05, c, seg=8) for i, c in enumerate(('white', 'coral'))]; quad(m, -.08, .63, .062, .14, .04, 'neony')
m = new('server'); m.box(0, 0, 0, .44, 1.05, .44, 'black', .02); [quad(m, 0, .08 + i * .13, .222, .36, .1, 'dark') for i in range(7)]; [quad(m, -.13 + j * .06, .12 + i * .13, .226, .025, .025, ('neong', 'neonb', 'neonr', 'neong')[(i * 3 + j) % 4]) for i in range(7) for j in range(4)]
m = new('sofa'); m.kit('u', 'couch_pillows', (0, 0, 0), .36)
m = new('bookshelf', ao=0); m.kit('u', 'shelf_B_large_decorated', (0, .15, .13), .36)

# === decors ===========================================================================================================
for n, k, f, s in (('plant_a', 'u', 'cactus_medium_A', .55), ('plant_b', 'u', 'cactus_medium_B', .55), ('lamp', 'u', 'lamp_standing', .42), ('rug_a', 'u', 'rug_oval_A', .4), ('rug_b', 'u', 'rug_rectangle_stripes_A', .4), ('armchair', 'u', 'armchair_pillows', .36)): m = new(n); m.kit(k, f, (0, 0, 0), s)
m = new('plant_c'); m.cyl(0, 0, 0, .13, .22, 'white', .17, 12); [m.push((0, .2, 0), ry=i * 51) or m.push((.1, .18 + (i % 3) * .07, 0), rz=38 + (i % 2) * 22, s=(.35, 1, .16)) or m.sphere(0, .05, 0, .24, ('leaf', 'green')[i % 2], 8) or m.pop() or m.pop() for i in range(7)]
m = new('bin'); m.cyl(0, 0, 0, .12, .34, 'silver', .14, 12); m.cyl(0, .34, 0, .15, .05, 'red', .1, 12); m.torus(0, .2, 0, .135, .012, 'red', 'y', 14, 4)
m = new('bench_s'); m.box(0, .22, 0, .74, .06, .34, 'gum', .025); [m.box(x, 0, 0, .06, .22, .28, 'dark', .01) for x in (-.28, .28)]; m.box(0, .19, .172, .66, .015, .01, 'neonp', 0)
def neon(n, f): m = new('n_' + n, ao=0); f(m)
neon('star', lambda m: (m.box(0, .1, .01, .7, .7, .02, 'black', .01), [m.tube([(k * math.sin(a), .45 + k * math.cos(a), .05) for a, k in [(i * math.pi / 5, .3 if i % 2 == 0 else .13) for i in range(10)]], .02, 'neony', 6, True)], m.torus(0, .45, .05, .33, .012, 'neonp', 'z', 24, 5)))
neon('heart', lambda m: (m.box(0, .1, .01, .7, .66, .02, 'black', .01), m.tube([(.017 * 16 * math.sin(t) ** 3, .47 + .017 * (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)), .05) for t in [i * .2856 for i in range(22)]], .022, 'neonr', 6, True)))
neon('play', lambda m: (m.box(0, .15, .01, 1.1, .5, .02, 'black', .01), text(m, 'PLAY', 0, .26, .04, .28, 'neonb', .025)))
neon('insert', lambda m: (m.box(0, .1, .01, 1.0, .7, .02, 'black', .01), text(m, 'INSERT', 0, .48, .04, .17, 'neong', .025), text(m, 'COIN', 0, .2, .04, .22, 'neony', .025)))
neon('ghost', lambda m: (m.box(0, .1, .01, .7, .72, .02, 'black', .01), m.tube([(-.22, .2, .05), (-.22, .5, .05), (-.15, .66, .05), (0, .73, .05), (.15, .66, .05), (.22, .5, .05), (.22, .2, .05), (.11, .29, .05), (0, .2, .05), (-.11, .29, .05)], .02, 'neonp', 6, True), [m.sphere(a * .09, .52, .05, .035, 'neonb', 8) for a in (-1, 1)]))
neon('open', lambda m: (m.box(0, .15, .01, 1.1, .5, .02, 'black', .01), m.tube([(-.5, .2, .05), (.5, .2, .05), (.5, .6, .05), (-.5, .6, .05)], .015, 'neonr', 6, True), text(m, 'OPEN', 0, .28, .04, .24, 'neonp', .025)))
for i in range(4): m = new('poster%d' % i, ao=0); m.box(0, .1, .012, .56, .74, .02, 'dark', .005); screen(m, 0, .13, .026, .5, .68, (1, 6, 0, 3)[i])
m = new('clockw', ao=0); m.push((0, .45, .02), rx=90); m.cyl(0, 0, 0, .26, .04, 'gum', seg=24); m.cyl(0, .04, 0, .22, .01, 'white', seg=24); m.pop(); m.box(0, .45, .075, .02, .15, .01, 'black', 0); m.box(.05, .44, .075, .11, .02, .01, 'black', 0)
m = new('hero'); m.box(0, 0, 0, .62, .16, .62, 'dark', .03); quad(m, 0, .04, .312, .46, .08, 'neony'); m.box(-.1, .16, 0, .12, .24, .14, 'blue', .02); m.box(.1, .16, 0, .12, .24, .14, 'blue', .02); m.box(0, .4, 0, .36, .34, .24, 'red', .04); m.box(0, .5, .122, .14, .12, .01, 'gold', 0); m.sphere(0, .9, 0, .17, 'skin', 12); m.sphere(0, .95, -.015, .178, 'red', 12, half=True); [m.sphere(a * .06, .9, .155, .024, 'black', 6) for a in (-1, 1)]; m.push((.2, .68, 0), rz=-150); m.box(0, 0, 0, .1, .32, .11, 'red', .03); m.sphere(0, .36, 0, .07, 'white', 8); m.pop(); m.push((-.2, .42, .02), rz=-14); m.box(0, 0, 0, .1, .28, .11, 'red', .03); m.sphere(0, -.03, 0, .07, 'white', 8); m.pop(); m.faces([[(-.18, .74, -.13), (.18, .74, -.13), (.3, .2, -.26), (-.3, .2, -.26)], [(-.3, .2, -.262), (.3, .2, -.262), (.18, .74, -.132), (-.18, .74, -.132)]], 'yellow')
m = new('pad'); m.box(0, 0, 0, .9, .1, .5, 'dark', .02); m.push((0, .42, 0), rx=-12); m.box(0, -.22, 0, 1.0, .44, .16, 'slate', .07); m.box(-.28, -.05, .08, .22, .07, .04, 'black', .01); m.box(-.28, -.125, .08, .07, .22, .04, 'black', .01); [m.push((.28 + a, b, .08), rx=90) or m.cyl(0, 0, 0, .05, .03, c, seg=12) or m.pop() for a, b, c in ((0, .08, 'neony'), (0, -.08, 'neong'), (.09, 0, 'neonr'), (-.09, 0, 'neonb'))]; [m.box(x, -.02, .08, .07, .03, .02, 'silver', .005) for x in (-.05, .05)]; m.pop()
m = new('dino'); m.box(0, 0, 0, 1.3, .1, .6, 'sand', .03); m.push((0, .1, 0), ry=90); m.sphere(0, .5, 0, .24, 'green', 12, 1); m.sphere(0, .48, .1, .2, 'lime', 10); m.push((0, .62, .1), rx=-28); m.cyl(0, 0, 0, .15, .34, 'green', .1, 10); m.pop(); m.sphere(0, 1.0, .02, .15, 'green', 10); m.box(0, .9, .18, .19, .15, .28, 'green', .05); m.box(0, .9, .2, .15, .035, .25, 'white', .01); [m.sphere(a * .1, 1.06, .1, .035, 'white', 7) or m.sphere(a * .115, 1.065, .125, .017, 'black', 5) for a in (-1, 1)]; [m.box(a * .14, 0, 0, .12, .36, .18, 'green', .04) or m.box(a * .14, 0, .08, .12, .06, .2, 'green', .03) or m.tube([(a * .16, .62, .2), (a * .17, .54, .32)], .03, 'green', 6) for a in (-1, 1)]; m.tube([(0, .46, -.15), (0, .3, -.36), (0, .2, -.55)], .1, 'green', 9); [m.push((0, y, z), rx=-20) or m.pyramid(0, 0, 0, .05, .1, .12, 'orange') or m.pop() for y, z in ((1.12, -.07), (.95, -.12), (.74, -.17), (.62, -.24), (.45, -.32))]; m.pop()
m = new('jukebox'); m.box(0, 0, 0, .56, .6, .36, 'darkwood', .03); m.extrude([(.28 * math.cos(a), .28 * math.sin(a)) for a in [math.pi * i / 12 for i in range(13)]], .36, 'darkwood', (0, .6, 0), .02); m.torus(0, .6, .185, .23, .03, 'neony', 'z', 16, 6, 0, 180); m.torus(0, .6, .185, .17, .022, 'neonp', 'z', 16, 6, 0, 180); [m.box(a * .23, .12, .185, .05, .48, .03, 'neony', .008) for a in (-1, 1)]; quad(m, 0, .34, .186, .32, .22, 'neonb'); quad(m, 0, .1, .186, .32, .18, 'gold'); [quad(m, 0, .12 + i * .045, .19, .28, .02, 'brown') for i in range(4)]
m = new('aquarium'); m.box(0, 0, 0, 1.3, .3, .44, 'navy', .02); m.box(0, .3, 0, 1.24, .42, .38, 'neonb', .01); m.box(0, .72, 0, 1.3, .06, .44, 'navy', .02); [m.box(x, .3, z, .03, .42, .03, 'navy', 0) for x in (-.62, .62) for z in (-.19, .19)]; [m.push((x, y, .195)) or m.faces([[(-.05, 0, 0), (0, -.03, 0), (.05, 0, 0), (0, .035, 0)], [(-.08, -.03, 0), (-.045, 0, 0), (-.08, .03, 0)]], c) or m.pop() for x, y, c in ((-.4, .5, 'orange'), (.1, .6, 'yellow'), (.4, .45, 'coral'), (-.12, .42, 'white'))]; [m.box(x, .3, .196, .02, h, .004, 'leaf', 0) for x, h in ((-.52, .2), (-.48, .14), (.25, .16), (.52, .24), (.56, .12))]
m = new('disco'); m.cyl(0, 0, 0, .2, .04, 'dark', seg=14); m.cyl(0, .04, 0, .02, 1.3, 'silver', seg=7); m.box(.14, 1.32, 0, .34, .03, .03, 'silver', 0); m.box(.28, 1.24, 0, .01, .08, .01, 'silver', 0); m.pivot(5, .28, 1.08, 0, 1); m.sphere(.28, 1.08, 0, .17, 'silver', 12, low=True); [m.sphere(.28 + .17 * math.cos(a) * math.cos(b), 1.08 + .17 * math.sin(b), .17 * math.sin(a) * math.cos(b), .022, c, 4, rings=3) for i, (a, b) in enumerate([(k * 1.1, ((k * .7) % 2.2) - 1.1) for k in range(16)]) for c in [('neonp', 'neonb', 'neony')[i % 3]]]; m.limb = 0
m = new('balloons'); m.box(0, 0, 0, .12, .1, .12, 'dark', .02); m.limb = 15; [m.tube([(0, .1, 0), (x, y - .14, z)], .004, 'white', 3) or m.sphere(x, y, z, .12, c, 9, 1.15) for x, y, z, c in ((0, 1.0, .05, 'red'), (-.16, .88, 0, 'yellow'), (.17, .84, 0, 'cyan'), (.04, .74, -.1, 'gum'))]; m.limb = 0
m = new('trophies'); m.box(0, 0, 0, .74, .3, .34, 'darkwood', .02); m.box(0, .3, 0, .7, .7, .3, 'glass', .01); m.box(0, 1.0, 0, .74, .06, .34, 'darkwood', .02); [m.box(0, y, 0, .71, .02, .31, 'gold', 0) for y in (.3, .64)]; [m.box(x, .3, .155, .03, .7, .012, 'darkwood', 0) for x in (-.35, .35)]; [(m.push((x, y, .19), s=.8), m.cyl(0, 0, 0, .04, .03, 'dark', seg=8), m.lathe(0, 0, [(.01, .03), (.015, .08), (.06, .12), (.07, .2)], c, 9), m.pop()) for x, y, c in ((-.2, .32, 'gold'), (.02, .32, 'silver'), (.22, .32, 'gold'), (-.1, .66, 'gold'), (.13, .66, 'gold'))]
m = new('speaker'); m.box(0, 0, 0, .44, 1.15, .38, 'black', .02); [disc(m, 0, y, .192, r, 'slate') or disc(m, 0, y, .196, r * .5, 'neonb') for y, r in ((.28, .16), (.64, .16), (.96, .09))]
m = new('robot'); m.box(0, 0, 0, .5, .1, .4, 'dark', .02); m.box(0, .1, 0, .34, .1, .3, 'black', .04); m.box(0, .2, 0, .4, .4, .3, 'silver', .05); quad(m, 0, .3, .152, .24, .2, 'neonb'); m.cyl(0, .6, 0, .05, .06, 'dark', seg=8); m.box(0, .66, 0, .34, .26, .28, 'silver', .05); [m.sphere(a * .08, .8, .14, .04, 'neong', 8) for a in (-1, 1)]; quad(m, 0, .7, .142, .16, .02, 'dark'); m.cyl(0, .92, 0, .01, .1, 'dark', seg=5); m.sphere(0, 1.04, 0, .035, 'neonr', 7); m.piv[5] = [0, .5, 0, 13]; [m.push((a * .24, .3, 0), rz=a * 8) or m.box(0, 0, 0, .09, .28, .12, 'orange', .03) or m.pop() for a in (-1, 1)]
m = new('fountain'); m.cyl(0, 0, 0, .6, .2, 'stone', .62, 20); m.cyl(0, .19, 0, .54, .02, 'neonb', seg=20); m.cyl(0, .2, 0, .1, .35, 'stone', .07, 10); m.lathe(0, 0, [(.05, .5), (.28, .62), (.27, .66), (0, .64)], 'stone', 16); m.cyl(0, .655, 0, .24, .01, 'neonb', seg=16); m.sphere(0, .76, 0, .1, 'gold', 10); lights(m, [(.58 * math.cos(a), .21, .58 * math.sin(a)) for a in [i * .7854 for i in range(8)]], .022)
m = new('arch'); [m.box(x, 0, 0, .14, 1.15, .14, 'navy', .02) or m.box(x, .05, .075, .04, 1.05, .012, 'neonb', 0) for x in (-.6, .6)]; m.box(0, 1.1, 0, 1.4, .26, .16, 'navy', .04); text(m, 'FUN', 0, 1.15, .09, .17, 'neonp', .02)
m = new('rope'); [m.cyl(x, 0, 0, .06, .02, 'gold', seg=10) or m.cyl(x, .02, 0, .014, .36, 'gold', seg=7) or m.sphere(x, .4, 0, .026, 'gold', 7) for x in (-.32, .32)]; m.tube([(-.32, .36, 0), (-.16, .27, 0), (0, .24, 0), (.16, .27, 0), (.32, .36, 0)], .02, 'red', 6)
m = new('goldcab'); m.box(0, 0, 0, .6, .12, .6, 'black', .02); quad(m, 0, .03, .302, .44, .06, 'neony'); m.push((0, .12, 0), s=.95); m.box(0, 0, 0, .4, .38, .5, 'gold', .02); m.box(0, .38, .02, .42, .08, .54, 'gold', .02); m.box(0, .46, -.1, .4, .4, .3, 'gold', .02); m.box(0, .86, -.02, .42, .14, .4, 'gold', .02); m.box(0, .5, .06, .3, .28, .02, 'orange', .005); m.sphere(-.08, .5, .2, .03, 'orange', 7); m.pop()
m = new('photobooth'); m.box(0, 0, 0, .74, 1.2, .62, 'gum', .03); quad(m, -.12, .1, .312, .4, .9, 'black'); quad(m, -.2, .3, .316, .22, .7, 'red'); [quad(m, .24, .5 + i * .15, .312, .13, .11, c) for i, c in enumerate(('white', 'cyan', 'yellow'))]; quad(m, 0, 1.03, .314, .6, .13, 'neony'); text(m, 'PHOTO', 0, 1.055, .32, .08, 'red', .008); m.cyl(-.12, .1, .2, .08, .2, 'silver', seg=10)
m = new('gacha', 1.3); m.kit('sh', 'gacha-machine')

# === le batiment ======================================================================================================
# un pan de mur : une case, contre le bord -z de la case (le mur est entre -z et +z du bord), la face interieure vers +z
WALLS = [('navy', 'purple', 'neonp', 'neonb'), ('slate', 'grey', None, None), ('coral', 'cream', 'neony', 'red'), ('teal', 'ivory', None, None), ('night', 'navy', 'neonb', None), ('brown', 'brick', None, None), ('gum', 'rose', 'neonp', None), ('leaf', 'mint', 'neong', None), ('gold', 'night', 'neony', None), ('darkwood', 'sand', None, None)]
for i, (a, b, n1, n2) in enumerate(WALLS):
    for suf, h in (('', 1.85), ('l', .62)):
        m = new('w%d%s' % (i, suf), 1, ao=.6, ground=0); k = min(.55, h * .45); m.box(0, 0, 0, 1, k, .14, a, 0); m.box(0, k, 0, 1, h - k, .14, b, 0); m.box(0, h, 0, 1, .06, .19, 'dark', 0); m.box(0, 0, .076, 1, .08, .014, 'dark', 0); m.box(0, 0, -.076, 1, .08, .014, 'dark', 0)
        for sgn in (1, -1):
            if n1: m.box(0, h - .17, sgn * .08, 1, .035, .025, n1, 0)
            if n2 and h > 1: m.box(0, h - .30, sgn * .08, 1, .035, .025, n2, 0)
m = new('wdoor', 1, ground=0); [m.box(x, 0, 0, .1, 1.25, .18, 'dark', .01) for x in (-.45, .45)]; m.box(0, 1.2, 0, 1, .1, .18, 'dark', .01); m.box(0, 1.22, .095, .5, .05, .01, 'neong', 0); m.box(0, 1.22, -.095, .5, .05, .01, 'neong', 0)
m = new('front', 1, ground=0); m.box(0, 0, 0, 1, .22, .14, 'brick', 0); m.box(0, .22, 0, 1, .03, .18, 'dark', 0); m.box(0, .56, 0, 1, .04, .09, 'dark', 0); [m.box(x, .25, 0, .04, .32, .07, 'dark', 0) for x in (-.48, .48)]; m.box(0, .24, 0, .94, .32, .02, 'glass', 0)
m = new('fronth', 1, ground=0); m.box(0, 0, 0, 1, .3, .14, 'brick', 0); m.box(0, .3, 0, 1, .03, .18, 'dark', 0); m.box(0, 1.55, 0, 1, .3, .14, 'brick', 0); m.box(0, 1.85, 0, 1, .06, .19, 'dark', 0); [m.box(x, .33, 0, .05, 1.22, .07, 'dark', 0) for x in (-.475, .475)]; m.box(0, .33, 0, .92, 1.22, .02, 'glass', 0); m.box(0, .95, 0, .94, .03, .05, 'dark', 0)
m = new('post', 1, ground=0); m.box(0, 0, 0, .3, .75, .3, 'brick', .02); m.box(0, .75, 0, .37, .08, .37, 'cream', .02)
m = new('posth', 1, ground=0); m.box(0, 0, 0, .3, 1.95, .3, 'brick', .02); m.box(0, 1.95, 0, .37, .08, .37, 'cream', .02)
m = new('gate', 1); [m.box(x, 0, 0, .12, 1.75, .14, 'navy', .02) or m.box(x, .1, .078, .035, 1.55, .012, 'neonp', 0) for x in (-1.06, 1.06)]; m.box(0, 1.62, 0, 2.3, .1, .2, 'navy', .02); m.box(0, 1.6, .1, 2.24, .03, .02, 'neonp', 0)
m = new('signboard', 1); m.box(0, 0, 0, 1, .62, .12, 'navy', .02); m.box(0, .02, .065, .98, .025, .02, 'neonb', 0); m.box(0, .575, .065, .98, .025, .02, 'neonp', 0)
m = new('mat', 1, ao=0); m.box(0, 0, 0, 1.9, .015, .7, 'red', .005); m.box(0, .004, 0, 1.75, .013, .56, 'gum', .004)
for c in GL:
    m = new('L_' + c, 1, ao=0); text(m, c, 0, 0, 0, .36, 'neony', .05)
m = new('forsale', 1); m.box(0, 0, 0, .08, .9, .08, 'wood', .01); m.box(0, .5, .05, 1.0, .5, .05, 'white', .02); quad(m, 0, .56, .078, .84, .38, 'neony'); text(m, 'A VENDRE', 0, .69, .085, .105, 'red', .01)
m = new('cone', 1); m.box(0, 0, 0, .26, .03, .26, 'orange', .01); m.cyl(0, .03, 0, .09, .32, 'orange', .025, 10); m.cyl(0, .13, 0, .072, .07, 'white', .053, 10)
m = new('pallet', 1); m.box(0, 0, 0, .9, .1, .8, 'wood', .01); [m.box(x, .1, z, .4, h, .36, c, .01) for x, z, h, c in ((-.21, -.18, .36, 'sand'), (.21, -.18, .5, 'wood'), (-.21, .2, .3, 'wood'), (.21, .2, .34, 'teal'))]
for i, c in enumerate(('cup', 'can', 'box')): m = new('trash%d' % i, 1, ao=.1); m.push((0, .05, 0), rz=90, ry=30 + i * 50); (m.cyl(0, -.08, 0, .045, .15, 'red', .06, 8, base=True) if i == 0 else m.cyl(0, -.07, 0, .045, .13, 'cyan', seg=9, base=True) if i == 1 else m.box(0, -.07, 0, .09, .15, .12, 'yellow', .005)); m.pop(); m.box(.09, 0, .07, .08, .012, .06, 'white', 0)

# === dehors ===========================================================================================================
m = new('tree_a', 1); m.limb = 15; m.kit('r', 'tree', (0, 0, 0), 2.9); m.limb = 0
m = new('tree_b', 1); m.limb = 15; m.kit('co', 'tree-large', (0, 0, 0), 2.2); m.limb = 0
m = new('bush', 1); m.limb = 15; [m.sphere(x, .13, z, r, 'leaf', 9, .85) for x, z, r in ((-.3, 0, .24), (0, .05, .27), (.3, -.03, .23))]; m.limb = 0
m = new('streetlamp', 1); m.cyl(0, 0, 0, .1, .15, 'slate', .06, 10); m.cyl(0, .15, 0, .04, 2.1, 'slate', seg=8); m.box(0, 2.2, .3, .06, .05, .7, 'slate', .01); m.box(0, 2.14, .55, .14, .07, .3, 'dark', .02); m.box(0, 2.12, .55, .1, .03, .24, 'lamp', .005)
for i, (k, n) in enumerate((('car', 'vehicle-suv'), ('car', 'vehicle-racer-low'), ('car', 'vehicle-vintage-racer'), ('car', 'vehicle-truck'))): m = new('car%d' % i, 1); m.kit(k, n, (0, 0, 0), 1.45)
def wheels(m, xs, zs, r): [m.push((x, r, z), rz=90) or m.cyl(0, -.07, 0, r, .14, 'black', seg=12, base=True) or m.cyl(0, -.075, 0, r * .5, .15, 'silver', seg=8, base=True) or m.pop() for x in xs for z in zs]
m = new('van', 1); m.box(0, .16, -.25, .96, 1.05, 1.9, 'white', .05); m.box(0, .16, 1.0, .9, .6, .55, 'orange', .08); m.box(0, .7, .85, .86, .36, .4, 'orange', .08); m.box(0, .74, 1.02, .78, .26, .1, 'glass', .01); [m.push((s * .486, .5, -.25), ry=s * 90) or quad(m, 0, 0, 0, 1.3, .4, 'orange') or text(m, 'KORIN', 0, .1, .006, .2, 'white', .01) or m.pop() for s in (-1, 1)]; wheels(m, (-.4, .4), (-.75, .85), .18); [m.box(x, .3, 1.28, .14, .1, .02, 'lamp', 0) for x in (-.3, .3)]
m = new('bus', 1); m.box(0, .16, 0, 1.0, 1.15, 3.4, 'yellow', .08); m.box(0, .62, 0, 1.012, .42, 3.1, 'glass', .01); m.box(0, .6, 1.62, .84, .5, .1, 'glass', .01); m.box(0, .36, 0, 1.014, .07, 3.3, 'red', 0); wheels(m, (-.42, .42), (-1.1, 1.1), .2); [m.box(x, .3, 1.7, .14, .1, .02, 'lamp', 0) for x in (-.34, .34)]
for i, (k, n, s) in enumerate((('c', 'building-a', 2.6), ('c', 'building-d', 2.6), ('c', 'building-g', 2.6), ('c', 'building-k', 2.4), ('s', 'building-type-b', 2.6), ('s', 'building-type-h', 2.6), ('s', 'building-type-m', 2.6), ('c', 'low-detail-building-wide-a', 3))): m = new('bld%d' % i, 1); m.kit(k, n, (0, 0, 0), s)
m = new('palm', 1); m.limb = 15; m.tube([(0, 0, 0), (.06, .7, 0), (.2, 1.4, 0), (.42, 2.0, 0)], .08, 'brown', 7); [m.push((.42, 2.0, 0), ry=i * 51.4) or m.faces([[(0, 0, -.02), (.45, .12, -.13), (.95, -.25, 0), (.45, .12, .13)], [(.45, .11, .13), (.95, -.26, 0), (.45, .11, -.13), (0, -.01, -.02)]], ('leaf', 'green')[i % 2]) or m.pop() for i in range(7)]; [m.sphere(.42 + .08 * math.cos(a), 1.92, .08 * math.sin(a), .06, 'choco', 6) for a in (0, 2, 4)]; m.limb = 0
m = new('pine', 1); m.limb = 15; m.kit('r', 'tree-pine', (0, 0, 0), 2.9); m.limb = 0

# === personnages : jambes (1, 2), bras (3, 4) et tete (5) ; la pose vient de l'instance (world.cpp) ===================
def person(name, src, s=.95 * S, kit='p', extra=None):
    m = Piece(name, ao=.3); ALL.append(m); g = GLB('%s/%s/Models/GLB format/%s.glb' % (KITS, KIT[kit], src)); j = g.j; nd = j['nodes']
    par = {c: i for i, n in enumerate(nd) for c in n.get('children', [])}
    def wp(i): t = np.array(nd[i].get('translation', [0, 0, 0]), float); return t + (wp(par[i]) if i in par else 0)
    jn = {n.get('name'): wp(i) for i, n in enumerate(nd)}; L = {'leg-left': 1, 'leg-right': 2, 'arm-left': 3, 'arm-right': 4}
    m.push(s=s)
    for i, n in enumerate(nd):
        if 'mesh' not in n or n.get('name', '').startswith('(%'): continue
        skin = 'skin' in n; J = j['skins'][n['skin']]['joints'] if skin else None
        for pr in j['meshes'][n['mesh']]['primitives']:
            a = pr['attributes']; V = g.acc(a['POSITION']).astype(float); N = g.acc(a['NORMAL']).astype(float); UV = g.acc(a['TEXCOORD_0']).astype(float); I = g.acc(pr['indices']).reshape(-1, 3).astype(int); lb = np.zeros(len(V), int)
            if skin:
                w = g.acc(a['WEIGHTS_0']); jt = g.acc(a['JOINTS_0'])[np.arange(len(V)), w.argmax(1)]; nm = np.array([nd[J[k]]['name'] for k in jt])
                for q, l in L.items():
                    s_ = nm == q; lb[s_] = l
                    if q.startswith('arm'): c = jn[q]; Rz = rot('z', math.radians(-62 if 'left' in q else 62)); V[s_] = (V[s_] - c) @ Rz.T + c; N[s_] = N[s_] @ Rz.T
            else: V = V + wp(i)
            u = np.clip(UV[:, 0] * 16, 0, 15.99).astype(int); m.add(V, N, np.c_[np.full(len(V), LAYER[kit]), u, np.clip(UV[:, 1] * 256, 0, 255)], I, lb)
    if extra: extra(m)
    m.pop()
    for q, l in L.items(): m.piv[l] = [*(jn[q] * s), 9 + l]
    return m
def toque(m): m.cyl(0, .66, 0, .12, .07, 'white', seg=12); m.sphere(0, .78, 0, .145, 'white', 10, .7); m.box(0, .16, .115, .2, .17, .02, 'white', .005)
def bun(m): m.sphere(0, .60, -.03, .205, 'greyhair', 12, .8); m.sphere(0, .80, -.05, .09, 'greyhair', 9); [m.torus(a * .075, .47, .19, .05, .01, 'gold', 'z', 12, 5) for a in (-1, 1)]
def tophat(m): m.cyl(0, .66, 0, .21, .025, 'black', seg=16); m.cyl(0, .68, 0, .13, .17, 'black', .14, 14); m.cyl(0, .69, 0, .134, .035, 'gold', .135, 14); m.tube([(-.09, .4, .2), (-.03, .425, .21), (.03, .425, .21), (.09, .4, .2)], .014, 'black', 5)
def phones(m): m.torus(0, .56, 0, .2, .02, 'neonb', 'z', 16, 5, 10, 170); [m.push((a * .2, .5, 0), rz=90) or m.cyl(0, -.03, 0, .065, .06, 'black', seg=10, base=True) or m.pop() for a in (-1, 1)]
def cam(m): m.box(.16, .42, .2, .09, .09, .14, 'black', .01); m.box(.16, .455, .28, .05, .05, .04, 'neonr', .005)
def visor(m): m.cyl(0, .6, 0, .2, .05, 'red', .19, 14); m.box(0, .61, .2, .26, .02, .14, 'red', .008); None
for c in 'abcdef': person('girl_' + c, 'character-female-' + c)
for c in 'abcdef': person('man_' + c, 'character-male-' + c)
person('worker', 'character-worker'); person('host', 'character-employee', kit='a'); person('cook', 'character-male-c', extra=toque); person('coder', 'character-gamer', kit='a')
person('gilda', 'character-female-b', extra=bun); person('barnabe', 'character-male-g', extra=tophat); person('leo', 'character-male-a', .72 * S, extra=visor); person('nina', 'character-female-d', extra=cam); person('robotman', 'character-robot'); person('alien', 'character-alien'); person('knight', 'character-knight'); person('dj', 'character-female-f', extra=phones)

# === icones de l'interface ============================================================================================
def icon(n, f): m = new('i_' + n, 1, ao=.2); f(m)
def coin_(m, y=.5, r=.45): m.push((0, y, 0), rx=90); m.cyl(0, -.06, 0, r, .12, 'gold', seg=24, base=True); m.cyl(0, .06, 0, r * .76, .02, 'orange', seg=24); m.pop(); m.extrude(star(5, r * .58, r * .27), .05, 'gold', (0, y, .1))
def ticket_(m, c='orange', c2='yellow'): m.push((0, .5, 0), rz=25); m.box(0, -.22, 0, .9, .44, .08, c, .03); m.box(0, -.16, .03, .6, .32, .04, c2, .01); m.extrude(star(5, .13, .06), .04, 'red', (0, 0, .09)); m.pop()
icon('coin', coin_); icon('tick', ticket_)
def face_(m, c, k): m.sphere(0, .5, 0, .42, c, 20); [m.sphere(x, .6, .36, .055, 'black', 8) for x in (-.14, .14)]; A = [math.pi + math.pi * i / 8 for i in range(9)]; m.tube([(.22 * math.cos(a), (.46 + .2 * math.sin(a)) if k > 0 else .36 if k == 0 else (.26 - .16 * math.sin(a)), .385) for a in A], .03, 'black', 6)
icon('happy', lambda m: face_(m, 'yellow', 1)); icon('soso', lambda m: face_(m, 'orange', 0)); icon('sad', lambda m: face_(m, 'coral', -1))
icon('star', lambda m: (m.push((0, .5, 0)), m.extrude(star(5, .48, .23), .2, 'gold', bevel=.06), m.pop())); icon('star0', lambda m: (m.push((0, .5, 0)), m.extrude(star(5, .48, .23), .2, 'slate', bevel=.06), m.pop()))
icon('wrench', lambda m: (m.push((0, .5, 0), rz=-40), m.box(0, -.4, 0, .14, .6, .1, 'silver', .03), m.torus(0, .3, 0, .15, .07, 'silver', 'z', 14, 6, -50, 230), m.pop()))
icon('bulb', lambda m: (m.sphere(0, .6, 0, .3, 'neony', 16), m.cyl(0, .16, 0, .13, .2, 'silver', .15, 12), m.cyl(0, .1, 0, .08, .06, 'dark', seg=10)))
def gear(m, c='silver', r=.34, x=0, y=.5): m.push((x, y, 0)); m.extrude([(q * math.cos(a), q * math.sin(a)) for i in range(8) for a, q in ((i * .7854 - .22, r), (i * .7854 - .15, r * 1.28), (i * .7854 + .15, r * 1.28), (i * .7854 + .22, r))], .16, c, bevel=.03); m.push(rx=90); m.cyl(0, .08, 0, r * .42, .02, 'dark', seg=14); m.pop(); m.pop()
icon('parts', gear)
icon('bug', lambda m: (m.sphere(0, .45, 0, .3, 'green', 12), m.sphere(0, .74, .1, .16, 'dark', 10), m.box(0, .3, .28, .03, .4, .04, 'dark', 0), [m.tube([(a * .2, .35 + i * .13, .1), (a * .45, .4 + i * .15, .1), (a * .5, .3 + i * .15, .1)], .025, 'dark', 5) for a in (-1, 1) for i in range(3)], [m.sphere(a * .07, .8, .22, .035, 'white', 6) for a in (-1, 1)], [m.sphere(a * .14, .5 + b, .25, .05, 'neony', 6) for a in (-1, 1) for b in (-.1, .08)]))
icon('broom', lambda m: (m.push((0, .5, 0), rz=30), m.cyl(0, -.1, 0, .03, .65, 'wood', seg=7), m.box(0, -.22, 0, .3, .14, .1, 'red', .03), m.box(0, -.5, 0, .4, .3, .1, 'straw', .02, 1), m.pop()))
icon('truck', lambda m: (m.box(-.15, .2, 0, .7, .5, .4, 'orange', .03), m.box(.38, .2, 0, .3, .34, .38, 'white', .05), m.box(.46, .36, 0, .16, .15, .4, 'glass', .01), [m.push((x, .16, .2), rx=90) or m.cyl(0, -.04, 0, .13, .08, 'black', seg=12) or m.cyl(0, .04, 0, .06, .02, 'silver', seg=8) or m.pop() for x in (-.28, .34)]))
icon('trophy', lambda m: (m.box(0, 0, 0, .4, .14, .4, 'darkwood', .02), m.lathe(0, 0, [(.14, .14), (.05, .22), (.05, .36), (.22, .5), (.3, .86)], 'gold', 16), [m.torus(a * .3, .66, 0, .12, .03, 'gold', 'z', 14, 6) for a in (-1, 1)], m.extrude(star(5, .13, .06), .04, 'orange', (0, .66, .27))))
icon('heart', lambda m: m.extrude([(.028 * 16 * math.sin(t) ** 3, .5 + .028 * (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t))) for t in [6.283 * i / 24 for i in range(24)]][::-1], .22, 'red', bevel=.05))
icon('cross', lambda m: [m.push((0, .5, 0), rz=a) or m.box(0, -.42, 0, .2, .84, .16, 'red', .04) or m.pop() for a in (-45, 45)]); icon('check', lambda m: (m.push((-.12, .32, 0), rz=45), m.box(0, -.1, 0, .17, .36, .16, 'green', .03), m.pop(), m.push((.12, .46, 0), rz=-38), m.box(0, -.32, 0, .17, .76, .16, 'green', .03), m.pop()))
icon('lock', lambda m: (m.box(0, .08, 0, .6, .46, .28, 'gold', .05), m.torus(0, .54, 0, .19, .055, 'silver', 'z', 14, 7, 0, 180), m.sphere(0, .34, .14, .06, 'dark', 8), m.box(0, .18, .14, .05, .14, .03, 'dark', 0)))
icon('hand', lambda m: (m.push((0, .5, 0), rz=25), m.box(0, -.42, 0, .3, .2, .16, 'blue', .03), m.box(0, -.22, 0, .36, .32, .16, 'white', .06), m.box(-.1, .06, 0, .12, .42, .12, 'white', .05), [m.box(.03 + i * .1, .04, 0, .1, .1 - i * .02, .13, 'white', .04) for i in range(2)], m.push((-.2, -.1, 0), rz=38), m.box(0, 0, 0, .1, .22, .12, 'white', .04), m.pop(), m.pop()))
icon('box', lambda m: (m.box(0, .05, 0, .7, .62, .7, 'sand', .02), m.box(0, .06, 0, .14, .625, .715, 'wood', 0)))
icon('food', lambda m: (m.kit('f', 'burger-cheese-double', (-.1, 0, 0), 2.1), m.kit('f', 'soda', (.38, 0, -.1), 1.7))); icon('event', lambda m: (m.box(-.3, 0, 0, .06, 1.0, .06, 'wood', .01), m.push((0, .7, 0)), m.extrude([(-.27, -.22), (.45, -.02), (-.27, .25)], .06, 'gum', bevel=.02), m.pop(), m.sphere(-.3, 1.02, 0, .06, 'gold', 8)))
icon('mega', lambda m: (m.push((0, .5, 0), rz=-70, ry=20), m.lathe(0, 0, [(.09, -.3), (.12, 0), (.34, .4)], 'red', 16, False), m.lathe(0, 0, [(.34, .4), (.12, .05), (0, .02)], 'cream', 16, False), m.cyl(0, -.38, 0, .11, .1, 'white', seg=12, base=True), m.pop(), m.box(-.1, .1, 0, .1, .3, .1, 'dark', .02)))
icon('bolt', lambda m: m.extrude([(-.05, .0), (.32, .56), (.06, .56), (.2, 1.0), (-.3, .42), (-.03, .42)], .16, 'yellow', bevel=.03))
icon('medal', lambda m: ([m.push((a * .14, .72, -.03), rz=a * 18) or m.box(0, -.1, 0, .17, .42, .04, 'red', .005) or m.pop() for a in (-1, 1)], coin_(m, .38, .32)))
icon('note', lambda m: ([m.push((x, .2, 0), rz=20, s=(1.2, .9, .8)) or m.sphere(0, 0, 0, .15, 'purple', 10) or m.pop() for x in (-.22, .28)], [m.box(x, .2, 0, .06, .62, .06, 'purple', .01) for x in (-.09, .41)], m.box(.16, .72, 0, .56, .14, .06, 'purple', .01)))
icon('clock', lambda m: (m.push((0, .5, 0), rx=90), m.cyl(0, -.08, 0, .44, .16, 'blue', seg=24, base=True), m.cyl(0, .08, 0, .36, .02, 'white', seg=24), m.pop(), m.box(0, .48, .12, .05, .28, .02, 'black', 0), m.box(.09, .48, .12, .2, .05, .02, 'black', 0)))
icon('people', lambda m: [(m.sphere(x, .72, z, .17, c, 12), m.lathe(x, z, [(.26, .12), (.22, .4), (.1, .54)], c2, 14)) for x, z, c, c2 in ((-.22, -.1, 'skin', 'blue'), (.24, .05, 'terra', 'orange'))])
icon('build', lambda m: (m.push((-.05, .45, 0), rz=-38), m.box(0, -.4, 0, .1, .66, .1, 'wood', .02), m.box(0, .22, 0, .5, .22, .2, 'slate', .04), m.pop())); icon('move', lambda m: (m.box(0, .44, 0, .5, .12, .12, 'cyan', .02), m.box(0, .25, 0, .12, .5, .12, 'cyan', .02), [m.push((x, y, 0), rz=r) or m.extrude([(-.15, -.06), (.15, -.06), (0, .14)], .12, 'cyan', bevel=.02) or m.pop() for x, y, r in ((0, .84, 0), (0, .16, 180), (.34, .5, -90), (-.34, .5, 90))]))
icon('sell', lambda m: (m.box(0, .05, 0, .56, .6, .4, 'slate', .04, 1), m.box(0, .66, 0, .66, .08, .46, 'slate', .03), m.box(0, .74, 0, .2, .07, .1, 'slate', .01), [m.box(x, .14, .2, .05, .42, .02, 'silver', 0) for x in (-.15, 0, .15)]))
icon('stats', lambda m: [m.box(x, 0, 0, .2, h, .2, c, .02) for x, h, c in ((-.32, .35, 'blue'), (-.05, .6, 'green'), (.22, .9, 'orange'))]); icon('menu', lambda m: [m.box(0, y, 0, .7, .14, .14, 'white', .05) for y in (.15, .43, .71)]); icon('help', lambda m: (m.torus(0, .72, 0, .2, .065, 'white', 'z', 16, 7, -80, 170), m.box(0, .3, 0, .13, .24, .13, 'white', .03), m.sphere(0, .13, 0, .09, 'white', 9)))
icon('studio', lambda m: (m.box(0, .28, 0, .9, .62, .1, 'black', .03), screen(m, 0, .32, .055, .82, .52, 6), m.box(0, .1, 0, .12, .2, .06, 'dark', 0), m.box(0, .04, .05, .44, .06, .3, 'dark', .02))); icon('market', lambda m: (m.box(0, .5, 0, .9, .1, .1, 'wood', 0), m.push((0, .4, 0), rz=-35), m.box(0, .14, 0, .5, .26, .26, 'darkwood', .04), m.box(0, -.3, 0, .09, .45, .09, 'wood', .02), m.pop(), m.cyl(.1, 0, 0, .32, .1, 'darkwood', seg=16)) if False else (m.push((.05, .55, 0), rz=-50), m.box(0, 0, 0, .52, .28, .28, 'brown', .05), [m.box(x, -.015, 0, .07, .31, .31, 'gold', .02) for x in (-.2, .2)], m.box(0, -.52, 0, .09, .56, .09, 'wood', .02), m.pop(), m.cyl(.15, 0, 0, .34, .1, 'darkwood', seg=16)))
icon('prize', lambda m: (m.box(0, .05, 0, .7, .5, .7, 'gum', .02), m.box(0, .5, 0, .78, .16, .78, 'gum', .03), m.box(0, .05, 0, .16, .62, .79, 'yellow', 0), m.box(0, .05, 0, .79, .62, .16, 'yellow', 0), [m.push((a * .13, .74, 0), rz=a * -30) or m.torus(0, 0, 0, .12, .04, 'yellow', 'z', 14, 6) or m.pop() for a in (-1, 1)])); icon('door', lambda m: (m.box(0, 0, 0, .7, .95, .1, 'wood', .02), m.box(0, .05, .02, .54, .82, .1, 'darkwood', .02), m.sphere(.2, .45, .1, .045, 'gold', 8)))
icon('gift', lambda m: ticket_(m, 'purple', 'lav')); icon('cup', lambda m: m.kit('f', 'cup-coffee', (0, 0, 0), 2.6)); icon('photo', lambda m: (m.box(0, .15, 0, .84, .56, .3, 'dark', .05), m.box(-.2, .7, 0, .24, .1, .2, 'dark', .02), m.push((0, .43, .15), rx=90), m.cyl(0, 0, 0, .2, .14, 'silver', seg=16), m.cyl(0, .14, 0, .14, .02, 'neonb', seg=16), m.pop()))
icon('up', lambda m: (m.push((0, .5, 0)), m.extrude([(-.15, -.45), (.15, -.45), (.15, .02), (.36, .02), (0, .46), (-.36, .02), (-.15, .02)], .2, 'neong', bevel=.04), m.pop())); icon('card', lambda m: (m.push((0, .5, 0), rz=8), m.box(0, -.42, 0, .62, .84, .06, 'white', .03), quad(m, 0, -.32, .034, .48, .5, 'purple'), quad(m, 0, .24, .034, .48, .08, 'gold'), m.pop())); icon('crown', lambda m: (m.lathe(0, 0, [(.3, .2), (.38, .44)], 'gold', 14, True), [m.push(ry=i * 60) or m.pyramid(.34, .42, 0, .16, .3, .1, 'gold') or m.sphere(.35, .74, 0, .05, 'neonr', 7) or m.pop() for i in range(6)]))
icon('rotate', lambda m: (m.torus(0, .5, 0, .32, .075, 'white', 'z', 22, 7, 20, 310), m.push((.33, .56, 0), rz=8), m.extrude([(-.2, -.02), (.2, -.02), (0, .26)], .14, 'white', bevel=.02), m.pop())); icon('crossw', lambda m: [m.push((0, .5, 0), rz=a) or m.box(0, -.42, 0, .2, .84, .16, 'white', .04) or m.pop() for a in (-45, 45)])

# === la gestion : livraisons, compteur, ombrieres, facture (econ.cpp) ==================================================
def cap_(m, c='orange'): m.cyl(0, .60, 0, .205, .07, c, .19, 14); m.sphere(0, .66, 0, .17, c, 12, .5); m.box(0, .605, .2, .27, .02, .15, c, .008)
def courier_(m): cap_(m); m.box(0, .16, .118, .2, .1, .02, 'orange', .005)
def postie(m): cap_(m, 'navy'); m.box(0, .66, .165, .07, .05, .02, 'gold', .005); m.box(-.2, .1, .02, .1, .17, .2, 'brown', .02); m.box(-.2, .22, .02, .11, .06, .21, 'darkwood', .01); m.tube([(-.17, .27, .06), (0, .38, .13), (.13, .4, .04)], .012, 'darkwood', 5)
def steward(m): [m.torus(a * .075, .47, .19, .05, .01, 'gold', 'z', 12, 5) for a in (-1, 1)]; m.box(.0, .30, .125, .045, .09, .02, 'red', .005); m.box(.2, .22, .12, .15, .2, .02, 'wood', .005); m.box(.2, .235, .132, .12, .15, .006, 'white', 0)
person('courier', 'character-male-a', extra=courier_); person('postie', 'character-female-c', extra=postie); person('manager', 'character-male-e', extra=steward)
m = new('crate', 1); m.kit('k', 'crate', (0, 0, 0), .24)
m = new('shelf_s'); m.kit('sh', 'shelf-boxes', (0, 0, 0), .72)
m = new('meter', 1); m.box(0, 0, 0, .62, .12, .3, 'stone', .02); m.box(0, .12, 0, .56, .92, .24, 'slate', .02); m.box(0, .16, .122, .46, .5, .02, 'grey', .01); m.box(0, .72, .122, .4, .22, .02, 'white', .01); quad(m, 0, .75, .135, .32, .14, 'screen')
m.push((0, .24, .14), s=.32); m.extrude([(-.05, .0), (.32, .56), (.06, .56), (.2, 1.0), (-.3, .42), (-.03, .42)], .06, 'yellow'); m.pop(); m.tube([(-.2, 1.04, 0), (-.2, 1.3, 0), (-.2, 1.3, -.2)], .03, 'dark', 6); m.box(.2, 1.04, 0, .08, .06, .08, 'dark', .01)
m = new('solar', 1); [m.box(x, 0, z, .1, h, .1, 'white', .01) for x in (-1.6, 1.6) for z, h in ((-1.2, 2.0), (1.2, 1.55))]
m.push((0, 1.78, 0), rx=10.6); m.box(0, 0, 0, 3.9, .06, 3.1, 'silver', .01); [m.box(-1.43 + i * .955, .06, -1.01 + j * 1.01, .9, .035, .95, 'navy', .005) or [m.box(-1.43 + i * .955 + a * .3, .096, -1.01 + j * 1.01, .012, .004, .95, 'sky', 0) for a in (-.5, .5)] or [m.box(-1.43 + i * .955, .096, -1.01 + j * 1.01 + b * .32, .9, .004, .012, 'sky', 0) for b in (-.5, .5)] for i in range(4) for j in range(3)]; m.pop()
m = new('battery', 1); m.box(0, 0, 0, .9, .1, .5, 'stone', .02); m.box(0, .1, 0, .8, .95, .42, 'white', .05); [m.box(-.22 + i * .15, .32, .215, .1, .42, .012, 'neong', 0) for i in range(4)]; m.box(0, .86, .215, .5, .05, .012, 'dark', 0)
m = new('placard', 1); m.cyl(0, 0, 0, .018, .62, 'wood', seg=6); m.box(0, .5, 0, .5, .3, .03, 'white', .008); text(m, 'GREVE', 0, .59, .022, .13, 'red', .008)
m = new('envelope', 1); m.box(0, 0, 0, .3, .2, .02, 'cream', .005); m.box(0, .08, .012, .05, .05, .01, 'red', .01)
icon('bill', lambda m: (m.push((0, .5, 0), rz=-8), m.box(0, -.3, 0, .92, .62, .08, 'cream', .03), m.faces([[(-.44, .3, .045), (0, -.04, .06), (.44, .3, .045)]], 'sand'), m.push((0, -.02, .07), rx=90), m.cyl(0, -.02, 0, .11, .04, 'red', seg=14, base=True), m.pop(), m.pop()))
icon('plug', lambda m: (m.push((0, .5, 0), rz=-35), m.box(0, -.12, 0, .44, .3, .26, 'green', .06), [m.box(x, .18, 0, .07, .24, .06, 'silver', .01) for x in (-.11, .11)], m.tube([(0, -.12, 0), (0, -.32, 0), (.1, -.44, 0), (.25, -.46, 0)], .045, 'dark', 7), m.pop()))
icon('sun', lambda m: (m.sphere(0, .5, 0, .26, 'yellow', 16), [m.push((0, .5, 0), rz=a * 45) or m.box(0, .33, 0, .08, .15, .06, 'orange', .02) or m.pop() for a in range(8)]))
icon('shelf', lambda m: m.kit('sh', 'shelf-boxes', (0, 0, 0), .95))
