"""models.py -- tous les modeles de Korinville : lots composes avec les kits de Kenney et pieces dans le meme style.

Convention : une case = 1 ; le lot est centre en (0, 0), le sol en y = 0, la facade vers +z. Le membre 15 est le vent
(mode 5), les autres sont ceux du modele (pack : pivot et mode ; gfx.cpp, VS_MODEL).
"""
import math
from meshlib import *

ALL = []
WALL, DARK, GREEN, AWN = (3, 2), (1, 2), (0, 1), (1, 1)


def new(name, **k):
    m = Model(name, **k); m.piv[15] = [0, 0, 0, 5]; ALL.append(m); return m


def tree(m, x, z, s=1.0, kind=0, ry=None):
    k, n = [('r', 'tree'), ('r', 'tree-tall'), ('r', 'tree-pine'), ('co', 'tree'), ('co', 'tree-large'), ('r', 'tree-pine-tall'), ('s', 'tree-large')][kind]
    m.limb = 15; m.kit(k, n, (x, 0, z), s, (x * 97 + z * 53) % 360 if ry is None else ry); m.limb = 0


def bush(m, x, z, r=.11, c='leaf', y=0):
    m.limb = 15; m.sphere(x, y + r * .55, z, r, c, 8, .85, rings=5); m.sphere(x + r * .8, y + r * .4, z + r * .3, r * .7, c, 8, .85, rings=4); m.limb = 0


def flowers(m, x, z, w, d, cols, n=8, y=0, seed=1):
    import random
    r = random.Random(seed + int(x * 100) + int(z * 10))
    for i in range(n):
        a, b = x + r.uniform(-w / 2, w / 2), z + r.uniform(-d / 2, d / 2); c = cols[i % len(cols)]
        m.cyl(a, y, b, .006, .07, 'green', seg=4, cap=False); m.sphere(a, y + .08, b, .028, c, 6, .7, rings=3)


def hedge(m, x, z, w, d, h=.14): m.limb = 15; m.box(x, 0, z, w, h, d, 'leaf', .03); m.limb = 0


def bench(m, x, z, ry=0, s=.42): m.kit('co', 'bench', (x, 0, z), s, ry)


def lampost(m, x, z, h=.62, c='slate'):
    m.cyl(x, 0, z, .028, .05, c, .02, 8); m.cyl(x, .05, z, .012, h - .1, c, seg=6, cap=False); m.sphere(x, h, z, .042, 'lamp', 8, rings=5); m.cyl(x, h + .03, z, .035, .025, c, .008, 8)


def awning(m, x, y, z, w, c1, c2='white', d=.16, h=.1, n=None):
    """store raye, contre un mur face a +z"""
    n = n or max(4, int(w / .09)); s = w / n
    for i in range(n):
        a, b = x - w / 2 + i * s, x - w / 2 + (i + 1) * s; c = c1 if i % 2 == 0 else c2
        m.faces([[(a, y, z), (a, y - h, z + d), (b, y - h, z + d), (b, y, z)], [(a, y - h, z + d), (a, y - h - .035, z + d), (b, y - h - .035, z + d), (b, y - h, z + d)],
                 [(b, y - .012, z), (b, y - h - .012, z + d), (a, y - h - .012, z + d), (a, y - .012, z)]], c, y - .3, y)


def parasol(m, x, z, c='red', s=1.0):
    m.push((x, 0, z), s=s); m.cyl(0, 0, 0, .009, .36, 'wood', seg=5); m.lathe(0, 0, [(.17, .30), (.09, .36), (0, .385)], c, 8, False, False)
    m.lathe(0, 0, [(0, .298), (.17, .30)], c, 8, False); m.cyl(0, .13, 0, .075, .012, 'white', seg=10, base=True); m.cyl(0, 0, 0, .04, .012, 'dark', seg=8)
    for a in (0, 2.1, 4.2): m.box(.125 * math.cos(a), 0, .125 * math.sin(a), .05, .075, .05, 'wood', .008)
    m.pop()


def ngon(n, r, a0=0): return [(r * math.cos(a0 + 2 * math.pi * i / n), r * math.sin(a0 + 2 * math.pi * i / n)) for i in range(n)]


def starpts(n=5, R=.5, r=.24, a0=math.pi / 2): return [((R if i % 2 == 0 else r) * math.cos(a0 + math.pi * i / n), (R if i % 2 == 0 else r) * math.sin(a0 + math.pi * i / n)) for i in range(2 * n)]


# --- enseignes : dessinees dans un cube d'environ 1, posees tournantes sur les toits ; ce sont aussi des icones ----------
def s_croissant(m):
    for i, (a, r) in enumerate([(-78, .07), (-52, .125), (-24, .17), (6, .185), (36, .17), (64, .125), (90, .07)]):
        t = math.radians(a - 96); m.push((.34 * math.cos(t), .34 * math.sin(t) + .16, 0), rz=a); m.sphere(0, 0, 0, r, 'orange' if i % 2 else 'pumpkin', 10, 1.05, rings=6); m.pop()


def s_cup(m):
    m.lathe(0, 0, [(.2, -.32), (.3, -.05), (.32, .2)], 'white', 14, False); m.cyl(0, .13, 0, .3, .03, 'choco', seg=14); m.torus(.36, .02, 0, .13, .04, 'white', 'z', 12, 6)
    m.cyl(0, -.38, 0, .42, .05, 'red', .46, 16, base=True)
    for x in (-.1, .1): m.tube([(x, .26, 0), (x + .05, .36, 0), (x - .04, .46, 0), (x + .02, .56, 0)], .025, 'white', 5)


def s_flower(m):
    for i in range(6): a = i * math.pi / 3; m.push((.26 * math.cos(a), .12 + .26 * math.sin(a), 0), s=(1, 1, .55)); m.sphere(0, 0, 0, .165, 'pink', 10, rings=6); m.pop()
    m.push((0, .12, 0), s=(1, 1, .8)); m.sphere(0, 0, 0, .16, 'yellow', 10, rings=6); m.pop(); m.tube([(0, -.05, 0), (.02, -.3, 0), (0, -.5, 0)], .035, 'green', 6)
    m.push((.13, -.32, 0), s=(1, .5, .4), rz=30); m.sphere(0, 0, 0, .14, 'green', 8, rings=5); m.pop()


def s_carrot(m):
    m.push((0, 0, 0), rz=28); m.lathe(0, 0, [(0, -.5), (.09, -.32), (.17, 0), (.2, .16), (.12, .24)], 'carrot', 12)
    for a in (-30, 0, 30): m.push((0, .22, 0), rz=a); m.lathe(0, 0, [(.02, 0), (.05, .14), (0, .32)], 'green', 6); m.pop()
    m.pop()


def s_ice(m):
    m.lathe(0, 0, [(0, -.5), (.21, .02)], 'wood', 12, True); m.sphere(0, .1, 0, .215, 'rose', 12); m.sphere(-.02, .34, 0, .175, 'mint', 12); m.sphere(.02, .53, 0, .06, 'berry', 8)


def s_pizza(m):
    m.extrude([(0, -.46), (.34, .28), (-.34, .28)], .1, 'wheat', bevel=.03); m.tube([(-.37, .31, 0), (0, .36, 0), (.37, .31, 0)], .075, 'terra', 8)
    for x, y in ((-.12, .14), (.13, .1), (0, -.12)): m.push((x, y, 0), rx=90); m.cyl(0, -.075, 0, .075, .15, 'red', seg=10, base=True); m.pop()


def s_book(m):
    m.push(rz=12); m.box(0, -.42, 0, .56, .84, .2, 'blue', .03); m.box(.03, -.38, 0, .56, .76, .15, 'ivory', .01); m.box(-.02, .06, .101, .3, .1, .01, 'gold', 0); m.box(-.02, -.12, .101, .3, .04, .01, 'gold', 0); m.pop()


def s_fish(m): m.push((0, 0, 0), ry=90); m.kit('v', 'fish-large', (0, -.2, 0), 2.1); m.pop()


def s_shirt(m):
    m.extrude([(-.22, -.42), (.22, -.42), (.22, .08), (.36, -.02), (.5, .16), (.24, .4), (.1, .4), (0, .3), (-.1, .4), (-.24, .4), (-.5, .16), (-.36, -.02), (-.22, .08)], .16, 'purple', bevel=.035)
    m.box(0, -.12, .075, .44, .1, .02, 'yellow', 0)


def s_burger(m):
    m.cyl(0, -.32, 0, .36, .12, 'terra', .38, 16, bevel=.03, base=True); m.cyl(0, -.2, 0, .41, .05, 'lime', seg=9, base=True); m.cyl(0, -.15, 0, .38, .12, 'choco', seg=16, base=True, bevel=.03)
    m.box(0, -.04, 0, .62, .03, .62, 'yellow', .004); m.cyl(0, -.01, 0, .37, .06, 'red', seg=16, bevel=.02); m.sphere(0, .05, 0, .39, 'orange', 16, .8, half=True)
    for a, r in ((0, 0), (1, .17), (2.3, .19), (3.6, .17), (5, .19)): m.sphere(r * math.cos(a), .05 + .312 * math.sqrt(1 - (r / .39) ** 2), r * math.sin(a), .025, 'ivory', 5, rings=3)


def s_blocks(m):
    m.box(-.18, -.42, 0, .32, .32, .32, 'red', .03); m.box(.18, -.42, .02, .32, .32, .32, 'blue', .03); m.push((0, -.1, 0), ry=20); m.box(0, 0, 0, .32, .32, .32, 'yellow', .03); m.pop()
    m.push((0, .22, 0), ry=20); m.pyramid(0, 0, 0, .34, .26, .34, 'green'); m.pop()


def s_note(m):
    for x, y in ((-.2, -.3), (.22, -.22)): m.push((x, y, 0), rz=20, s=(1, .75, .8)); m.sphere(0, 0, 0, .15, 'navy', 10); m.pop()
    m.box(-.09, -.28, 0, .06, .68, .07, 'navy', .01); m.box(.33, -.2, 0, .06, .68, .07, 'navy', .01); m.extrude([(-.12, .26), (.36, .34), (.36, .5), (-.12, .42)], .09, 'navy', bevel=.01)


def s_tv(m):
    m.box(0, -.34, 0, .84, .6, .16, 'black', .04); m.box(0, -.28, .075, .72, .48, .02, 'neonb', 0); m.box(0, -.44, 0, .1, .1, .1, 'grey', .01); m.box(0, -.48, 0, .42, .05, .22, 'grey', .015)
    m.faces([[(-.1, -.17, .097), (.16, -.04, .097), (-.1, .09, .097)]], 'white')


def s_gem(m, c='cyan', y=0):
    m.push((0, y, 0)); m.lathe(0, 0, [(0, -.42), (.42, .1), (.27, .32)], c, 8, True, False); m.pop()


def s_film(m):
    m.box(0, -.4, 0, .84, .5, .12, 'black', .02); m.push((-.42, .12, 0), rz=16)
    for i in range(6): m.extrude([(i * .14, 0), (i * .14 + .14, 0), (i * .14 + .17, .13), (i * .14 + .03, .13)], .12, 'white' if i % 2 else 'black', bevel=.004)
    m.pop()
    for y in (-.02, -.14, -.26): m.box(0, y, .061, .7, .025, .006, 'silver', 0)


def s_bag(m):
    m.box(0, -.44, 0, .6, .62, .3, 'coral', .02, 1.06); m.torus(0, .18, .1, .15, .022, 'white', 'z', 12, 6, 0, 180); m.torus(0, .18, -.1, .15, .022, 'white', 'z', 12, 6, 0, 180); m.extrude(starpts(5, .16, .07), .03, 'white', (0, -.12, .155), bevel=.005)


def s_hotel(m):
    m.box(-.2, -.4, 0, .15, .7, .16, 'neonr', .02); m.box(.2, -.4, 0, .15, .7, .16, 'neonr', .02); m.box(0, -.12, 0, .3, .14, .16, 'neonr', .02)
    for i in (-1, 0, 1): m.extrude(starpts(5, .11, .05), .06, 'neony', (i * .24, .44, 0), bevel=.01)


def s_gift(m):
    m.box(0, -.4, 0, .66, .5, .66, 'purple', .03); m.box(0, .08, 0, .74, .14, .74, 'purple', .03); m.box(0, -.4, 0, .14, .63, .75, 'gold', .005); m.box(0, -.4, 0, .75, .63, .14, 'gold', .005)
    m.torus(-.12, .32, 0, .11, .04, 'gold', 'z', 12, 6); m.torus(.12, .32, 0, .11, .04, 'gold', 'z', 12, 6)


SIGNS = dict(croissant=s_croissant, cup=s_cup, flower=s_flower, carrot=s_carrot, ice=s_ice, pizza=s_pizza, book=s_book, fish=s_fish, shirt=s_shirt, burger=s_burger,
             blocks=s_blocks, note=s_note, tv=s_tv, gem=s_gem, film=s_film, bag=s_bag, hotel=s_hotel, gift=s_gift)


def sign(m, fn, x, y, z, s=.5):
    """l'enseigne tournante sur un mat ; membre 1"""
    m.cyl(x, y, z, .03, .16, 'slate', .02, 8); m.pivot(1, x, 0, z, 1); m.push((x, y + .16 + .48 * s, z), s=s); fn(m); m.pop(); m.limb = 0


# === maisons ==============================================================================================================
def house(name, kit, s, z=-.12, trees=(), bushes=(), path=0.0, fence=True, extra=None, w=2, d=2, x=0):
    m = new(name); m.kit('s', kit, (x, 0, z), s)
    fz = z + .5 * s
    if path is not None:
        n = max(1, int((d / 2 - fz) / .17))
        for i in range(n): m.box(path, .0, fz + .09 + i * .17, .22, .018, .13, 'stone', .01)
        m.box(path + .28, 0, d / 2 - .10, .035, .16, .035, 'wood', .006); m.box(path + .28, .15, d / 2 - .10, .07, .07, .11, 'red', .012)   # la boite aux lettres
    for t in trees: tree(m, *t)
    for b in bushes: bush(m, *b)
    if fence:
        a, b = w / 2 - .06, d / 2 - .06
        def run(x0, z0, x1, z1):
            L = math.hypot(x1 - x0, z1 - z0); n = max(1, round(L / .16)); ry = math.degrees(math.atan2(-(z1 - z0), x1 - x0))
            for i in range(n + 1): t = i / n; m.box(x0 + (x1 - x0) * t, 0, z0 + (z1 - z0) * t, .032, .15, .032, 'white', .008)
            for y in (.055, .105): m.push(((x0 + x1) / 2, y, (z0 + z1) / 2), ry=ry); m.box(0, 0, 0, L, .022, .014, 'white', 0); m.pop()
        run(-a, -b, a, -b); run(-a, -b, -a, b); run(a, -b, a, b); p = path if path is not None else 0
        run(-a, b, p - .2, b)
        if p + .36 < a: run(p + .36, b, a, b)
    if extra: extra(m)
    return m


def pool(m, x, z, w, d):
    m.box(x, 0, z, w + .12, .035, d + .12, 'ivory', .015); m.box(x, .01, z, w, .03, d, 'water', 0)


house('house1', 'building-type-h', 1.28, trees=[(-.78, .62, .85, 3), (.8, -.75, .9, 0)], bushes=[(.55, .55), (.78, .5, .09, 'green')])
house('house2', 'building-type-a', 1.28, trees=[(.8, .66, .9, 0), (-.82, -.78, .8, 2)], bushes=[(-.6, .56), (-.8, .5, .08, 'green'), (.5, .58, .08)])
house('house3', 'building-type-i', 1.28, trees=[(-.8, .68, .75, 4)], bushes=[(.4, .57, .09), (.62, .55), (.82, .6, .08)], extra=lambda m: flowers(m, -.4, .66, .4, .16, ['yellow', 'pink', 'white'], 9))
house('house4', 'building-type-c', 1.3, trees=[(.82, .7, .85, 0), (.82, -.8, .8, 5)], bushes=[(-.5, .58), (-.75, .56, .09, 'green')])
house('house5', 'building-type-g', 1.22, trees=[(-.8, .7, .8, 3), (.82, .72, .7, 3)], bushes=[(.45, .62, .08), (-.4, .62, .08)], extra=lambda m: flowers(m, .15, .72, .3, .12, ['red', 'white'], 7))
house('house6', 'building-type-e', 1.28, trees=[(-.82, .7, .8, 0), (.8, .7, .8, 0)], bushes=[(.45, .56, .09), (-.45, .56, .09)])
house('house7', 'building-type-k', 1.4, x=-.3, path=-.3, trees=[(.72, -.65, 1.0, 1), (.8, .72, .7, 3)], bushes=[(.3, -.75), (.3, .1, .1)], extra=lambda m: (parasol(m, .62, .15, 'orange', 1.1), flowers(m, .4, .72, .4, .16, ['pink', 'purple'], 8)))
house('house8', 'building-type-l', 1.4, x=-.28, path=-.28, trees=[(.78, -.72, .9, 5)], bushes=[(.3, .72, .1)], extra=lambda m: pool(m, .62, .12, .5, .8))
house('house9', 'building-type-d', 1.42, w=3, path=0, trees=[(-1.28, .65, .95, 0), (1.28, -.75, .95, 1), (1.3, .68, .7, 3)], bushes=[(.7, .64), (.95, .62, .09), (-.8, .62, .1)])
house('house10', 'building-type-n', 1.45, w=3, path=.2, z=-.05, d=3, trees=[(-1.25, 1.2, .95, 0), (1.25, 1.2, .85, 3), (-1.25, -1.25, 1.0, 5), (1.28, -1.25, .9, 1)], bushes=[(-.8, 1.0), (.8, 1.05, .09)], extra=lambda m: (pool(m, .35, -1.18, .9, .34), flowers(m, -.55, 1.25, .6, .2, ['yellow', 'red', 'white'], 12)))
house('house11', 'building-type-t', 1.55, w=3, d=3, z=-.15, trees=[(-1.2, 1.15, 1.0, 1), (1.2, 1.15, 1.0, 1), (-1.25, -1.2, 1.1, 5), (1.25, -1.2, 1.1, 5)], extra=lambda m: (hedge(m, -.7, 1.3, .8, .14), hedge(m, .75, 1.3, .7, .14), flowers(m, -.6, 1.12, .7, .12, ['pink', 'white', 'purple'], 12), flowers(m, .6, 1.12, .7, .12, ['pink', 'white', 'purple'], 12), pool(m, 0, -1.22, 1.0, .3)))

m = new('house12'); m.kit('m', 'building-sample-house-b', (-.42, 0, -.02), .86, recolor={}); m.kit('m', 'building-sample-tower-b', (.5, 0, -.08), .9); tree(m, .82, .8, .6, 3); bush(m, .1, .8, .1); bush(m, -.86, .86, .09)
m = new('house13'); m.kit('m', 'building-sample-tower-a', (-.46, 0, -.1), .92); m.kit('m', 'building-sample-tower-c', (.46, 0, -.1), .92); tree(m, 0, .78, .7, 0); bench(m, .45, .84, 0, .36); bench(m, -.5, .84, 0, .36)


def garden(m, a, b, t=.75, k=0):
    for x in (-a, a): tree(m, x, b, t, k); bush(m, x * .72, b + .04, .09)


m = new('house14'); m.kit('c', 'building-m', (0, 0, -.12), 1.22); garden(m, .85, .84)
m = new('house15'); m.kit('c', 'building-l', (0, 0, -.12), 1.2); garden(m, .86, .86, .7, 3); hedge(m, -.45, .9, .5, .1, .11); hedge(m, .45, .9, .5, .1, .11)
m = new('house16'); m.kit('c', 'building-j', (0, 0, -.35), 1.32); garden(m, 1.3, .75, .9, 1); flowers(m, -.6, .8, .7, .3, ['yellow', 'pink', 'white'], 14); flowers(m, .6, .8, .7, .3, ['red', 'white', 'purple'], 14)
m = new('house17'); m.kit('c', 'building-skyscraper-e', (0, 0, -.1), 1.32); garden(m, .86, .86, .7, 3)
m = new('house18'); m.kit('c', 'building-skyscraper-c', (0, 0, -.1), 1.3); garden(m, .86, .86, .75, 1)
m = new('house19'); m.kit('c', 'building-skyscraper-d', (-.62, 0, -.3), 1.3); m.kit('c', 'building-skyscraper-a', (.72, 0, .1), 1.2)
tree(m, -.9, 1.15, 1, 1); tree(m, -.2, 1.2, .8, 3); tree(m, 1.3, 1.25, .8, 0); m.box(0, .0, 1.1, .8, .05, .5, 'stone', .02); m.box(0, .03, 1.1, .7, .03, .4, 'water', 0)


# === commerces ============================================================================================================
def shop(name, kit, s, sg, wall, dark, aw, roof, x=0, z=-.18, sgx=0, sgz=None, ss=.72, extra=None, trim=None, awx=0, aww=None, awy=.40, k='c'):
    m = new(name); rc = {WALL: wall, DARK: dark, GREEN: aw[0], AWN: aw[0]}
    if trim: rc[(0, 2)] = trim
    if k == 'c': m.kit('c', kit, (x, 0, z), s, recolor=rc)
    V = np.concatenate(m.V); fz = V[:, 2].max()
    if aww: awning(m, awx + x, awy, z + aww[1], aww[0], *aw)
    if sg: sign(m, SIGNS[sg], sgx + x, roof, z if sgz is None else sgz, ss)
    if extra: extra(m)
    return m


def crates(m, x, z, c):
    for i, k in enumerate(c):
        m.push((x + i * .17, .07, z), rx=18); m.box(0, 0, 0, .15, .07, .13, 'wood', .008)
        for j in range(6): m.sphere(-.045 + (j % 3) * .045, .078, -.03 + (j // 3) * .06, .026, k, 6, rings=3)
        m.pop()


shop('shop_bakery', 'building-c', 1.35, 'croissant', 'cream', 'brick', ('orange', 'white'), 1.17, aww=(1.0, .72), extra=lambda m: (parasol(m, .72, .78, 'orange'), bush(m, -.82, .85, .09)))
shop('shop_florist', 'building-a', 1.25, 'flower', 'rose', 'green', ('green', 'white'), 1.6, aww=(.95, .56), extra=lambda m: (flowers(m, -.45, .7, .6, .22, ['red', 'yellow', 'pink', 'white'], 22), flowers(m, .55, .72, .6, .22, ['purple', 'orange', 'white'], 20), tree(m, -.85, .8, .55, 3)))
shop('shop_cafe', 'building-h', 1.25, 'cup', 'ivory', 'darkwood', ('red', 'white'), 1.6, aww=(.95, .6), extra=lambda m: (parasol(m, -.6, .78, 'red', 1.05), parasol(m, 0, .8, 'white', 1.05), parasol(m, .6, .78, 'red', 1.05)))
shop('shop_grocer', 'building-e', 1.1, 'carrot', 'mint', 'teal', ('green', 'white'), .97, aww=(1.45, .53), extra=lambda m: (crates(m, -.7, .55, ['red', 'carrot', 'lime']), crates(m, .32, .55, ['grape', 'yellow', 'berry']), tree(m, .86, .84, .5, 3)))
shop('shop_icecream', 'building-b', 1.2, 'ice', 'rose', 'purple', ('pink', 'white'), 1.55, aww=(1.05, .56), extra=lambda m: (parasol(m, -.65, .78, 'pink'), parasol(m, .65, .78, 'cyan')))
shop('shop_pizzeria', 'building-d', 1.35, 'pizza', 'cream', 'red', ('red', 'white'), 1.74, aww=(1.0, .6), extra=lambda m: (parasol(m, -.68, .75, 'green'), parasol(m, .68, .75, 'red'), bush(m, 0, .88, .08)))
shop('shop_books', 'building-g', 1.2, 'book', 'sand', 'navy', ('blue', 'white'), 2.03, aww=(1.05, .55), extra=lambda m: (bench(m, .55, .8), tree(m, -.8, .8, .7, 0)))
shop('shop_fish', 'building-c', 1.35, 'fish', 'sky', 'blue', ('blue', 'white'), 1.17, aww=(1.0, .72), extra=lambda m: (m.kit('v', 'barrel', (.7, 0, .72), .55), m.kit('v', 'box', (.45, 0, .8), .5), crates(m, -.8, .78, ['silver', 'sky'])))
shop('shop_clothes', 'building-f', 1.25, 'shirt', 'lav', 'purple', ('purple', 'white'), 2.1, aww=(.95, .62), extra=lambda m: (tree(m, -.8, .8, .6, 3), tree(m, .8, .8, .6, 3)))
shop('shop_burger', 'building-e', 1.12, 'burger', 'yellow', 'red', ('red', 'yellow'), .98, ss=.85, aww=(1.45, .54), extra=lambda m: (parasol(m, -.55, .8, 'yellow'), parasol(m, .55, .8, 'red')))
shop('shop_toys', 'building-a', 1.32, 'blocks', 'yellow', 'blue', ('red', 'yellow'), 1.68, ss=.82, aww=(1.0, .6), extra=lambda m: (m.box(.62, 0, .8, .14, .14, .14, 'green', .02), m.box(.8, 0, .74, .14, .14, .14, 'red', .02), m.box(.7, .14, .78, .13, .13, .13, 'blue', .02), tree(m, -.8, .8, .6, 3)))
shop('shop_music', 'building-h', 1.25, 'note', 'coral', 'night', ('yellow', 'white'), 1.6, ss=.85, aww=(.95, .6), extra=lambda m: (bench(m, .55, .82), lampost(m, -.75, .8)))
shop('shop_electro', 'building-i', 1.2, 'tv', 'silver', 'night', ('blue', 'white'), 2.0, ss=.82, extra=lambda m: (tree(m, -.85, .85, .6, 3), tree(m, .85, .85, .6, 3)))
shop('shop_jewelry', 'building-d', 1.35, 'gem', 'ivory', 'purple', ('purple', 'ivory'), 1.74, ss=.75, aww=(1.0, .6), extra=lambda m: (bush(m, -.7, .8, .11), bush(m, .65, .8, .11), m.box(0, .0, .8, .3, .02, .34, 'red', 0)))


def cinema(m):
    m.box(0, .62, .78, 1.7, .26, .3, 'red', .03); m.box(0, .68, .932, 1.5, .14, .01, 'lamp', 0)
    for i in range(12): m.sphere(-.77 + i * .14, .895, .92, .022, 'neony', 6, rings=3)
    for x in (-.78, .78): m.box(x, .88, .78, .1, .75, .24, 'red', .03); m.box(x, .95, .91, .05, .6, .012, 'neonp', 0)
    m.box(0, 0, 1.0, .5, .012, .6, 'red', 0)
    for x in (-.3, .3): m.cyl(x, 0, .95, .02, .2, 'gold', seg=6); m.cyl(x, 0, 1.2, .02, .2, 'gold', seg=6)
    for x in (-1.2, 1.2): tree(m, x, 1.1, .8, 3)


shop('shop_cinema', 'building-k', 1.28, 'film', 'coral', 'night', ('red', 'white'), 1.88, ss=1.0, z=.05, extra=cinema)
shop('shop_market', 'building-n', 1.12, 'bag', 'ivory', 'teal', ('coral', 'white'), 2.78, ss=1.0, z=-.25, extra=lambda m: (tree(m, -1.25, 1.2, .8, 3), tree(m, 1.25, 1.2, .8, 3), bench(m, -.7, 1.2), bench(m, .7, 1.2), flowers(m, 0, 1.2, .5, .25, ['pink', 'white', 'yellow'], 12)))
shop('shop_hotel', 'building-l', 1.35, 'hotel', 'cream', 'brick', ('red', 'gold'), 3.06, ss=.95, z=-.35, extra=lambda m: (m.box(0, .0, .8, .4, .012, .7, 'red', 0), tree(m, -.7, 1.0, .9, 1), tree(m, .7, 1.0, .9, 1), pool(m, -1.15, -.1, .45, 1.0), parasol(m, 1.15, .2, 'yellow', 1.2), parasol(m, 1.15, -.5, 'yellow', 1.2), hedge(m, -1.15, .62, .55, .1), hedge(m, 1.15, .7, .55, .1), garden(m, 1.3, 1.25, .6, 3)))


def mall(m):
    m.box(0, 0, -.2, 3.4, .95, 2.3, 'ivory', .05); m.box(0, .95, -.2, 3.5, .12, 2.4, 'teal', .04); m.box(0, .06, .955, 3.0, .6, .04, 'glass', 0)
    for i in range(9): m.box(-1.5 + i * .375, .04, .97, .05, .68, .06, 'white', .01)
    m.push((0, 0, .75)); m.cyl(0, 0, 0, .62, 1.35, 'glassd', seg=20); m.cyl(0, 1.32, 0, .68, .1, 'white', seg=20, base=True); m.sphere(0, 1.42, 0, .6, 'glass', 18, .75, half=True)
    for i in range(10): a = 2 * math.pi * i / 10; m.cyl(.63 * math.cos(a), 0, .63 * math.sin(a), .025, 1.35, 'white', seg=6, cap=False)
    m.pop(); m.box(-1.2, 1.07, -.5, .7, .3, .7, 'grey', .03); m.box(1.2, 1.07, -.5, .7, .3, .7, 'grey', .03); m.kit('i', 'solar-panel-landscape-group', (-.0, 1.07, -.75), .8)
    awning(m, -1.15, .84, .97, .9, 'coral', 'white', .2); awning(m, 1.15, .84, .97, .9, 'yellow', 'white', .2)
    for x in (-1.75, 1.75): tree(m, x, 1.6, .9, 3)
    for x in (-1.1, 1.1): flowers(m, x, 1.65, .7, .25, ['pink', 'yellow', 'white'], 14); bench(m, x, 1.4)
    sign(m, s_gift, 0, 1.86, .75, .7)


mall(new('shop_mall'))


# === usines ===============================================================================================================
def smoke_at(*p): return p


IW, ID, IY = (4, 2), (5, 2), (5, 1)
m = new('fac_wood'); m.kit('i', 'building-h', (.42, 0, -.35), 1.25); m.kit('v', 'tree-log', (-.75, .12, .7), 1.0, 90); m.kit('v', 'tree-log', (-.75, .12, .45), 1.0, 90); m.kit('v', 'tree-log', (-.75, .32, .57), 1.0, 90)
m.kit('v', 'resource-planks', (.35, 0, .95), 1.6); m.kit('v', 'resource-planks', (.95, 0, .95), 1.6, 40); m.cyl(-1.1, .0, -.95, .1, .35, 'dark', seg=8); m.push((-.95, 0, -.6)); m.box(0, 0, 0, .7, .28, .3, 'orange', .03); m.pivot(1, 0, .34, 0, 2); m.push((0, .34, 0), rx=90); m.cyl(0, -.012, 0, .26, .024, 'silver', seg=18, base=True, smooth=False); m.pop(); m.limb = 0; m.pop(); tree(m, 1.25, .3, .8, 2); tree(m, -1.25, -.1, .8, 2)
m = new('fac_brick'); m.kit('i', 'building-n', (.8, 0, -1.0), 1.2)
for i in range(3):
    for j in range(2 - (i > 1)): m.box(-.95 + j * .02, i * .12, .75 + (i % 2) * .02, .5, .11, .36, 'brick', .012)
m.box(-.35, 0, .85, .42, .24, .3, 'brick', .012); m.kit('w', 'cargo-pile-a', (.75, 0, .95), .24); m.cyl(-.8, 0, -.55, .42, .5, 'brick', .3, 14); m.sphere(-.8, .5, -.55, .3, 'terra', 14, .7, half=True); m.cyl(-.8, .62, -.55, .1, .5, 'brick', .08, 10); m.box(-.8, 0, -.12, .2, .25, .06, 'black', .01)
m = new('fac_glass'); m.kit('i', 'building-e', (0, 0, -.45), 1.35); m.kit('i', 'detail-tank', (-.85, 0, .85), 1.1)
for i in range(5): m.push((.35 + i * .17, 0, .9), rx=-12); m.box(0, .03, 0, .03, .42, .5, 'glass', .004); m.pop()
m.box(.7, 0, .9, .95, .05, .55, 'wood', .01)
m = new('fac_steel'); m.kit('i', 'building-m', (-.35, 0, -.2), 1.3); m.kit('i', 'chimney-medium', (.85, 0, -.7), 1.05); m.kit('i', 'chimney-large', (.85, 0, .15), .5)
for i in range(3): m.box(.75, .0 + i * .075, 1.0, .9, .03, .28, 'slate', 0); m.box(.75, .03 + i * .075, 1.0, .9, .03, .06, 'slate', 0)
m.box(-.6, 0, 1.15, .4, .2, .3, 'orange', .03)
m = new('fac_tools'); m.kit('i', 'building-g', (0, 0, -.35), 1.4); m.kit('v', 'workbench-anvil', (-.8, 0, .85), 1.3); m.kit('v', 'box-large', (.7, 0, .9), .9); m.kit('v', 'box', (1.05, 0, .95), .9); m.kit('v', 'barrel', (.35, 0, 1.0), .7)

# === reserves =============================================================================================================
m = new('sto_shed'); m.box(0, 0, -.1, 1.2, .55, .95, 'red', .02); m.prism(0, .55, -.1, 1.2, .42, .95, 'dark', .09, 'red'); m.box(0, 0, .38, .5, .42, .03, 'white', .01); m.box(0, .02, .39, .42, .36, .03, 'brick', .005)
for s in (1, -1): m.push((0, .2, .41), rz=41 * s); m.box(0, -.02, 0, .5, .035, .015, 'white', 0); m.pop()
m.kit('v', 'box', (-.75, 0, .6), .8); m.kit('v', 'barrel', (.72, 0, .6), .6); tree(m, -.8, -.75, .7, 0)
m = new('sto_silo')
for x, h in ((-.38, 1.55), (.42, 1.25)):
    m.cyl(x, 0, -.1, .34, h, 'silver', seg=16); m.sphere(x, h, -.1, .34, 'red', 16, .7, half=True)
    for k in range(5): m.torus(x, .15 + k * (h - .2) / 4, -.1, .342, .012, 'slate', 'y', 16, 4)
m.box(.02, .9, -.1, .3, .08, .12, 'slate', .01); m.kit('v', 'box', (0, 0, .65), .9); m.kit('v', 'box-large', (.45, 0, .68), .75); bush(m, -.7, .7)
m = new('sto_barn'); m.box(0, 0, -.2, 2.0, .8, 1.7, 'red', .02); m.prism(0, .8, -.2, 2.0, .75, 1.7, 'grey', .12, 'red'); m.box(0, 0, .66, .8, .62, .03, 'white', .01); m.box(-.18, .03, .68, .34, .54, .02, 'brick', 0); m.box(.18, .03, .68, .34, .54, .02, 'brick', 0)
for x in (-.75, .75): m.box(x, .3, .655, .3, .26, .02, 'white', 0); m.box(x, .33, .662, .24, .2, .02, 'glassd', 0)
m.push((1.15, 0, -.6)); m.cyl(0, 0, 0, .3, 1.5, 'silver', seg=14); m.sphere(0, 1.5, 0, .3, 'red', 14, .8, half=True); m.pop()
for x, z in ((-1.0, 1.05), (-.7, 1.15), (-.85, 1.05)): m.push((x, .13 + (.22 if x == -.85 else 0), z), rx=90); m.cyl(0, -.13, 0, .13, .26, 'straw', seg=12, base=True); m.pop()
tree(m, -1.25, -1.2, 1, 0); m.kit('v', 'fence', (1.0, 0, 1.2), .8)
m = new('sto_warehouse'); m.kit('i', 'building-r', (0, 0, -.45), 1.15, recolor={IY: 'yellow'}); m.kit('w', 'cargo-container-a', (-.95, 0, .95), .28, 90); m.kit('w', 'cargo-container-b', (-.1, 0, 1.0), .28, 90); m.kit('w', 'cargo-container-c', (-.5, .31, .98), .28, 90); m.kit('v', 'box-large', (.75, 0, 1.0), .9); m.kit('v', 'box', (1.1, 0, .95), .9)
m = new('sto_yard')
for x, z, c, y in ((-.95, -.9, 'a', 0), (-.95, -.45, 'b', 0), (-.95, -.9, 'c', 1), (0, -.9, 'c', 0), (0, -.45, 'a', 0), (0, -.45, 'b', 1), (0, -.9, 'a', 1), (0, -.68, 'c', 2), (-.95, .3, 'c', 0), (0, .3, 'b', 0), (-.95, .3, 'a', 1)): m.kit('w', 'cargo-container-' + c, (x, y * .33, z), .3, 90)
# un portique
for z in (-1.2, 1.2):
    for x in (.75, 1.3): m.box(x, 0, z, .08, 1.5, .08, 'yellow', .01)
m.box(1.02, 1.45, 0, .7, .12, 2.55, 'yellow', .02); m.box(.3, 1.5, -.3, 2.6, .1, .14, 'orange', .02); m.box(-.4, 1.3, -.3, .22, .2, .22, 'dark', .02); m.box(-.4, .98, -.3, .015, .34, .015, 'dark', 0); m.kit('v', 'box-large', (.2, 0, 1.0), 1)

# === services publics =====================================================================================================
def columns(m, x0, x1, n, y, h, z, r=.05, c='ivory'):
    for i in range(n):
        x = x0 + (x1 - x0) * i / (n - 1); m.box(x, y, z, r * 2.7, .04, r * 2.7, c, .008); m.cyl(x, y + .04, z, r, h - .08, c, r * .86, 10, cap=False); m.box(x, y + h - .04, z, r * 2.7, .04, r * 2.7, c, .008)


def pediment(m, x, y, z, w, h, d, c='ivory', fill='cream'):
    m.box(x, y, z, w, .08, d, c, .015); m.extrude([(-w / 2, 0), (w / 2, 0), (0, h)], d * .8, fill, (x, y + .08, z), .02); m.push((x, y + .08, z))
    for s in (1, -1): a = math.degrees(math.atan2(h, w / 2)); L = math.hypot(w / 2, h); m.push((s * w / 4, h / 2 + .02, 0), rz=-s * a); m.box(0, 0, 0, L + .06, .05, d, c, .01); m.pop()
    m.pop()


def steps(m, x, z, w, n=3, c='stone', h=.05, d=.1):
    for i in range(n): m.box(x, 0, z - i * d / 2, w, h * (i + 1), d * (n - i) + .02, c, .008)


def windows(m, xs, y, z, w=.16, h=.24, c='glassd', ry=0, frame='white'):
    for x in xs: m.box(x, y - .02, z, w + .05, h + .05, .02, frame, .004); m.box(x, y, z + .006, w, h, .02, c, 0)


def flag(m, x, y, z, h=.6, c=('blue', 'white', 'red'), limb=2, s=1.0):
    m.cyl(x, y, z, .014, h, 'silver', seg=6); m.sphere(x, y + h, z, .025, 'gold', 6, rings=4); m.pivot(limb, x, y + h - .14 * s, z, 9)
    n = 9; w = .36 * s; hh = .2 * s
    for i in range(n):
        a, b = x + .012 + w * i / n, x + .012 + w * (i + 1) / n; c1 = c[min(len(c) - 1, i * len(c) // n)]; t = y + h - .02
        q = [(a, t - hh, z), (b, t - hh, z), (b, t, z), (a, t, z)]; m.faces([q, q[::-1]], c1, t - hh * 2, t)
    m.limb = 0


def clockface(m, x, y, z, r=.12):
    m.push((x, y, z), rx=90); m.cyl(0, -.01, 0, r * 1.15, .03, 'gold', seg=18, base=True); m.cyl(0, .0, 0, r, .03, 'lamp', seg=18); m.pop()
    m.box(x, y, z + .032, .014, r * .75, .006, 'black', 0); m.push((x, y, z + .032), rz=-110); m.box(0, 0, 0, .014, r * .5, .006, 'black', 0); m.pop()


m = new('civ_townhall')   # 4x4
m.box(0, 0, -.35, 3.0, .12, 2.0, 'stone', .02); m.box(0, .12, -.4, 2.8, .95, 1.6, 'cream', .02); m.box(0, 1.07, -.4, 2.92, .1, 1.72, 'ivory', .02); m.box(0, 1.17, -.4, 2.5, .28, 1.3, 'brick', .02, .82)
m.box(0, .12, .38, 1.3, 1.0, .2, 'ivory', .02); columns(m, -.52, .52, 4, .12, .95, .62, .055); pediment(m, 0, 1.07, .55, 1.4, .34, .42); steps(m, 0, .98, 1.4, 3, d=.12)
windows(m, [-1.2, -.95, .95, 1.2], .28, .405, .15, .3); windows(m, [-1.2, -.95, .95, 1.2], .68, .405, .15, .24); m.box(0, .12, .485, .24, .5, .02, 'darkwood', .01); windows(m, [-.3, .3], .25, .485, .14, .4)
m.push((0, 0, -.3)); m.box(0, 1.3, 0, .62, .75, .62, 'cream', .02); m.box(0, 2.05, 0, .72, .07, .72, 'ivory', .02); clockface(m, 0, 1.72, .315, .17); m.push((0, 0, 0), ry=90); clockface(m, 0, 1.72, .315, .17); m.pop()
m.cyl(0, 2.12, 0, .26, .3, 'ivory', seg=12); m.sphere(0, 2.4, 0, .28, 'copper', 14, 1.0, half=True); m.cyl(0, 2.66, 0, .05, .1, 'gold', seg=8); flag(m, 0, 2.74, 0, .42); m.pop()
for x in (-1.55, 1.55): tree(m, x, 1.5, 1.0, 1); tree(m, x, .8, .8, 3); hedge(m, x * .62, 1.72, .7, .12)
for x in (-.95, .95): flowers(m, x, 1.45, .6, .3, ['red', 'white', 'blue'], 16); lampost(m, x * .62, 1.55)

m = new('civ_school')   # 3x3
m.box(0, 0, -.3, 2.5, .72, 1.1, 'brick', .02); m.box(0, .72, -.3, 2.6, .07, 1.2, 'ivory', .015); m.prism(-.72, .79, -.3, 1.05, .36, 1.1, 'slate', .05, 'brick'); m.prism(.72, .79, -.3, 1.05, .36, 1.1, 'slate', .05, 'brick'); m.box(0, 0, .02, .75, 1.05, .8, 'cream', .02)
m.push((0, 1.05, .02), ry=90); m.prism(0, 0, 0, .8, .34, .75, 'slate', .05, 'cream'); m.pop(); m.box(0, 1.3, .1, .26, .34, .26, 'white', .01); m.pyramid(0, 1.64, .1, .34, .24, .34, 'red'); m.sphere(0, 1.42, .1, .07, 'gold', 8)
windows(m, [-1.05, -.75, -.5, .5, .75, 1.05], .24, .255, .16, .28); m.box(0, 0, .425, .3, .44, .02, 'darkwood', .01); clockface(m, 0, .8, .42, .12); steps(m, 0, .55, .6, 2, d=.1)
flag(m, 1.1, 0, .85, .95); m.box(-.85, .0, .95, .9, .012, .7, 'terra', 0); m.tube([(-1.2, 0, .8), (-1.2, .36, .95), (-1.2, 0, 1.1)], .015, 'blue', 5); m.tube([(-.6, 0, .8), (-.6, .36, .95), (-.6, 0, 1.1)], .015, 'blue', 5); m.tube([(-1.2, .36, .95), (-.6, .36, .95)], .015, 'blue', 5)
for x in (-1.05, -.75): m.box(x, .1, .95, .12, .015, .07, 'red', 0); m.box(x - .05, .1, .95, .006, .26, .006, 'dark', 0); m.box(x + .05, .1, .95, .006, .26, .006, 'dark', 0)
tree(m, .7, 1.2, .8, 3); tree(m, 1.25, 1.25, .8, 0); bush(m, .35, 1.0)

m = new('civ_post'); m.kit('c', 'building-b', (0, 0, -.2), 1.3, recolor={WALL: 'yellow', DARK: 'navy', GREEN: 'blue', AWN: 'blue'}); awning(m, 0, .4, .4, 1.1, 'blue', 'yellow')
m.pivot(1, 0, 0, -.2, 1); m.push((0, 2.15, -.2)); m.box(0, -.18, 0, .56, .36, .07, 'white', .015)
for s in (1, -1): m.faces([[(-.27 * s, .16, .04 * s), (0, -.03, .045 * s), (.27 * s, .16, .04 * s)]], 'red')
m.pop(); m.limb = 0; m.cyl(0, 1.67, -.2, .025, .3, 'slate', seg=6); m.box(.65, 0, .75, .16, .3, .14, 'yellow', .03); m.box(.65, .2, .825, .1, .02, .01, 'dark', 0); tree(m, -.8, .8, .7, 3)

m = new('civ_fire')   # 3x2
m.box(-.25, 0, -.15, 2.1, .8, 1.2, 'red', .02); m.box(-.25, .8, -.15, 2.2, .08, 1.3, 'ivory', .015); m.box(1.1, 0, -.15, .5, 1.75, .6, 'brick', .02); m.box(1.1, 1.75, -.15, .6, .08, .7, 'ivory', .015); m.pyramid(1.1, 1.83, -.15, .56, .3, .66, 'red')
windows(m, [1.1], 1.25, .155, .22, .3); windows(m, [1.1], .3, .155, .22, .3)
for x in (-.92, -.25, .42): m.box(x, 0, .46, .52, .56, .02, 'white', .008); m.box(x, 0, .475, .46, .5, .02, 'silver', 0); m.box(x, .3, .49, .4, .12, .01, 'glassd', 0)
m.box(-.25, .62, .46, .9, .13, .02, 'gold', .01); m.sphere(-.95, .9, -.1, .06, 'neonr', 8); flag(m, -1.35, 0, .8, .9, ('red', 'yellow')); m.kit('v', 'barrel', (1.3, 0, .55), .45); tree(m, 1.3, -.8, .7, 3)

m = new('civ_police')   # 2x2... 3x2
m.box(0, 0, -.2, 2.3, .95, 1.15, 'silver', .02); m.box(0, .95, -.2, 2.42, .1, 1.27, 'navy', .02); m.box(0, .36, .385, 2.32, .1, .03, 'blue', 0); m.box(0, 0, .4, .8, .62, .3, 'navy', .02); m.box(0, .02, .555, .36, .44, .02, 'glass', 0)
windows(m, [-.95, -.62, .62, .95], .56, .385, .2, .24); windows(m, [-.95, -.62, .62, .95], .08, .385, .2, .22); m.extrude(starpts(6, .2, .12), .06, 'gold', (0, .8, .41), .015)
m.box(-.25, 1.05, -.2, .36, .07, .12, 'neonr', .02); m.box(.25, 1.05, -.2, .36, .07, .12, 'neonb', .02); m.cyl(.8, 1.05, -.45, .02, .5, 'slate', seg=6); m.sphere(.8, 1.55, -.45, .03, 'neonr', 6)
for x in (-1.25, 1.25): tree(m, x, .75, .65, 3)
bench(m, -.75, .78); lampost(m, .75, .8)

m = new('civ_library')   # 3x3
m.box(0, 0, -.2, 2.3, .16, 1.9, 'stone', .03); m.box(0, .16, -.35, 2.0, .95, 1.4, 'ivory', .02); columns(m, -.9, .9, 6, .16, .95, .55, .06); m.box(0, .16, .36, 1.9, .95, .03, 'cream', 0); pediment(m, 0, 1.11, .15, 2.15, .42, .95); m.box(0, 1.11, -.55, 2.1, .1, 1.0, 'ivory', .02)
m.box(0, .16, .385, .34, .58, .02, 'darkwood', .01); windows(m, [-.7, -.37, .37, .7], .4, .38, .15, .4); steps(m, 0, .86, 1.7, 3, d=.12)
m.push((0, 1.5, .575), s=.32); s_book(m); m.pop()
for x in (-1.2, 1.2): tree(m, x, 1.15, .9, 1); m.box(x * .72, 0, .98, .2, .3, .2, 'stone', .02); m.sphere(x * .72, .38, .98, .11, 'copper', 8, rings=6)

m = new('civ_clinic')   # 3x3
m.kit('c', 'building-n', (0, 0, -.35), 1.18, recolor={WALL: 'white', DARK: 'teal', GREEN: 'red', AWN: 'red'}); m.pivot(1, 0, 0, -.35, 1); m.box(0, 3.15, -.35, .62, .2, .2, 'neonr', .02); m.box(0, 2.94, -.35, .2, .62, .2, 'neonr', .02); m.limb = 0; m.cyl(0, 2.88, -.35, .03, .1, 'slate', seg=6)
m.box(.3, 0, 1.05, .9, .012, .6, 'white', 0); m.box(.3, .005, 1.05, .5, .012, .14, 'red', 0); m.box(.3, .005, 1.05, .14, .013, .5, 'red', 0); tree(m, -1.2, 1.2, .9, 3); tree(m, 1.25, 1.2, .8, 3); bench(m, -.6, 1.2); flowers(m, -.65, 1.0, .5, .15, ['white', 'red'], 8)

m = new('civ_museum')   # 4x3
m.box(0, 0, -.2, 3.3, .14, 2.0, 'stone', .02); m.box(0, .14, -.3, 3.0, .85, 1.6, 'sand', .02); m.box(0, .99, -.3, 3.12, .1, 1.72, 'ivory', .02); columns(m, -1.35, 1.35, 8, .14, .85, .66, .055); m.box(0, .99, .62, 3.0, .12, .3, 'ivory', .02)
m.cyl(0, 1.09, -.35, .62, .22, 'ivory', seg=20); m.sphere(0, 1.31, -.35, .58, 'gold', 20, .95, half=True); m.cyl(0, 1.84, -.35, .08, .14, 'ivory', seg=8); m.sphere(0, 2.03, -.35, .06, 'gold', 8); m.box(0, .14, .515, .4, .55, .02, 'darkwood', .01); windows(m, [-1.15, -.75, .75, 1.15], .32, .51, .2, .4); steps(m, 0, .95, 1.6, 3, d=.12)
for x, c in ((-.95, 'red'), (.95, 'blue')): m.box(x, .36, .72, .22, .5, .012, c, 0)
for x in (-1.6, 1.6): tree(m, x, 1.15, .9, 1); flowers(m, x * .62, 1.2, .6, .25, ['yellow', 'purple', 'white'], 12)

m = new('civ_theatre')   # 3x3
m.box(0, 0, -.3, 2.3, 1.0, 1.7, 'cream', .03); m.box(0, 1.0, -.3, 2.42, .1, 1.82, 'gold', .02); m.box(0, 1.1, -.55, 1.7, .5, 1.1, 'brick', .03, .92); m.box(0, 1.6, -.55, 1.72, .07, 1.12, 'gold', .015)
for i in range(5):
    x = -.8 + i * .4; m.box(x, .12, .56, .24, .5, .02, 'glassd', 0); m.push((x, .62, .56), rx=90); m.cyl(0, -.01, 0, .12, .02, 'glassd', seg=14); m.pop(); m.torus(x, .62, .565, .135, .02, 'gold', 'z', 12, 5, 0, 180)
columns(m, -1.0, 1.0, 6, .0, 1.0, .66, .045, 'ivory'); m.box(0, .98, .68, 2.25, .1, .2, 'ivory', .02); steps(m, 0, .85, 1.5, 2, 'red')
for s in (-.09, .13): m.push((s, 1.83, .1), s=(.17, .21, .09), rz=-12 if s < 0 else 12); m.sphere(0, 0, 0, 1, 'white' if s < 0 else 'purple', 12); m.pop()
for x in (-1.25, 1.25): lampost(m, x, 1.1, .7, 'gold'); tree(m, x, .55, .65, 3)

m = new('civ_univ')   # 4x4
for x in (-1.15, 1.15): m.box(x, 0, -.2, 1.0, .95, 2.6, 'brick', .02); m.push((x, .95, -.2), ry=90); m.prism(0, 0, 0, 2.6, .42, 1.0, 'slate', .06, 'brick'); m.pop(); windows(m, [x - .25, x + .25], .2, 1.105, .18, .3); windows(m, [x - .25, x + .25], .6, 1.105, .18, .24)
m.box(0, 0, -.85, 1.5, 1.1, 1.1, 'brick', .02); m.box(0, 1.1, -.85, 1.6, .08, 1.2, 'ivory', .02); columns(m, -.55, .55, 4, .1, 1.0, -.12, .055); m.box(0, 0, -.2, 1.4, .1, .5, 'stone', .02); pediment(m, 0, 1.08, -.2, 1.4, .3, .4)
m.box(0, 1.18, -.9, .5, .9, .5, 'cream', .02); clockface(m, 0, 1.78, -.64, .14); m.box(0, 2.08, -.9, .6, .06, .6, 'ivory', .01); m.pyramid(0, 2.14, -.9, .5, .55, .5, 'copper'); m.box(0, .0, .75, .5, .012, 1.6, 'stone', 0)
for z in (.3, .9, 1.5): tree(m, -.42, z, .55, 3); tree(m, .42, z, .55, 3)
for x in (-1.3, 1.3): tree(m, x, 1.6, .9, 0); bench(m, x * .75, 1.55)

m = new('civ_bank')   # 3x3
m.box(0, 0, -.15, 2.2, .14, 2.0, 'stone', .02); m.box(0, .14, -.3, 1.95, 1.25, 1.5, 'stone', .03); columns(m, -.8, .8, 5, .14, 1.2, .62, .075, 'white'); pediment(m, 0, 1.34, .3, 2.15, .4, .9, 'white', 'stone'); m.box(0, 1.39, -.5, 2.05, .1, 1.2, 'white', .02); m.box(0, .14, .455, .42, .7, .03, 'gold', .01); steps(m, 0, .9, 1.7, 3, d=.12)
m.push((0, 1.55, .67), rx=90); m.cyl(0, -.02, 0, .13, .05, 'gold', seg=16); m.pop(); m.pivot(1, 0, 0, -.5, 1); m.push((0, 1.9, -.5), rx=90); m.cyl(0, -.05, 0, .33, .1, 'gold', seg=22, base=True, bevel=.02); m.cyl(0, -.06, 0, .24, .12, 'yellow', seg=22, base=True); m.pop(); m.limb = 0
for x in (-1.2, 1.2): tree(m, x, 1.15, .7, 3); hedge(m, x, .3, .14, 1.2)

m = new('civ_stadium')   # 5x5
R = 24
for lv, (r0, r1, h0, h1, c) in enumerate(((1.45, 1.8, .28, .55, 'blue'), (1.8, 2.2, .6, 1.0, 'red'))):
    V = []
    for i in range(R):
        a, b = 2 * math.pi * i / R, 2 * math.pi * (i + 1) / R; sx, sz = 1.05, .92
        P = lambda r, y, t: (r * sx * math.cos(t), y, r * sz * math.sin(t))
        for s in range(3):
            ra, rb = r0 + (r1 - r0) * s / 3, r0 + (r1 - r0) * (s + 1) / 3; y = h0 + (h1 - h0) * s / 2.99; yy = h0 + (h1 - h0) * (s + 1) / 2.99
            m.faces([[P(ra, y, b), P(rb, y, b), P(rb, y, a), P(ra, y, a)]], c if i % 6 else 'white', 0, 1.2); m.faces([[P(rb, y, b), P(rb, yy, b), P(rb, yy, a), P(rb, y, a)]] if s < 2 else [], 'grey', 0, 1.2)
        m.faces([[P(r0, 0 if lv == 0 else .5, b), P(r0, h0, b), P(r0, h0, a), P(r0, 0 if lv == 0 else .5, a)]], 'silver', 0, .6)
        if lv: m.faces([[P(r1, 0, a), P(r1, 1.12, a), P(r1, 1.12, b), P(r1, 0, b)], [P(r1 - .03, 1.12, a), P(r1 - .03, .95, a), P(r1 - .03, .95, b), P(r1 - .03, 1.12, b)], [P(r1 - .03, 1.12, b), P(r1, 1.12, b), P(r1, 1.12, a), P(r1 - .03, 1.12, a)]], 'ivory' if i % 2 else 'white', 0, 1.2)
        if lv and i % 2 == 0: m.push(((r1 + .03) * sx * math.cos(a), 0, (r1 + .03) * sz * math.sin(a)), ry=-math.degrees(a)); m.box(0, 0, 0, .1, 1.25, .06, 'slate', .01); m.pop()
m.box(0, 0, 0, 2.0, .02, 1.35, 'green', 0)
for i in range(5): m.box(-.8 + i * .4, .004, 0, .2, .02, 1.35, 'leaf', 0)
for a, b, c, d in ((0, 0, .02, 1.3), (-.95, 0, .02, 1.3), (.95, 0, .02, 1.3), (0, .64, 1.9, .02), (0, -.64, 1.9, .02)): m.box(a, .008, b, c, .02, d, 'white', 0)
m.torus(0, .02, 0, .2, .012, 'white', 'y', 18, 4)
for x in (-2.1, 2.1):
    for z in (-2.0, 2.0): m.cyl(x, 0, z, .05, 2.0, 'slate', .035, 6); m.push((x, 2.0, z), ry=math.degrees(math.atan2(-x, -z)), rx=25); m.box(0, 0, 0, .5, .3, .06, 'dark', .01); m.box(0, .03, .03, .44, .24, .02, 'lamp', 0); m.pop()

m = new('civ_observatory')  # 3x3
m.cyl(0, 0, -.15, .95, .55, 'ivory', .9, 20); m.cyl(0, .55, -.15, .98, .08, 'slate', seg=20, base=True); m.cyl(0, .63, -.15, .7, .3, 'ivory', seg=20); m.sphere(0, .93, -.15, .72, 'silver', 20, .95, half=True); m.push((0, 1.2, .05), rx=48); m.box(0, .1, 0, .3, .55, .04, 'night', .01); m.cyl(0, .1, .06, .1, .75, 'navy', .12, 12); m.cyl(0, .82, .06, .14, .07, 'gold', seg=12, base=True); m.pop()
m.box(0, 0, .78, .4, .45, .3, 'slate', .02); m.box(0, .02, .935, .2, .34, .02, 'glass', 0); windows(m, [], 0, 0); tree(m, -1.2, 1.15, .9, 5); tree(m, 1.2, 1.1, .8, 2); tree(m, 1.2, -1.2, 1, 5); m.cyl(-1.15, 0, -.9, .03, .6, 'slate', seg=6); m.push((-1.15, .66, -.9), rx=-35, ry=30); m.lathe(0, 0, [(.02, 0), (.2, .06), (.28, .14)], 'white', 14, False); m.lathe(0, 0, [(.28, .14), (.2, .062), (0, .02)], 'silver', 14, False); m.pop()

m = new('civ_wind')   # 3x3
for x, z, s, l in ((-.85, -.7, 1.2, 1), (.8, -.3, 1.35, 2), (-.3, .85, 1.1, 3)):
    m.kit('i', 'windmill', (x, 0, z), s, 0, only=['windmill']); m.pivot(l, x, 1.955 * s, z + .1, 2); m.kit('i', 'windmill', (x, 0, z), s, 0, only=['blades']); m.limb = 0
m.kit('i', 'detail-tank', (.9, 0, 1.0), .7); bush(m, -1.1, .3); bush(m, 1.2, .5)
m = new('civ_solar')
for z in (-.95, -.1, .75): m.kit('i', 'solar-panel-landscape-group', (0, 0, z), 1.55)
m.box(1.25, 0, 1.2, .3, .3, .3, 'slate', .02); m.box(1.25, .1, 1.36, .12, .12, .01, 'neony', 0)

# === merveilles ===========================================================================================================
m = new('won_wheel')   # 4x3 grande roue
cy = 2.05; Rr = 1.75
for z in (-.32, .32):
    for x in (-.85, .85): m.tube([(x, 0, z * 1.6), (0, cy, z)], .055, 'white', 8)
    m.box(-.85, 0, z * 1.6, .3, .1, .3, 'slate', .02); m.box(.85, 0, z * 1.6, .3, .1, .3, 'slate', .02)
m.push((0, cy, 0), rx=90); m.cyl(0, -.42, 0, .13, .84, 'gold', seg=14, base=True); m.pop(); m.pivot(1, 0, cy, 0, 6)
for z in (-.2, .2):
    m.torus(0, cy, z, Rr, .035, 'purple', 'z', 40, 6); m.torus(0, cy, z, Rr * .72, .02, 'pink', 'z', 32, 5)
    for i in range(10): a = 2 * math.pi * i / 10; m.tube([(0, cy, z), (Rr * math.cos(a), cy + Rr * math.sin(a), z)], .016, 'white', 4)
    for i in range(20): a = 2 * math.pi * (i + .5) / 20; m.sphere(Rr * math.cos(a), cy + Rr * math.sin(a), z * 1.22, .034, 'neony' if i % 2 else 'neonp', 6, rings=3)
gc = ['red', 'yellow', 'blue', 'green', 'orange', 'purple', 'cyan', 'pink', 'lime', 'coral']
for i in range(10):
    a = 2 * math.pi * i / 10; x, y = Rr * math.cos(a), cy + Rr * math.sin(a); m.pivot(2 + i, x, y, 0, 7); m.cyl(x, y - .32, 0, .15, .1, gc[i], .16, 10, base=True, bevel=.02); m.box(x - .12, y - .24, 0, .015, .2, .015, 'white', 0); m.box(x + .12, y - .24, 0, .015, .2, .015, 'white', 0); m.lathe(x, 0, [(.18, y - .06), (0, y + .05)], gc[i], 10, False); m.push((x, y, 0), rx=90); m.cyl(0, -.2, 0, .014, .4, 'slate', seg=5); m.pop()
m.limb = 0; m.box(0, 0, 0, 1.0, .14, 1.0, 'wood', .02); m.kit('co', 'stall-food', (-1.45, 0, .95), .55); m.kit('co', 'stall-drinks', (1.45, 0, .95), .55); tree(m, 1.6, -1.1, .9, 3); tree(m, -1.6, -1.1, .9, 3); bench(m, -.6, 1.25); bench(m, .6, 1.25)

m = new('won_light')   # 3x3 phare
m.kit('v', 'rock-flat', (0, 0, 0), 1.35); m.kit('v', 'rock-b', (-.95, 0, .5), 1); m.kit('v', 'rock-a', (.9, 0, .7), 1); m.kit('v', 'rock-c', (.85, 0, -.8), 1.1)
for i in range(6): r0, r1 = .5 - i * .035, .5 - (i + 1) * .035; m.cyl(0, .18 + i * .42, 0, r0, .42, 'red' if i % 2 else 'white', r1, 20, cap=False)
m.cyl(0, 2.7, 0, .42, .08, 'slate', seg=20, base=True); m.torus(0, 2.9, 0, .39, .012, 'white', 'y', 20, 4)
for i in range(10): a = 2 * math.pi * i / 10; m.cyl(.39 * math.cos(a), 2.78, .39 * math.sin(a), .01, .13, 'white', seg=4)
m.cyl(0, 2.78, 0, .22, .34, 'glass', seg=12, cap=False); m.sphere(0, 2.95, 0, .12, 'lamp', 10); m.cyl(0, 3.12, 0, .3, .05, 'red', seg=14, base=True); m.sphere(0, 3.17, 0, .26, 'red', 14, .75, half=True); m.sphere(0, 3.4, 0, .04, 'gold', 6)
m.box(0, .18, .5, .24, .36, .06, 'darkwood', .01); m.box(-.75, .15, -.3, .7, .4, .6, 'white', .02); m.prism(-.75, .55, -.3, .7, .28, .6, 'red', .05, 'white'); windows(m, [-.75], .27, .005, .16, .16); m.kit('w', 'buoy', (.7, .1, .15), .16)

m = new('won_opera')   # 4x4
m.box(0, 0, 0, 3.4, .22, 3.0, 'stone', .04); m.box(0, .22, 0, 3.0, .14, 2.5, 'terra', .03)
def shell(x, z, s, ry, c='white'):
    m.push((x, .36, z), ry=ry, s=s); n = 8
    for sg in (1, -1):
        q = lambda u, v: (sg * .62 * math.sin(u * 1.45) * (1 - v * .9), 1.25 * math.cos(u * 1.45) * (1 - v * .55), -.9 * v + .55 * (1 - v) * math.cos(u * 1.45) * .8)
        V = [[q(i / n, j / 6) for i in range(n + 1)] for j in range(7)]
        for j in range(6):
            for i in range(n): f = [V[j][i], V[j][i + 1], V[j + 1][i + 1], V[j + 1][i]]; f = f if sg < 0 else f[::-1]; m.faces([f, f[::-1]], c, 0, 1.3)
    m.faces([[(-.5, 0, .1), (.5, 0, .1), (.35, .75, .3), (0, 1.0, .38), (-.35, .75, .3)]], 'glass', 0, 1.0); m.pop()
for i, (z, s) in enumerate(((.75, .85), (.05, 1.15), (-.6, 1.4))): shell(-.62, z, s, 8); shell(.72, z - .1, s * .8, -8)
shell(-.6, -1.25, .7, 188); steps(m, 0, 1.75, 2.4, 4, h=.055, d=.12)
for x in (-1.75, 1.75): lampost(m, x, 1.7, .7); tree(m, x, 1.2, .8, 3)

m = new('won_tower')   # 3x3 tour metallique
def leg(sx, sz):
    P = lambda t: (sx * (.95 * (1 - t) ** 2.1 + .055), 4.6 * t, sz * (.95 * (1 - t) ** 2.1 + .055)); n = 12
    m.tube([P(i / n) for i in range(n + 1)], .055, 'copper', 6)
    return P
Ps = [leg(a, b) for a, b in ((1, 1), (1, -1), (-1, -1), (-1, 1))]
for k in range(4):
    A, B = Ps[k], Ps[(k + 1) % 4]
    for i in range(1, 11): t, u = i / 12, (i + 1) / 12; m.tube([A(t), B(u)], .018, 'copper', 4); m.tube([B(t), A(u)], .018, 'copper', 4)
    m.tube([(A(.0)[0] * .92, .06, A(0)[2] * .92)] + [tuple(np.array(A(0)) * [1, 0, 1] * (1 - s) + np.array(B(0)) * [1, 0, 1] * s + np.array([0, .62 * math.sin(math.pi * s) + .05, 0])) for s in np.linspace(.05, .95, 9)], .03, 'copper', 5)
for y, w in ((.82, 1.42), (1.9, .74)): m.box(0, y, 0, w, .12, w, 'copper', .02); m.box(0, y + .12, 0, w * .92, .1, w * .92, 'glass', .01); m.box(0, y + .22, 0, w, .04, w, 'teal', .01)
m.box(0, 4.5, 0, .24, .16, .24, 'copper', .02); m.cyl(0, 4.66, 0, .03, .5, 'silver', .012, 6); m.sphere(0, 5.18, 0, .05, 'neonr', 8)
for a, b in ((1, 1), (1, -1), (-1, -1), (-1, 1)): m.box(a * 1.0, 0, b * 1.0, .32, .1, .32, 'stone', .02); tree(m, a * 1.3, b * .45, .6, 3)
for i in range(4): m.sphere(0, 1.2 + i * .9, 0, .05, 'neony', 6)

m = new('won_coaster')   # 5x4 montagnes russes
pts = []
N = 64
for i in range(N):
    t = 2 * math.pi * i / N; x, z = 2.05 * math.cos(t), 1.5 * math.sin(t); y = .35 + 1.0 * (.5 + .5 * math.sin(3 * t + .6)) ** 1.2 + .55 * (.5 + .5 * math.cos(t - 2.3)); pts.append((x * (1 - .18 * math.cos(2 * t)), y, z * (1 + .1 * math.cos(3 * t))))
def off(d, up=0):
    o = []
    for i in range(N): a, b = np.array(pts[(i + 1) % N]), np.array(pts[i - 1]); f = a - b; r = np.cross(f, [0, 1, 0]); r /= np.linalg.norm(r); o.append(tuple(np.array(pts[i]) + r * d + [0, up, 0]))
    return o
m.tube(off(.1), .026, 'red', 6, True); m.tube(off(-.1), .026, 'red', 6, True); m.tube(off(0, -.07), .035, 'coral', 6, True)
for i in range(0, N, 2): a, b = off(.1)[i], off(-.1)[i]; m.tube([a, b], .014, 'white', 4)
for i in range(0, N, 4): x, y, z = pts[i]; m.cyl(x, 0, z, .035, y - .1, 'white', seg=6, cap=False); m.box(x, 0, z, .14, .04, .14, 'slate', .01)
for i in (0, 4, 8): a, b = np.array(pts[(i + 6) % N]), np.array(pts[(i + 5) % N]); f = a - b; m.push(tuple(np.array(pts[(i + 5) % N]) + [0, .05, 0]), ry=math.degrees(math.atan2(f[0], f[2])), rx=-math.degrees(math.asin(f[1] / np.linalg.norm(f)))); m.kit('co', 'coaster-train' if i else 'coaster-train-front', (0, 0, 0), .34); m.pop()
m.kit('co', 'park-entrance', (0, 0, 1.75), .55); m.kit('co', 'stall-food', (-.6, 0, -.1), .6); m.kit('co', 'stall-information', (.6, 0, -.1), .6); m.kit('co', 'stall-drinks', (0, 0, -.45), .6); tree(m, -2.2, 1.65, .9, 3); tree(m, 2.2, 1.65, .9, 3); tree(m, 0, .45, .8, 4); tree(m, -2.2, -1.65, .9, 4); tree(m, 2.2, -1.65, .9, 3)

m = new('won_rocket')   # 4x4 centre spatial
m.box(0, 0, 0, 2.2, .1, 2.2, 'grey', .04); m.cyl(0, .1, 0, .75, .06, 'slate', seg=20); m.lathe(0, 0, [(.26, .42), (.36, .7), (.4, 1.6), (.36, 2.5), (.22, 3.1), (0, 3.55)], 'white', 20); m.lathe(0, 0, [(.23, 3.08), (.14, 3.3), (0, 3.6)], 'red', 20)
for y in (.95, 2.35): m.lathe(0, 0, [(.392 if y < 1 else .374, y), (.402 if y < 1 else .368, y + .12)], 'red', 20, False)
m.push((0, 2.05, .375), rx=90); m.cyl(0, -.02, 0, .15, .05, 'silver', seg=16); m.cyl(0, 0, 0, .11, .045, 'glass', seg=16); m.pop(); m.cyl(0, .28, 0, .2, .16, 'dark', .26, 14)
for i in range(4): m.push((0, 0, 0), ry=i * 90 + 45); m.extrude([(.3, .75), (.32, 1.3), (.75, .5), (.75, .16), (.58, .3)], .07, 'red', bevel=.015); m.pop()
for x in (-.95,):
    for z in (-.18, .18): m.box(x, .1, z, .05, 3.0, .05, 'orange', 0); m.box(x - .32, .1, z, .05, 3.0, .05, 'orange', 0)
    for i in range(9): m.box(x - .16, .3 + i * .33, 0, .37, .03, .41, 'orange', 0); m.push((x, .3 + i * .33, 0), rx=42); m.box(0, 0, 0, .02, .46, .02, 'orange', 0); m.pop()
    m.box(x + .3, 2.55, 0, .6, .07, .14, 'orange', .01); m.box(x + .3, 1.5, 0, .5, .07, .14, 'orange', .01)
m.box(1.35, 0, 1.2, .9, .5, .7, 'ivory', .03); m.box(1.35, .5, 1.2, .96, .06, .76, 'blue', .01); windows(m, [1.1, 1.35, 1.6], .2, 1.555, .17, .16); m.push((1.45, .56, 1.1), rx=-30, ry=-40); m.lathe(0, 0, [(.02, 0), (.16, .05), (.22, .12)], 'white', 12, False); m.lathe(0, 0, [(.22, .12), (0, .02)], 'silver', 12, False); m.pop(); m.kit('i', 'detail-tank-large', (-1.35, 0, 1.25), .55); flag(m, .6, 0, 1.6, .8); tree(m, 1.6, -1.6, .9, 2); tree(m, -1.6, -1.6, .9, 5)

# === decorations ==========================================================================================================
m = new('dec_tree'); tree(m, 0, 0, 1.15, 0, 0)
m = new('dec_oak'); tree(m, 0, 0, 1.2, 1, 0); bush(m, .28, .25, .08)
m = new('dec_pine'); tree(m, 0, 0, 1.15, 5, 0)
m = new('dec_autumn'); m.limb = 15; m.kit('v', 'tree-autumn', (0, 0, 0), .8); m.limb = 0
m = new('dec_cherry'); m.cyl(0, 0, 0, .06, .42, 'darkwood', .045, 8, cap=False); m.limb = 15
for x, y, z, r, c in ((0, .72, 0, .27, 'pink'), (.2, .58, .1, .19, 'rose'), (-.19, .6, .06, .19, 'pink'), (.02, .56, -.2, .18, 'rose'), (-.02, .55, .2, .17, 'rose')): m.sphere(x, y, z, r, c, 11, .9, rings=7)
m.limb = 0
m = new('dec_flowers'); m.box(0, 0, 0, .8, .03, .8, 'soil', .02); flowers(m, 0, 0, .66, .66, ['red', 'yellow', 'white', 'pink', 'purple'], 34, .02)
m = new('dec_hedge'); hedge(m, 0, 0, .96, .3, .26); flowers(m, 0, .22, .8, .08, ['white', 'pink'], 8)
m = new('dec_bench'); bench(m, 0, -.1, 0, .62); lampost(m, .4, -.15, .7); bush(m, -.4, -.2, .1)
m = new('dec_lamp'); m.cyl(0, 0, 0, .06, .08, 'dark', .04, 8); m.cyl(0, .08, 0, .02, .75, 'dark', seg=8); m.tube([(-.16, .78, 0), (-.1, .86, 0), (0, .83, 0), (.1, .86, 0), (.16, .78, 0)], .014, 'dark', 6)
for x in (-.16, .16): m.sphere(x, .72, 0, .055, 'lamp', 10); m.cyl(x, .76, 0, .05, .03, 'dark', .01, 8)
m.sphere(0, .9, 0, .055, 'lamp', 10); flowers(m, 0, .0, .4, .4, ['red', 'white'], 10)
m = new('dec_planter'); m.kit('s', 'planter', (0, 0, 0), 1.9)
m = new('dec_topiary')
for x in (-.25, .25): m.box(x, 0, 0, .22, .16, .22, 'terra', .02, 1.1); m.limb = 15; m.sphere(x, .3, 0, .14, 'leaf', 10); m.sphere(x, .5, 0, .1, 'leaf', 10); m.sphere(x, .64, 0, .065, 'leaf', 8); m.limb = 0
m = new('dec_flag'); m.cyl(0, 0, 0, .16, .08, 'stone', .12, 12); flag(m, 0, .08, 0, 1.15, ('blue', 'white', 'red'), 2, 1.5)
m = new('dec_arch')
for x in (-.36, .36): m.box(x, 0, 0, .08, .75, .08, 'white', .01)
m.torus(0, .75, 0, .36, .04, 'white', 'z', 16, 6, 0, 180); m.limb = 15
for i in range(11): a = math.pi * i / 10; m.sphere(.38 * math.cos(a), .75 + .4 * math.sin(a), .02, .085, ['pink', 'leaf', 'red', 'leaf'][i % 4], 7, rings=4)
m.limb = 0
m = new('dec_fountain')   # 2x2
m.cyl(0, 0, 0, .82, .16, 'stone', seg=24, cap=False); m.torus(0, .16, 0, .78, .055, 'ivory', 'y', 28, 8); m.cyl(0, .02, 0, .76, .1, 'water', seg=24); m.lathe(0, 0, [(.16, .05), (.09, .3), (.12, .42), (.38, .5)], 'ivory', 16, False); m.torus(0, .5, 0, .37, .035, 'ivory', 'y', 20, 6); m.cyl(0, .4, 0, .35, .09, 'water', seg=18); m.lathe(0, 0, [(.08, .45), (.05, .7), (.2, .78)], 'ivory', 14, False); m.cyl(0, .7, 0, .18, .07, 'water', seg=14); m.sphere(0, .84, 0, .07, 'ivory', 10)
for i in range(8): a = 2 * math.pi * i / 8; q = [(r * math.cos(a), y, r * math.sin(a)) for r, y in ((.12, .8), (.24, .92), (.36, .86), (.46, .62), (.52, .15))]; m.tube(q, .013, 'white', 4)
m = new('dec_statue')   # 1x1
m.box(0, 0, 0, .62, .1, .62, 'stone', .02); m.box(0, .1, 0, .42, .36, .42, 'ivory', .02); m.box(0, .46, 0, .5, .06, .5, 'stone', .01); m.push((0, .52, 0), s=.95)
m.kit('p', 'character-male-c', (0, 0, 0), 1.0, recolor={(p, r): 'copper' for p in range(8) for r in range(4)}); m.pop()
m = new('dec_kiosk')   # 2x2 kiosque a musique
m.cyl(0, 0, 0, .8, .18, 'stone', seg=8, smooth=False); m.cyl(0, .18, 0, .72, .03, 'wood', seg=8, smooth=False)
for i in range(8): a = 2 * math.pi * i / 8 ; m.cyl(.66 * math.cos(a), .2, .66 * math.sin(a), .03, .72, 'white', seg=6); b = a + math.pi / 4; m.tube([(.66 * math.cos(a), .42, .66 * math.sin(a)), (.66 * math.cos(b), .42, .66 * math.sin(b))], .014, 'white', 4) if i != 1 else None
m.lathe(0, 0, [(.84, .92), (.5, 1.2), (.12, 1.42), (0, 1.62)], 'red', 8, False, False); m.lathe(0, 0, [(0, .91), (.84, .92)], 'ivory', 8, False); m.sphere(0, 1.62, 0, .05, 'gold', 8); steps(m, 0, .82, .4, 3, h=.06, d=.09)
m = new('dec_pond')   # 2x2
m.kit('v', 'rock-sand-a', (-.62, 0, -.55), .7); m.kit('v', 'rock-sand-b', (.62, 0, -.45), .55); m.push(s=(1.15, 1, .95)); m.cyl(0, 0, 0, .74, .05, 'sand', .7, 18); m.cyl(0, .02, 0, .64, .04, 'water', seg=18); m.pop()
for x, z in ((.2, .1), (-.25, .2), (-.05, -.22)): m.cyl(x, .055, z, .09, .012, 'green', seg=9)
m.sphere(.2, .09, .1, .04, 'pink', 7); tree(m, -.75, .5, .6, 3)
m.limb = 15
for i in range(7): m.cyl(.55 + .05 * (i % 3), 0, .5 - i * .05, .008, .3 + .05 * (i % 3), 'olive', seg=4); m.cyl(.55 + .05 * (i % 3), .3 + .05 * (i % 3), .5 - i * .05, .018, .08, 'choco', seg=5)
m.limb = 0
m = new('dec_carousel')   # 2x2
m.cyl(0, 0, 0, .88, .12, 'blue', seg=20); m.torus(0, .12, 0, .86, .03, 'gold', 'y', 24, 6); m.cyl(0, .12, 0, .12, .95, 'gold', seg=12); m.pivot(1, 0, 0, 0, 1)
for i in range(8):
    a = 2 * math.pi * i / 8; c, s = math.cos(a), math.sin(a); m.cyl(.62 * c, .13, .62 * s, .014, .85, 'gold', seg=5); y = .4 + .08 * (i % 2); m.push((.62 * c, y, .62 * s), ry=-math.degrees(a)); k = ['white', 'rose', 'sky', 'ivory'][i % 4]; m.push(s=(.5, .6, 1)); m.sphere(0, 0, 0, .13, k, 8); m.pop(); m.box(0, .02, -.13, .05, .15, .06, k, .015); m.box(0, .13, -.18, .05, .06, .12, k, .015); m.box(0, .05, .03, .1, .04, .1, 'red', .01)
    for p, q in ((-.03, -.07), (.03, -.07), (-.03, .08), (.03, .08)): m.box(p, -.17, q, .025, .13, .025, k, 0)
    m.pop()
for i in range(16): a0, a1 = 2 * math.pi * i / 16, 2 * math.pi * (i + 1) / 16; P = lambda r, y, t: (r * math.cos(t), y, r * math.sin(t)); m.faces([[P(.92, .98, a1), P(.92, .98, a0), P(0, 1.4, a0)]], 'red' if i % 2 else 'ivory', .9, 1.4); m.faces([[P(.92, .98, a0), P(.92, .98, a1), P(0, .97, a1)]], 'ivory'); m.sphere(*P(.92, .97, a0), .026, 'neony', 6, rings=3)
m.limb = 0; m.sphere(0, 1.44, 0, .06, 'gold', 8)
m = new('dec_play')   # 2x2 terrain de jeux
m.box(0, 0, 0, 1.8, .015, 1.8, 'sand', 0); m.box(-.45, 0, -.35, .5, .62, .5, 'yellow', .03); m.pyramid(-.45, .62, -.35, .62, .34, .62, 'red'); m.box(-.45, .3, -.095, .26, .3, .02, 'night', 0); m.push((-.45, .32, .22), rx=-33); m.box(0, 0, 0, .26, .03, .72, 'cyan', .008); m.pop(); m.tube([(.2, 0, -.6), (.3, .6, -.6), (.4, 0, -.6)], .02, 'blue', 6); m.tube([(.2, 0, .05), (.3, .6, .05), (.4, 0, .05)], .02, 'blue', 6); m.tube([(.3, .6, -.6), (.3, .6, .05)], .02, 'blue', 6)
for z in (-.42, -.14): m.box(.3, .18, z, .09, .02, .16, 'red', .004); m.box(.3, .18, z - .07, .008, .42, .008, 'slate', 0); m.box(.3, .18, z + .07, .008, .42, .008, 'slate', 0)
m.cyl(.45, .0, .6, .26, .06, 'green', seg=14, base=True); m.torus(.45, .22, .6, .16, .012, 'yellow', 'y', 14, 5); m.cyl(.45, .06, .6, .012, .18, 'white', seg=5); tree(m, -.78, .75, .6, 3)
for k, n in (('dec_stall1', 'stall-food'), ('dec_stall2', 'stall-drinks')): m = new(k); m.kit('co', n, (0, 0, -.05), .8); m.kit('co', 'trash', (.42, 0, .3), .5)
m = new('dec_mill')   # 2x2 moulin
m.cyl(0, 0, -.1, .5, 1.2, 'ivory', .34, 10, smooth=False); m.cyl(0, 1.2, -.1, .38, .06, 'darkwood', seg=10, base=True); m.lathe(0, -.1, [(.4, 1.26), (.2, 1.52), (0, 1.62)], 'red', 10, False); m.box(0, 0, .37, .22, .38, .06, 'darkwood', .01); windows(m, [0], .7, .32, .13, .16)
m.push((0, 1.22, .34), rx=90); m.cyl(0, -.12, 0, .05, .2, 'darkwood', seg=8); m.pop(); m.pivot(1, 0, 1.22, .42, 2)
for i in range(4): m.push((0, 1.22, .43), rz=i * 90 + 20); m.box(0, .06, 0, .03, .72, .02, 'darkwood', 0); m.box(.075, .16, 0, .15, .6, .012, 'white', 0); [m.box(.075, .2 + j * .13, .004, .15, .012, .014, 'wood', 0) for j in range(5)]; m.pop()
m.limb = 0; flowers(m, -.55, .7, .5, .3, ['red', 'yellow', 'pink'], 12); flowers(m, .55, .7, .5, .3, ['red', 'yellow', 'white'], 12); tree(m, -.75, -.75, .7, 0)
m = new('dec_plaza')   # 1x1 petite place
m.cyl(0, 0, 0, .3, .05, 'stone', seg=16); m.cyl(0, .05, 0, .24, .03, 'soil', seg=16); tree(m, 0, 0, .8, 4); [bench(m, .0, z, 0 if z > 0 else 180, .4) for z in (.38, -.38)]
m = new('dec_obelisk'); m.box(0, 0, 0, .7, .08, .7, 'stone', .02); m.box(0, .08, 0, .46, .2, .46, 'stone', .02); m.box(0, .28, 0, .26, 1.25, .26, 'sand', .01, .7); m.pyramid(0, 1.53, 0, .182, .16, .182, 'gold')
m = new('dec_clock'); m.cyl(0, 0, 0, .14, .12, 'dark', .08, 10); m.cyl(0, .12, 0, .035, .75, 'dark', seg=8); m.sphere(0, .8, 0, .05, 'gold', 8); m.push((0, 1.0, 0), rx=90); m.cyl(0, -.06, 0, .2, .12, 'dark', seg=18, base=True, bevel=.02); m.pop(); clockface(m, 0, 1.0, .055, .14); m.push(ry=180); clockface(m, 0, 1.0, .055, .14); m.pop(); m.sphere(0, 1.24, 0, .035, 'gold', 6); flowers(m, 0, 0, .5, .5, ['yellow', 'red'], 12)
m = new('dec_greenhouse')   # 2x2 jardin botanique
m.box(0, 0, 0, 1.6, .14, 1.1, 'stone', .02); m.box(0, .14, 0, 1.5, .42, 1.0, 'glass', .01); m.prism(0, .56, 0, 1.5, .36, 1.0, 'glass', .02, 'glass')
for x in (-.75, -.375, 0, .375, .75): m.box(x, .14, .505, .03, .44, .02, 'white', 0); m.tube([(x, .56, .52), (x, .93, 0), (x, .56, -.52)], .015, 'white', 4)
m.box(0, .92, 0, 1.56, .03, .05, 'white', 0); m.box(0, .1, .52, .28, .38, .03, 'white', .01); [flowers(m, x, .78, .5, .2, ['pink', 'purple', 'yellow'], 10) for x in (-.55, .55)]; tree(m, .82, -.8, .6, 3); bush(m, -.8, -.75)

# === transports ===========================================================================================================
m = new('station')   # 6x3, devant les voies (z negatif)
m.box(0, 0, -1.12, 6.0, .16, .7, 'stone', .02); m.box(0, .155, -1.44, 6.0, .012, .05, 'yellow', 0); m.box(0, 0, .15, 3.2, .85, 1.35, 'cream', .02); m.box(0, .85, .15, 3.32, .08, 1.47, 'brick', .015); m.prism(-1.02, .93, .15, 1.2, .4, 1.4, 'copper', .06, 'cream'); m.prism(1.02, .93, .15, 1.2, .4, 1.4, 'copper', .06, 'cream')
m.box(0, 0, .28, .95, 1.35, 1.35, 'cream', .02); m.push((0, 1.35, .28), ry=90); m.prism(0, 0, 0, 1.35, .42, .95, 'copper', .07, 'cream'); m.pop(); clockface(m, 0, 1.15, .955, .18); m.box(0, 0, .96, .5, .55, .03, 'white', .01); m.box(0, .02, .975, .42, .48, .02, 'glass', 0); windows(m, [-1.35, -1.0, -.68, .68, 1.0, 1.35], .24, .83, .18, .38)
for x in (-2.7, -1.9, 1.9, 2.7): m.cyl(x, .16, -1.05, .03, .72, 'copper', seg=8)
for x in (-2.3, 2.3): m.box(x, .86, -1.1, 1.3, .05, .85, 'copper', .015); bench(m, x, -.95, 180, .5) if False else m.kit('co', 'bench', (x, .16, -.95), .45, 180); m.box(x, 0, .3, 1.1, .015, 1.2, 'stone', 0); tree(m, x * 1.08, .6, .8, 3); lampost(m, x * .87, 1.1)
m = new('harbor')   # 5x4 : capitainerie, quai (la mer est a +x)
m.box(-1.1, 0, -.7, 1.4, .8, 1.3, 'white', .02); m.box(-1.1, .8, -.7, 1.5, .07, 1.4, 'blue', .015); m.box(-1.45, .87, -.9, .6, .6, .6, 'glass', .02); m.box(-1.45, 1.47, -.9, .74, .06, .74, 'blue', .015); m.cyl(-1.45, 1.53, -.9, .015, .45, 'silver', seg=5); m.sphere(-1.45, 2.0, -.9, .03, 'neonr', 6)
windows(m, [-1.5, -1.1, -.7], .4, -.045, .2, .22); m.box(-1.1, 0, -.045, .26, .36, .02, 'navy', .01); m.push((-.6, 1.0, -.7), s=.5); m.torus(0, .1, .0, .25, .06, 'red', 'x', 16, 8); m.pop()
for x, z, c, y in ((-1.7, .75, 'a', 0), (-1.7, 1.15, 'b', 0), (-1.7, .95, 'c', 1), (-.8, .75, 'c', 0)): m.kit('w', 'cargo-container-' + c, (x, y * .33, z), .3, 90)
m.kit('v', 'box-large', (-.6, 0, 1.4), .9); m.kit('v', 'barrel', (-.25, 0, 1.45), .7); m.kit('v', 'barrel', (-.05, 0, 1.3), .7)
m.push((.45, 0, .3))   # la grue
for a, b in ((-.25, -.25), (.25, -.25), (-.25, .25), (.25, .25)): m.box(a, 0, b, .07, .8, .07, 'yellow', .01)
m.box(0, .8, 0, .7, .1, .7, 'yellow', .02); m.pivot(1, 0, 0, 0, 8); m.limb = 0; m.box(0, .9, 0, .4, .35, .45, 'orange', .03); m.box(.1, .98, .23, .2, .2, .02, 'glass', 0); m.tube([(.1, 1.1, 0), (1.35, 2.1, 0)], .05, 'yellow', 6); m.tube([(-.15, 1.2, 0), (-.05, 1.75, 0), (1.35, 2.1, 0)], .014, 'dark', 4); m.box(1.35, 1.2, 0, .012, .9, .012, 'dark', 0); m.box(1.35, 1.08, 0, .1, .13, .06, 'dark', .02); m.pop()
m = new('pier')   # une case de ponton, le long de x
m.box(0, -.02, 0, 1.0, .05, .8, 'wood', 0); [m.box(-.4 + i * .2, .0, 0, .17, .045, .84, 'wood' if i % 2 else 'terra', .006) for i in range(5)]
for z in (-.36, .36): m.cyl(-.3, -.9, z, .045, 1.05, 'darkwood', seg=8); m.cyl(.3, -.9, z, .045, .9, 'darkwood', seg=8, cap=False)
m = new('rails')   # une case de voie, le long de x
for i in range(4): m.box(-.375 + i * .25, 0, 0, .1, .035, .62, 'darkwood', .008)
for z in (-.2, .2): m.box(0, .035, z, 1.0, .035, .035, 'silver', 0)
m = new('bumper'); m.box(0, 0, 0, .16, .34, .6, 'red', .02); m.box(-.09, .12, 0, .04, .1, .5, 'white', 0)
m = new('streetlamp'); m.cyl(0, 0, 0, .026, .04, 'slate', seg=6); m.cyl(0, .04, 0, .012, .66, 'slate', seg=6, cap=False); m.tube([(0, .69, 0), (0, .75, .03), (0, .76, .14)], .012, 'slate', 5); m.box(0, .735, .17, .05, .022, .1, 'slate', .005); m.box(0, .726, .17, .036, .01, .08, 'lamp', 0)
m = new('streettree'); m.box(0, 0, 0, .15, .01, .15, 'soil', 0); tree(m, 0, 0, .62, 3)
m = new('trafficlight'); m.cyl(0, 0, 0, .012, .4, 'dark', seg=6); m.box(0, .38, 0, .05, .13, .05, 'black', .01)
for i, c in enumerate(('neong', 'neony', 'neonr')): m.sphere(0, .405 + i * .036, .026, .014, c, 6, rings=3)
m = new('hydrant'); m.cyl(0, 0, 0, .025, .08, 'red', seg=8); m.sphere(0, .08, 0, .025, 'red', 8, half=True); m.box(0, .045, 0, .075, .02, .02, 'red', .004)

def vehicle(name, k, n, s, up=0):
    m = new(name); m.kit(k, n, (0, up, 0), s); return m


vehicle('car_a', 'car', 'vehicle-racer-low', .43); vehicle('car_b', 'car', 'vehicle-racer', .43); vehicle('car_c', 'car', 'vehicle-suv', .43); vehicle('car_truck', 'car', 'vehicle-truck', .46); vehicle('car_vintage', 'car', 'vehicle-vintage-racer', .43); vehicle('car_monster', 'car', 'vehicle-monster-truck', .4)


def wheels(m, xs, zs, r=.045):
    for z in zs:
        for x in xs: m.push((x, r, z), rz=90); m.cyl(0, -.02, 0, r, .04, 'black', seg=10, base=True); m.cyl(0, -.023, 0, r * .5, .046, 'silver', seg=8, base=True); m.pop()


m = new('car_bus'); m.box(0, .04, 0, .22, .25, .72, 'red', .03); m.box(0, .15, 0, .226, .08, .64, 'glass', .004); m.box(0, .15, .345, .18, .09, .035, 'glass', .004); m.box(0, .28, 0, .19, .02, .66, 'white', .008); wheels(m, (-.1, .1), (-.22, .22)); [m.box(x, .07, .358, .035, .025, .01, 'lamp', 0) for x in (-.07, .07)]
m = new('car_taxi'); m.box(0, .045, 0, .2, .085, .42, 'yellow', .025); m.box(0, .12, -.02, .17, .075, .23, 'glass', .02, .85); m.box(0, .19, -.02, .14, .015, .18, 'yellow', .005); m.box(0, .2, -.02, .08, .025, .035, 'lamp', .005); wheels(m, (-.09, .09), (-.13, .13), .04); [m.box(x, .075, .208, .035, .022, .008, 'lamp', 0) for x in (-.065, .065)]; m.box(0, .07, 0, .204, .02, .3, 'black', 0)
m = new('car_police'); m.box(0, .045, 0, .2, .085, .42, 'white', .025); m.box(0, .06, 0, .204, .05, .2, 'navy', 0); m.box(0, .12, -.02, .17, .075, .23, 'glass', .02, .85); m.box(0, .19, -.02, .14, .015, .18, 'white', .005); m.box(-.03, .205, -.02, .05, .025, .035, 'neonr', .005); m.box(.03, .205, -.02, .05, .025, .035, 'neonb', .005); wheels(m, (-.09, .09), (-.13, .13), .04)
m = new('car_fire'); m.box(0, .05, 0, .23, .17, .62, 'red', .02); m.box(0, .15, .2, .235, .07, .16, 'glass', .004); m.box(0, .09, 0, .236, .025, .6, 'white', 0); m.push((0, .24, -.06), rx=4); [m.box(x, 0, 0, .02, .02, .55, 'silver', 0) for x in (-.05, .05)]; [m.box(0, .004, -.24 + i * .08, .1, .012, .016, 'silver', 0) for i in range(7)]; m.pop(); m.box(0, .22, .24, .12, .025, .04, 'neonb', .005); wheels(m, (-.1, .1), (-.18, .2), .048)

for n, k in (('loco_a', 'train-locomotive-a'), ('loco_b', 'train-diesel-a'), ('loco_c', 'train-electric-bullet-a'), ('wagon_wood', 'train-carriage-lumber'), ('wagon_coal', 'train-carriage-coal'), ('wagon_red', 'train-carriage-container-red'), ('wagon_blue', 'train-carriage-container-blue'), ('wagon_green', 'train-carriage-container-green'), ('wagon_tank', 'train-carriage-tank'), ('wagon_pass', 'train-locomotive-passenger-a'), ('wagon_bullet', 'train-electric-bullet-b')): vehicle(n, 't', k, .46, .07)
for n, k, s in (('ship_a', 'ship-cargo-a', .36), ('ship_b', 'ship-cargo-b', .36), ('ship_liner', 'ship-ocean-liner-small', .30), ('boat_sail', 'boat-sail-a', .3), ('boat_sail2', 'boat-sail-b', .3), ('boat_fish', 'boat-fishing-small', .26), ('boat_speed', 'boat-speed-a', .26), ('boat_tug', 'boat-tug-a', .26), ('boat_row', 'boat-row-small', .26), ('buoy', 'buoy', .22)): vehicle(n, 'w', k, s, -.04)

# personnages : jambes (membres 1 et 2), bras 3 et 4 baisses le long du corps, tete 5
from glb import GLB
def person(name, src, s=.36):
    m = new(name, ao=.3); g = GLB('%s/%s/Models/GLB format/%s.glb' % (KITS, KIT['p'], src)); j = g.j; nd = j['nodes']
    par = {c: i for i, n in enumerate(nd) for c in n.get('children', [])}
    def wp(i): t = np.array(nd[i].get('translation', [0, 0, 0]), float); return t + (wp(par[i]) if i in par else 0)
    jn = {n.get('name'): wp(i) for i, n in enumerate(nd)}; L = {'leg-left': 1, 'leg-right': 2, 'arm-left': 3, 'arm-right': 4}
    m.push(s=s)
    for i, n in enumerate(nd):
        if 'mesh' not in n: continue
        J = j['skins'][n['skin']]['joints']
        for pr in j['meshes'][n['mesh']]['primitives']:
            a = pr['attributes']; V = g.acc(a['POSITION']).astype(float); N = g.acc(a['NORMAL']).astype(float); UV = g.acc(a['TEXCOORD_0']).astype(float); I = g.acc(pr['indices']).reshape(-1, 3).astype(int)
            w = g.acc(a['WEIGHTS_0']); jt = g.acc(a['JOINTS_0'])[np.arange(len(V)), w.argmax(1)]; nm = np.array([nd[J[k]]['name'] for k in jt]); lb = np.zeros(len(V), int)
            for q, l in L.items():
                s_ = nm == q; lb[s_] = l
                if q.startswith('arm'): c = jn[q]; Rz = rot('z', math.radians(-62 if 'left' in q else 62)); V[s_] = (V[s_] - c) @ Rz.T + c; N[s_] = N[s_] @ Rz.T
            u = np.clip(UV[:, 0] * 16, 0, 15.99).astype(int); m.add(V, N, np.c_[np.full(len(V), LAYER['p']), u, np.clip(UV[:, 1] * 256, 0, 255)], I, lb)
    m.pop()
    for q, l, md in (('leg-left', 1, 3), ('leg-right', 2, 4), ('arm-left', 3, 4), ('arm-right', 4, 3)): m.piv[l] = [*(jn[q] * s), md]
    return m


for i, c in enumerate('abcdef'): person('girl_' + c, 'character-female-' + c)
for i, c in enumerate('abcdefg'): person('man_' + c, 'character-male-' + c)
person('worker', 'character-worker'); person('robot', 'character-robot')

# === nature ===============================================================================================================
for i, (k, n, s) in enumerate((('r', 'tree', 1.25), ('r', 'tree-tall', 1.2), ('r', 'tree-pine', 1.3), ('r', 'tree-pine-tall', 1.25), ('co', 'tree-large', .9), ('v', 'tree', .8))): m = new('wild%d' % (i + 1)); m.limb = 15; m.kit(k, n, (0, 0, 0), s); m.limb = 0
for i, (n, s) in enumerate((('rock-a', 1.0), ('rock-b', .9), ('rock-c', 1.0))): m = new('rock%d' % (i + 1)); m.kit('v', n, (0, 0, 0), s)
for i, n in enumerate(('grass', 'grass-large')): m = new('tuft%d' % (i + 1)); m.limb = 15; m.kit('v', n, (0, 0, 0), .5); m.limb = 0
m = new('daisies'); flowers(m, 0, 0, .6, .6, ['white', 'yellow'], 9)
m = new('bird'); m.push(s=(.6, .5, 1.3)); m.sphere(0, 0, 0, .05, 'white', 7, rings=4); m.pop(); m.pivot(1, .015, 0, 0, 9); m.faces([[(.015, 0, -.03), (.015, 0, .035), (.15, .03, -.01)], [(.15, .03, -.01), (.015, 0, .035), (.015, 0, -.03)]], 'silver'); m.pivot(2, -.015, 0, 0, 9); m.faces([[(-.015, 0, .035), (-.015, 0, -.03), (-.15, .03, -.01)], [(-.15, .03, -.01), (-.015, 0, -.03), (-.015, 0, .035)]], 'silver'); m.limb = 0
m = new('balloon')
for i in range(12):
    a0, a1 = 2 * math.pi * i / 12, 2 * math.pi * (i + 1) / 12; prof = [(.08, 0), (.3, .28), (.46, .62), (.5, .9), (.42, 1.18), (.22, 1.38), (0, 1.44)]; P = lambda p, t: (p[0] * math.cos(t), p[1], p[0] * math.sin(t))
    m.faces([[P(prof[k], a0), P(prof[k + 1], a0), P(prof[k + 1], a1), P(prof[k], a1)] for k in range(6)], ['red', 'yellow', 'white', 'blue'][i % 4], 0, 1.44)
m.box(0, -.34, 0, .2, .15, .2, 'wood', .02); [m.tube([(x, -.2, z), (x * .8, .02, z * .8)], .006, 'dark', 3) for x in (-.09, .09) for z in (-.09, .09)]
m = new('foam'); m.torus(0, 0, 0, .5, .02, 'white', 'y', 16, 4)

# === cultures : jeune pousse, plante, plante mure =========================================================================
m = new('sprout')
for a in (0, 120, 240): m.push(ry=a, rz=-38); m.push((0, .035, 0), s=(.35, 1, .8)); m.sphere(0, 0, 0, .035, 'lime', 6, rings=4); m.pop(); m.pop()
def leaves(m, n=5, r=.05, c='green', tilt=48, y=.0):
    for i in range(n): m.push((0, y, 0), ry=i * 360 / n); m.push((r * 1.1, r * .9, 0), rz=tilt, s=(.32, 1, .75)); m.sphere(0, 0, 0, r, c, 6, rings=4); m.pop(); m.pop()
def crop(n, f0, f1):
    for s, f in (('a', f0), ('b', lambda m: (f0(m), f1(m)))): m = new('crop_%s_%s' % (n, s), ao=.2); m.limb = 15; f(m); m.limb = 0
crop('berry', lambda m: leaves(m, 6, .055), lambda m: [m.sphere(.06 * math.cos(a), .04, .06 * math.sin(a), .026, 'berry', 6, 1.2, rings=4) for a in (.3, 1.9, 3.5, 5.1)])
crop('carrot', lambda m: leaves(m, 6, .06, 'lime', 24), lambda m: m.lathe(0, 0, [(.02, 0), (.04, .035), (.02, .06)], 'carrot', 7))
crop('wheat', lambda m: [m.tube([(x, 0, z), (x * 1.3, .2, z * 1.3)], .006, 'lime', 3) for x, z in ((0, 0), (.03, .02), (-.03, .02), (.0, -.035), (.035, -.02))], lambda m: [(m.push((x * 1.35, .22, z * 1.35), s=(.5, 1.5, .5)), m.sphere(0, 0, 0, .034, 'wheat', 5, rings=4), m.pop()) for x, z in ((0, 0), (.03, .02), (-.03, .02), (.0, -.035), (.035, -.02))])
crop('corn', lambda m: (m.cyl(0, 0, 0, .012, .32, 'green', seg=5), [(m.push((0, .06 + i * .07, 0), ry=i * 137), m.push((.055, .03, 0), rz=-50, s=(.25, 1, .5)), m.sphere(0, 0, 0, .06, 'green', 6, rings=4), m.pop(), m.pop()) for i in range(4)]), lambda m: (m.push((.035, .2, .01), rz=-16, s=(.6, 1.5, .6)), m.sphere(0, 0, 0, .042, 'corn', 7, rings=5), m.pop(), m.push((-.035, .16, -.01), rz=16, s=(.6, 1.4, .6)), m.sphere(0, 0, 0, .038, 'corn', 7, rings=5), m.pop()))
crop('sun', lambda m: (m.cyl(0, 0, 0, .012, .34, 'green', seg=5), leaves(m, 3, .05, 'green', 60, .1)), lambda m: (m.push((0, .36, .01), rx=55), m.cyl(0, 0, 0, .085, .016, 'yellow', seg=10, smooth=False, base=True), m.cyl(0, .012, 0, .045, .015, 'choco', seg=9), m.pop()))
crop('pumpkin', lambda m: leaves(m, 5, .06, 'green', 66), lambda m: ([(m.push((.045 * math.cos(a), .065, .045 * math.sin(a)), s=(.75, 1, .75)), m.sphere(0, 0, 0, .065, 'pumpkin', 8, rings=5), m.pop()) for a in [i * 1.0472 for i in range(6)]], m.cyl(0, .12, 0, .012, .04, 'olive', seg=5)))
crop('tomato', lambda m: (m.cyl(0, 0, 0, .008, .26, 'wood', seg=4), leaves(m, 5, .055, 'green', 50, .03), leaves(m, 4, .045, 'leaf', 45, .13)), lambda m: [m.sphere(.05 * math.cos(a), y, .05 * math.sin(a), .03, 'red', 7, rings=4) for a, y in ((.4, .1), (2.4, .14), (4.2, .08), (5.5, .19))])
crop('grape', lambda m: (m.cyl(0, 0, 0, .012, .3, 'darkwood', seg=5), [m.sphere(x, .26, z, .06, 'leaf', 7, .7, rings=4) for x, z in ((.05, 0), (-.05, .02), (0, -.05))]), lambda m: [m.sphere(x, y, z, .022, 'grape', 5, rings=3) for x, y, z in ((.07, .2, .05), (.05, .2, .07), (.06, .165, .06), (-.06, .2, .05), (-.05, .17, .06), (-.075, .185, .03))])
crop('lavender', lambda m: leaves(m, 6, .05, 'olive', 30), lambda m: [m.tube([(x * .4, 0, z * .4), (x, .2, z)], .014, 'purple', 5) for x, z in ((0, 0), (.05, .02), (-.045, .03), (.02, -.05), (-.03, -.04))])

# === chantier =============================================================================================================
for w, d in ((1, 1), (2, 2), (3, 2), (3, 3), (4, 3), (4, 4), (5, 4), (5, 5)):
    m = new('site_%dx%d' % (w, d)); a, b = w - .3, d - .3; m.box(0, 0, 0, a, .06, b, 'stone', .015)
    if w > 1:
        nx, nz = w, d
        for i in range(nx + 1):
            for j in range(nz + 1): x, z = -a / 2 + .1 + (a - .2) * i / nx, -b / 2 + .1 + (b - .2) * j / nz; m.box(x, .06, z, .05, .75, .05, 'wood', .005) if (i in (0, nx) or j in (0, nz)) else None
        for y in (.42, .78):
            for z in (-b / 2 + .1, b / 2 - .1): m.box(0, y, z, a - .15, .04, .04, 'wood', 0)
            for x in (-a / 2 + .1, a / 2 - .1): m.box(x, y, 0, .04, .04, b - .15, 'wood', 0)
        m.box(-a / 2 + .35, .8, b / 2 - .16, .6, .025, .22, 'terra', 0); m.kit('v', 'resource-planks', (a / 4, .06, b / 6), 1.1); m.kit('v', 'box', (-a / 4, .06, -b / 6), .7); m.kit('car', 'item-cone', (a / 2 - .18, 0, b / 2 + .03), .45); m.kit('car', 'item-cone', (-a / 2 + .18, 0, b / 2 + .03), .45)
    else: m.kit('v', 'box', (0, .05, 0), .6)
m = new('crane')
for a, b in ((-.12, -.12), (.12, -.12), (-.12, .12), (.12, .12)): m.box(a, 0, b, .035, 2.6, .035, 'yellow', 0)
for i in range(10): m.box(0, .2 + i * .25, .12, .26, .02, .02, 'yellow', 0); m.box(.12, .2 + i * .25, 0, .02, .02, .26, 'yellow', 0); m.push((0, .2 + i * .25, .12), rz=45 if i % 2 else -45); m.box(0, .02, 0, .02, .3, .02, 'yellow', 0) if False else None; m.pop()
m.pivot(1, 0, 0, 0, 1); m.box(0, 2.6, 0, .34, .2, .34, 'orange', .03); m.box(.75, 2.72, 0, 1.9, .06, .09, 'yellow', .01); m.box(-.4, 2.72, 0, .6, .06, .09, 'yellow', .01); m.box(-.62, 2.55, 0, .2, .2, .2, 'slate', .02); m.box(1.3, 1.8, 0, .012, .92, .012, 'dark', 0); m.box(1.3, 1.62, 0, .24, .18, .24, 'brick', .01); m.limb = 0

# === icones et objets de collection =======================================================================================
def icon(n, f): m = new('i_' + n, ao=.25, ground=0); f(m); return m
def coin(m, c='gold', c2='yellow'):
    m.push(rx=90); m.cyl(0, -.06, 0, .46, .12, c, seg=28, base=True, bevel=.03); m.pop(); m.torus(0, 0, .06, .36, .025, c, 'z', 28, 6); m.box(0, -.18, .04, .1, .36, .04, c2, .01); m.extrude(starpts(5, .24, .11), .05, c2, (0, 0, .07), .012)
icon('coin', lambda m: coin(m)); icon('gem', lambda m: s_gem(m, 'purple')); icon('star', lambda m: m.extrude(starpts(5, .52, .27), .2, 'yellow', bevel=.06)); icon('energy', lambda m: m.extrude([(.12, .52), (-.32, -.06), (-.04, -.06), (-.14, -.54), (.32, .1), (.05, .1)], .16, 'yellow', bevel=.03))
icon('goods', lambda m: (m.box(0, -.36, 0, .74, .6, .74, 'wood', .03), [m.box(x, -.38, z, .12, .66, .12, 'darkwood', .015) for x in (-.34, .34) for z in (-.34, .34)], [m.sphere(x, .28, z, .13, c, 9) for x, z, c in ((-.2, -.18, 'red'), (.18, -.2, 'lime'), (0, .16, 'carrot'), (-.24, .2, 'yellow'), (.24, .16, 'red'))]))
icon('people', lambda m: ([(m.sphere(x, .2 + y, z, .17, 'skin', 12), m.lathe(x, z, [(.27, -.38 + y), (.25, -.12 + y), (.1, .04 + y)], c, 14)) for x, y, z, c in ((-.2, .06, -.2, 'green'), (.2, .06, -.2, 'purple'), (0, -.06, .12, 'blue'))]))
icon('house', lambda m: (m.box(0, -.4, 0, .7, .45, .6, 'cream', .02), m.prism(0, .05, 0, .7, .4, .6, 'red', .1, 'cream'), m.box(0, -.4, .3, .2, .32, .02, 'darkwood', 0)))
icon('hammer', lambda m: (m.push(rz=-35), m.box(0, -.5, 0, .11, .8, .11, 'wood', .02), m.box(.03, .2, 0, .56, .22, .22, 'slate', .04), m.pop()))
icon('wood', lambda m: [m.push((0, -.3 + i * .16, 0), ry=(i % 2) * 14) and m.box(0, 0, 0, .95, .13, .36, 'wood' if i % 2 else 'terra', .02) and m.pop() for i in range(4)])
icon('brick', lambda m: [m.box(x, y, z, .42, .17, .24, 'brick', .02) for x, y, z in ((-.23, -.32, .13), (.23, -.32, .13), (-.23, -.32, -.14), (.23, -.32, -.14), (0, -.13, .1), (0, -.13, -.16), (-.44, -.13, -.0), (.0, .06, 0))])
icon('glass', lambda m: [(m.push((x, 0, -.18 + .18 * i), rz=0), m.box(0, -.4, 0, .66, .78, .05, 'glass' if i == 2 else 'glassd', .01), m.pop()) for i, x in enumerate((-.12, 0, .12))])
icon('steel', lambda m: [m.push((0, y, z), ry=20) and m.box(0, 0, 0, .95, .045, .24, 'slate', .005) and m.box(0, .045, 0, .95, .13, .06, 'grey', .003) and m.box(0, .175, 0, .95, .045, .24, 'silver', .005) and m.pop() for y, z in ((-.32, .16), (-.32, -.16), (-.1, 0))])
icon('tool', lambda m: (m.push(rz=40), m.kit('v', 'tool-pickaxe-upgraded', (0, -.35, 0), 1.6), m.pop(), m.push(rz=-40), m.kit('v', 'tool-shovel', (0, -.35, .08), 1.6), m.pop()))
icon('permit', lambda m: (m.box(0, -.42, 0, .62, .84, .05, 'ivory', .015), [m.box(0, .22 - i * .12, .027, .44, .035, .01, 'grey', 0) for i in range(4)], m.push((.14, -.24, .03), rx=90), m.cyl(0, -.01, 0, .13, .05, 'red', seg=12, smooth=False), m.pop()))
icon('trophy', lambda m: (m.lathe(0, 0, [(.24, -.46), (.24, -.36), (.07, -.3), (.07, -.12), (.27, .06), (.32, .42)], 'gold', 18), m.torus(-.36, .18, 0, .14, .035, 'gold', 'z', 14, 6), m.torus(.36, .18, 0, .14, .035, 'gold', 'z', 14, 6), m.extrude(starpts(5, .15, .07), .06, 'white', (0, .2, .3), .01)))
icon('chest', lambda m: m.kit('v', 'chest', (0, -.3, 0), 1.7)); icon('gift', s_gift); icon('heart', lambda m: m.extrude([(0, -.44), (.42, .02), (.46, .24), (.32, .42), (.12, .4), (0, .26), (-.12, .4), (-.32, .42), (-.46, .24), (-.42, .02)], .22, 'berry', bevel=.06))
icon('gear', lambda m: (m.extrude([p for i in range(8) for p in [(r * math.cos(a), r * math.sin(a)) for r, a in ((.34, i * .7854 - .22), (.48, i * .7854 - .13), (.48, i * .7854 + .13), (.34, i * .7854 + .22))]], .16, 'slate', bevel=.03), m.push(rx=90), m.cyl(0, -.09, 0, .15, .18, 'silver', seg=14, base=True), m.pop()))
icon('clock', lambda m: (m.push(rx=90), m.cyl(0, -.08, 0, .45, .16, 'blue', seg=24, base=True, bevel=.03), m.cyl(0, 0, 0, .36, .1, 'white', seg=24), m.pop(), m.box(0, 0, .11, .05, .27, .02, 'dark', 0), m.push((0, 0, .11), rz=-110), m.box(0, 0, 0, .05, .2, .02, 'red', 0), m.pop()))
icon('lock', lambda m: (m.box(0, -.42, 0, .62, .5, .3, 'gold', .05), m.torus(0, .1, 0, .2, .06, 'silver', 'z', 16, 8, 0, 180), m.box(-.2, .04, 0, .12, .1, .12, 'silver', 0), m.box(.2, .04, 0, .12, .1, .12, 'silver', 0), m.push((0, -.12, .15), rx=90), m.cyl(0, 0, 0, .07, .02, 'dark', seg=10), m.pop(), m.box(0, -.3, .15, .05, .16, .02, 'dark', 0)))
icon('road', lambda m: (m.box(0, -.1, 0, .95, .1, .95, 'dark', .02), [m.box(0, .0, z, .07, .012, .2, 'white', 0) for z in (-.3, .02, .34)], m.box(-.42, -.08, 0, .14, .13, .97, 'silver', .02), m.box(.42, -.08, 0, .14, .13, .97, 'silver', .02)))
icon('move', lambda m: [(m.push(rz=a), m.extrude([(-.08, .12), (.08, .12), (.08, .3), (.2, .3), (0, .52), (-.2, .3), (-.08, .3)], .14, 'cyan', bevel=.02), m.pop()) for a in (0, 90, 180, 270)] and m.box(0, -.12, 0, .24, .24, .14, 'cyan', .02))
icon('bulldoze', lambda m: (m.box(-.05, -.3, 0, .62, .24, .44, 'yellow', .04), m.box(-.15, -.06, 0, .32, .3, .36, 'glass', .03), m.box(-.15, .24, 0, .38, .06, .42, 'yellow', .02), m.extrude([(.36, -.42), (.5, -.44), (.44, -.05), (.36, -.05)], .56, 'orange', bevel=.02), [(m.push((x, -.3, z), rx=90), m.cyl(0, -.06, 0, .14, .12, 'black', seg=12, base=True), m.pop()) for x in (-.26, .16) for z in (-.24, .24)]))
icon('rotate', lambda m: (m.torus(0, 0, 0, .32, .075, 'lime', 'z', 24, 8, 30, 320), m.push((.3, .17, 0), rz=-20), m.extrude([(-.2, -.02), (.2, -.02), (0, .3)], .15, 'lime', bevel=.02), m.pop()))
icon('train', lambda m: m.kit('t', 'train-locomotive-a', (0, -.5, 0), .6, 35)); icon('ship', lambda m: m.kit('w', 'boat-tug-b', (0, -.4, 0), .32, 35)); icon('farm', lambda m: (s_carrot(m)))
icon('quest', lambda m: (m.box(0, -.12, 0, .2, .56, .2, 'yellow', .05, 1.2), m.sphere(0, -.34, 0, .12, 'yellow', 12))); icon('check', lambda m: m.extrude([(-.46, .02), (-.3, .18), (-.1, -.04), (.32, .42), (.48, .26), (-.1, -.38)], .16, 'neong', bevel=.03)); icon('cross', lambda m: (m.push(rz=45), m.box(0, -.48, 0, .2, .96, .18, 'red', .04), m.box(0, -.1, 0, .96, .2, .18, 'red', .04), m.pop()))
icon('album', lambda m: (m.box(0, -.42, 0, .66, .84, .16, 'purple', .03), m.box(.04, -.38, 0, .66, .76, .12, 'ivory', .01), m.extrude(starpts(5, .2, .09), .04, 'gold', (0, .02, .085), .01))); icon('chart', lambda m: [m.box(-.33 + i * .22, -.42, 0, .17, h, .2, c, .02) for i, (h, c) in enumerate(((.3, 'red'), (.5, 'yellow'), (.66, 'green'), (.86, 'blue')))])
icon('sound', lambda m: (m.extrude([(-.42, -.14), (-.22, -.14), (.06, -.38), (.06, .38), (-.22, .14), (-.42, .14)], .2, 'white', bevel=.03), m.torus(.08, 0, 0, .2, .035, 'white', 'z', 10, 6, -55, 55), m.torus(.08, 0, 0, .36, .035, 'white', 'z', 12, 6, -55, 55))); icon('smile', lambda m: (m.push(s=(1, 1, .5)), m.sphere(0, 0, 0, .46, 'yellow', 20), m.pop(), [m.sphere(x, .1, .21, .055, 'dark', 8) for x in (-.15, .15)], m.torus(0, .02, .2, .22, .03, 'dark', 'z', 12, 5, 200, 340)))
icon('shop', lambda m: (m.box(0, -.42, -.05, .8, .5, .5, 'cream', .02), awning(m, 0, .3, .1, .96, 'red', 'white', .34, .2, 6), m.box(0, .08, -.05, .9, .24, .5, 'cream', .02), m.box(.16, -.42, .2, .22, .36, .02, 'darkwood', 0), m.box(-.18, -.26, .2, .3, .22, .02, 'glass', 0)))
icon('factory', lambda m: (m.box(0, -.42, 0, .9, .4, .6, 'slate', .02), [m.extrude([(x, 0), (x + .3, 0), (x, .22)], .6, 'coral', (0, -.02, 0), .01) for x in (-.45, -.15, .15)], m.cyl(.3, -.02, -.1, .08, .5, 'brick', .065, 10), m.box(0, -.3, .3, .7, .12, .02, 'lamp', 0)))
icon('civic', lambda m: (m.box(0, -.44, 0, .95, .1, .6, 'stone', .02), columns(m, -.36, .36, 4, -.34, .46, .15, .055), m.box(0, -.34, -.1, .8, .46, .3, 'cream', .01), pediment(m, 0, .12, 0, .98, .28, .55)))
icon('wonder', lambda m: (m.torus(0, .04, 0, .38, .045, 'purple', 'z', 24, 6), [m.push((0, .04, 0), rz=i * 45) and m.box(0, -.38, 0, .03, .76, .03, 'white', 0) and m.pop() for i in range(4)], [m.sphere(.38 * math.cos(i * .7854), .04 + .38 * math.sin(i * .7854), .04, .075, gc[i], 8) for i in range(8)], m.tube([(-.26, -.5, 0), (0, .04, .06), (.26, -.5, 0)], .035, 'slate', 6)))
icon('decor', lambda m: (tree(m, -.1, 0, 1.05, 4, 0) if False else m.kit('co', 'tree-large', (0, -.48, 0), 1.05))); icon('storage', lambda m: (m.box(0, -.42, 0, .8, .46, .6, 'red', .02), m.prism(0, .04, 0, .8, .36, .6, 'dark', .08, 'red'), m.box(0, -.42, .3, .34, .34, .02, 'white', 0)))
icon('land', lambda m: (m.box(0, -.3, 0, .9, .14, .9, 'soil', .02), m.box(0, -.17, 0, .92, .07, .92, 'lime', .02), m.box(0, -.1, 0, .05, .5, .05, 'wood', 0), m.box(.0, .2, .03, .5, .26, .05, 'red', .01), m.box(0, .3, .06, .36, .05, .01, 'white', 0)))
icon('orders', lambda m: (m.box(0, -.44, 0, .7, .86, .06, 'wood', .02), m.box(0, -.38, .035, .58, .7, .02, 'white', 0), m.box(0, .34, .05, .26, .1, .06, 'silver', .02), [m.box(.06, .16 - i * .17, .05, .32, .04, .01, 'grey', 0) for i in range(3)], [m.box(-.2, .14 - i * .17, .05, .08, .08, .012, 'green', 0) for i in range(3)]))
icon('hand', lambda m: m.extrude([(-.26, .5), (-.24, -.3), (-.08, -.14), (.06, -.46), (.22, -.38), (.08, -.08), (.32, -.06)], .16, 'white', bevel=.03))
icon('battery', lambda m: (m.cyl(0, -.42, 0, .26, .72, 'green', seg=18, base=True, bevel=.03), m.cyl(0, .3, 0, .27, .06, 'dark', seg=18), m.cyl(0, .36, 0, .1, .08, 'silver', seg=12), m.extrude([(.06, .26), (-.16, -.03), (-.02, -.03), (-.07, -.27), (.16, .05), (.025, .05)], .06, 'yellow', (0, -.06, .26), .01)))
for n, f in SIGNS.items(): icon('s_' + n, f)
for n, k, mdl in [('axe', 'v', 'tool-axe'), ('mallet', 'v', 'tool-hammer'), ('hoe', 'v', 'tool-hoe'), ('pick', 'v', 'tool-pickaxe'), ('shovel', 'v', 'tool-shovel'), ('tent', 'v', 'tent-canvas'), ('fire', 'v', 'campfire-pit'), ('bed', 'v', 'bedroll-packed'), ('bottle', 'v', 'bottle-large'), ('bucket', 'v', 'bucket'),
                  ('buoy', 'w', 'buoy-flag'), ('sail', 'w', 'boat-sail-a'), ('row', 'w', 'boat-row-large'), ('fan', 'w', 'boat-fan'), ('pearl', 'v', 'fish'), ('steam', 't', 'train-locomotive-c'), ('bullet', 't', 'train-electric-bullet-a'), ('tram', 't', 'train-tram-classic'), ('diesel', 't', 'train-diesel-a'), ('subway', 't', 'train-electric-subway-a'),
                  ('drag', 'car', 'vehicle-drag-racer'), ('monster', 'car', 'vehicle-monster-truck'), ('vintage', 'car', 'vehicle-vintage-racer'), ('racer', 'car', 'vehicle-racer'), ('speedster', 'car', 'vehicle-speedster'), ('flume', 'co', 'train-log-flume'), ('mono', 'co', 'train-monorail'), ('coaster', 'co', 'coaster-train-front'), ('swing', 'co', 'coaster-train-hanging'), ('cart', 'co', 'coaster-train-wooden'),
                  ('sword', 'p', 'weapon-sword'), ('shield', 'p', 'shield-round'), ('bow', 'p', 'weapon-bow'), ('spear', 'p', 'weapon-spear'), ('kite', 'p', 'shield-rectangle'), ('bronze', 'car', 'item-coin-bronze'), ('silver', 'car', 'item-coin-silver'), ('goldc', 'car', 'item-coin-gold'), ('banana', 'car', 'item-banana'), ('mystery', 'car', 'item-box')]: icon('c_' + n, lambda m: m.kit(k, mdl, (0, 0, 0), 1))
