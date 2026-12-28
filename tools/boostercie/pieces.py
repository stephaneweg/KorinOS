"""pieces.py -- les modeles de Booster & Cie : ceux de Korin Arcade qui servent encore, les creatures (beasts.py), et ici le
magasin, la salle de jeu, l'atelier, l'imprimerie, les cartes. Une case du jeu fait 1 ; les pieces sont dessinees a .77 pour
une case (S = 1.3), comme celles de l'arcade. Les couleurs skA, skB et skM changent avec le theme (une variante par theme).
"""
import math, random
import models as base
from models import *
from models import new, star, disc, quad, text, person, icon, S, ALL, lights, chair_, neon, coin_, GL, wheels, counter, desk_top

KEEP = set('''vending icecart table2 bin bench_s plant_a plant_c lamp rug_a rug_b armchair sofa clockw bookshelf balloons aquarium fountain trophies coffee gacha n_star n_open
 wdoor front fronth post posth mat forsale cone tree_a tree_b bush streetlamp bus palm pine trash0 trash1 trash2 f_soda f_donut f_icecream f_cup
 worker host coder i_coin i_happy i_soso i_sad i_star i_star0 i_wrench i_bulb i_broom i_heart i_cross i_check i_lock i_hand i_box i_food i_event i_mega i_bolt i_medal i_clock i_people i_build i_move i_sell
 i_stats i_menu i_help i_door i_photo i_up i_card i_crown i_rotate i_crossw i_trophy'''.split())
OLD = [m for m in ALL if m.name in KEEP or m.name[:4] in ('girl', 'man_') or m.name[:2] == 'L_' or (m.name[:3] in ('car', 'bld') and m.name[3:].isdigit())]
del ALL[:]
import beasts
B = {m.name: m for m in ALL}
R = random.Random(5)

def b_off(b, V):
    o = 0
    for v in b.V:
        if v is V: return o
        o += len(v)
def flat(m, name, x, y, z, s, ry=0, d=.16):    # une creature ecrasee : un dessin sur une affiche ou une carte
    m.push((x, y, z), ry=ry, s=(s, s, s * d)); stamp1(m, name); m.pop()
def stamp1(m, name):
    b = B[name]; A, t = m.stack[-1]; Ai = np.linalg.inv(A).T
    for V, N, C, I in zip(b.V, b.N, b.C, b.I):
        n = N @ Ai.T; n /= np.maximum(1e-9, np.linalg.norm(n, axis=1))[:, None]; m.V.append(V @ A.T + t); m.N.append(n); m.C.append(C); m.L.append(np.full(len(V), m.limb)); m.I.append(I - b_off(b, V) + m.n); m.n += len(V)
def stamp(m, name, x, y, z, s=1, ry=0): m.push((x, y, z), ry=ry, s=s); stamp1(m, name); m.pop()    # une creature posee dans une autre piece

# === les objets de papier =============================================================================================
def packet(m, x, y, z, w=.13, ry=0, rx=0, gold=0):    # un sachet de cartes, face a +z
    a, b, c = ('skA', 'skB', 'skM') if not gold else ('gold', 'orange', 'neony'); h = w * 1.5
    m.push((x, y, z), ry=ry, rx=rx); big = w > .2; m.box(0, h * .07, 0, w * .97, h * .86, w * (.10 if big else .20), a, .004 if big else 0)
    if big: m.box(0, h * .13, 0, w * .84, h * .74, w * .20, a, w * .07)
    for e in (0, 1):    # les soudures, dentelees sur les grands
        m.box(0, h * .02 if not e else h * .89, 0, w * 1.03, h * .09, w * .035, b, 0)
        if big: [m.extrude([(-w * .052, 0), (w * .052, 0), (0, h * .03)] if e else [(-w * .052, 0), (0, -h * .03), (w * .052, 0)], w * .035, b, (-w * .463 + k * w * .1029, h * (.98 if e else .02), 0), 0) for k in range(10)]
    disc(m, 0, h * .50, w * .102 + (0 if big else .0), w * .34, b, 10 if not big else 20); disc(m, 0, h * .50, w * .108, w * .27, c, 8 if not big else 20)
    if big: m.extrude(star(5, w * .20, w * .09), w * .05, 'neony' if not gold else 'white', (0, h * .5, w * .13), .004)
    m.pop()
def deck(m, x, y, z, s=1, ry=0): m.push((x, y, z), ry=ry, s=s); m.box(0, 0, 0, .10, .13, .06, 'skA', .006); quad(m, 0, .03, .031, .07, .07, 'skM'); m.box(0, .13, 0, .105, .02, .065, 'skB', .004); m.pop()
def kitbox(m, x, y, z, s=1, ry=0): m.push((x, y, z), ry=ry, s=s); m.box(0, 0, 0, .22, .26, .10, 'skA', .008); quad(m, 0, .03, .051, .18, .12, 'skM'); quad(m, 0, .17, .051, .18, .06, 'skB'); m.pop()
def tcard(m, x, y, z, c='purple', ry=0, s=1, up=False, art=None):    # une carte : a plat, ou debout
    m.push((x, y, z), ry=ry, rx=0 if up else -90, s=s); m.box(0, 0, 0, .10, .14, .006, 'white', .002); quad(m, 0, .05, .0045, .082, .075, c); quad(m, 0, .015, .0045, .082, .026, 'cream'); 
    if art: disc(m, 0, .087, .006, .026, art, 8)
    m.pop()
CS = ['red', 'cyan', 'green', 'purple', 'orange', 'blue', 'pink', 'yellow', 'teal']
def layout(m, y, R_, w=.62, d=.40):    # une partie en cours : deux camps, deux pioches
    for s in (-1, 1):
        for i in range(3): tcard(m, s * w * .16 + R_.uniform(-.008, .008), y, (i - 1) * .125 + .06, R_.choice(CS), s * 90 + R_.uniform(-5, 5), .82, art=R_.choice(CS))
        m.box(s * w * .34, y, s * d * .30, .10, .035, .07, 'skA', .003); m.sphere(s * w * .38, y + .015, -s * d * .28, .018, R_.choice(CS), 6)
m = new('pack', 1, ao=.1); packet(m, 0, 0, 0, .30)
GL['&'] = '.#../#.#./.#../#.##/.###'.split('/'); m = new('L_&', 1, ao=0); text(m, '&', 0, 0, 0, .36, 'neony', .05)	# (l'esperluette de l'enseigne)
m = new('goldpack', 1, ao=.1); packet(m, 0, 0, 0, .5, gold=1); [m.extrude(star(4, .07, .02), .03, 'neony', p, .005) for p in ((-.32, .62, .05), (.33, .5, .05), (.28, .1, .06))]
m = new('packi', 1, ao=.1); m.push((0, 0, 0), rx=0, rz=-7); packet(m, 0, .06, 0, .56); m.pop()    # l'icone
m = new('startbox', 1, ao=.1); kitbox(m, 0, 0, 0, 1.6)
m = new('binder', 1, ao=.1); m.box(0, 0, 0, .30, .40, .12, 'teal', .02); m.box(-.14, 0, 0, .05, .41, .13, 'navy', .01); quad(m, .03, .12, .062, .16, .16, 'cream'); m.extrude(star(5, .06, .028), .01, 'gold', (.03, .20, .066), 0)
m = new('card', 1, ao=.1); tcard(m, 0, 0, 0, 'purple', s=2.2, up=True, art='neony')
m = new('plush', 1, ao=.1); stamp(m, 'c02', 0, 0, 0, .42)
m = new('bag', 1, ao=.1); m.box(0, 0, 0, .20, .24, .12, 'cream', .01); quad(m, 0, .05, .062, .12, .12, 'skA'); [m.tube([(-.05, .24, z), (-.04, .31, z), (.04, .31, z), (.05, .24, z)], .008, 'brown', 4) for z in (-.04, .04)]
m = new('fan', 1, ao=0)    # la main d'un joueur
for i in range(5): m.push((0, 0, i * .006), rz=(2 - i) * 15); m.push((0, .10, 0)); m.box(0, 0, 0, .085, .12, .004, 'white', .002); quad(m, 0, .006, .0032, .072, .108, CS[i]); quad(m, 0, .006, -.0032, .072, .108, 'skA'); m.faces([[(.036, .006, -.0036), (-.036, .006, -.0036), (-.036, .114, -.0036), (.036, .114, -.0036)]], 'navy'); m.pop(); m.pop()
m = new('scale', 1, ao=.1); m.box(0, 0, 0, .22, .05, .16, 'silver', .01); m.cyl(0, .05, 0, .09, .015, 'white', seg=14); quad(m, 0, .012, .082, .08, .026, 'neong')
m = new('carton', 1, ao=.3); m.box(0, 0, 0, .38, .27, .36, 'sand', .008); m.box(0, .001, 0, .07, .272, .364, 'wood', 0); quad(m, .11, .06, .1815, .11, .09, 'skA'); quad(m, -.11, .10, .1815, .08, .03, 'brown')
m = new('sheets', 1, ao=.2); [m.push((R.uniform(-.008, .008), i * .05, 0), ry=R.uniform(-3, 3)) or m.box(0, 0, 0, .46, .05, .34, 'white' if i % 2 else 'ivory', 0) or m.pop() for i in range(2)]; [m.box(-.15 + a * .15, .10, -.11 + b * .11, .12, .003, .085, CS[(a * 2 + b) % 9], 0) for a in range(3) for b in range(3)]
m = new('cards_p', 1, ao=.2); [m.box(-.13 + a * .13, 0, -.08 + b * .16, .10, .10 - .02 * ((a + b) % 2), .13, ('white', 'ivory')[(a + b) % 2], .003) or m.box(-.13 + a * .13, .10 - .02 * ((a + b) % 2), -.08 + b * .16, .084, .003, .11, CS[a * 2 + b], 0) for a in range(3) for b in range(2)]
m = new('packs_p', 1, ao=.2); m.box(0, 0, 0, .44, .10, .32, 'sand', .006); [packet(m, -.15 + i * .10, .035, -.08 + k * .08, .085, rx=-12) for i in range(4) for k in range(3)]
m = new('burst', 1, ao=0); [tcard(m, .16 * math.cos(a), .16 * math.sin(a), 0, CS[i], s=1.1, up=True) for i, a in enumerate([k * 1.2566 for k in range(5)])]

# === le magasin =======================================================================================================
def gondola(m, w, h=.62, c='wood', c2='white', n=3, d=.36):    # un rayonnage : dos, joues, tablettes
    m.box(0, 0, -d / 2 + .02, w, h, .04, c2, 0); [m.box(x * (w / 2 - .02), 0, 0, .04, h, d, c, .006) for x in (-1, 1)]; m.box(0, 0, 0, w, .06, d, c, .006); m.box(0, h, -.02, w + .02, .035, d - .04, c, .006)
    for i in range(1, n): m.box(0, .06 + (h - .06) * i / n, 0, w - .06, .025, d - .04, c, 0)
def tiers(name, n, f):    # ce que porte un meuble, en trois tranches : pleines, il est garni
    for k in range(3):
        m = new('%s_%d' % (name, k), ao=.15)
        for i in range(k, n, 3): f(m, i)
m = new('till'); m.box(0, 0, 0, 1.40, .42, .42, 'wood', .02); m.box(0, .42, 0, 1.46, .045, .48, 'white', .012); m.box(0, .08, .215, 1.28, .26, .012, 'cream', 0); m.box(0, .02, .218, 1.38, .03, .012, 'skA', 0); [m.push((x, .13, .223)) or m.box(0, 0, 0, .11, .16, .008, 'white', .004) or quad(m, 0, .055, .0055, .085, .085, c) or quad(m, 0, .02, .0055, .085, .02, 'cream') or m.pop() for x, c in ((-.45, 'red'), (-.27, 'cyan'), (-.09, 'green'), (.09, 'purple'), (.27, 'orange'), (.45, 'pink'))]
m.kit('a', 'cash-register', (.40, .465, -.02), .42, ry=0); [packet(m, -.44 + i * .11, .465, .10, .075, gold=1) for i in range(3)]; m.box(-.36, .465, -.08, .34, .03, .20, 'slate', .01); m.cyl(-.62, .465, -.08, .035, .10, 'gold', .05, 10); m.sphere(-.62, .57, -.08, .02, 'gold', 6)    # et la cloche
m = new('rack_a'); m.box(0, 0, 0, .56, .10, .44, 'skB', .02); [m.push((0, .10 + i * .17, -.02 - i * .055), rx=-16) or m.box(0, 0, 0, .56, .16, .06, 'white', .006) or m.box(0, 0, .06, .56, .05, .025, 'skA', .004) or m.pop() for i in range(3)]; m.box(0, .10, -.18, .56, .58, .05, 'skA', .01); m.box(0, .68, -.18, .60, .22, .05, 'skB', .03); m.extrude(star(5, .08, .037), .02, 'neony', (0, .79, -.145), .004)
tiers('rack_a', 12, lambda m, i: packet(m, -.20 + (i % 4) * .133, .15 + (i // 4) * .17, .03 - (i // 4) * .055, .105, rx=-16))
m = new('rack_b'); gondola(m, 1.36, .74, 'skB'); m.box(0, .775, -.05, 1.40, .20, .06, 'skA', .03); [m.extrude(star(5, .065, .03), .02, 'neony', (x, .875, -.01), .004) for x in (-.5, 0, .5)]
tiers('rack_b', 27, lambda m, i: packet(m, -.57 + (i % 9) * .1425, .068 + (i // 9) * .235, .09, .108))
m = new('rack_s'); gondola(m, 1.36, .74, 'slate'); m.box(0, .775, -.05, 1.40, .18, .06, 'skA', .03); m.push((0, .81, -.01)); m.box(0, 0, 0, .10, .08, .03, 'gold', .01); m.torus(0, .08, 0, .032, .01, 'silver', 'z', 12, 5, 0, 180); m.pop(); [m.box(x, .06, .172, .025, .68, .014, 'silver', 0) for x in (-.655, -.012, .012, .655)]; [m.box(0, y, .172, 1.32, .025, .014, 'silver', 0) for y in (.06, .39, .72)]; [m.box(x, .36, .185, .02, .12, .02, 'gold', .004) for x in (-.05, .05)]
tiers('rack_s', 27, lambda m, i: packet(m, -.57 + (i % 9) * .1425, .068 + (i // 9) * .235, .06, .105))
m = new('rack_c'); gondola(m, 2.16, 1.06, 'skB', n=4); m.box(0, 1.09, -.06, 2.24, .26, .08, 'skA', .04); text(m, 'BOOSTERS', 0, 1.15, -.01, .14, 'neony', .02); [m.box(x, .06, 0, .03, 1.0, .33, 'skB', 0) for x in (-.36, .36)]
tiers('rack_c', 60, lambda m, i: packet(m, -.985 + (i % 15) * .1407, .068 + (i // 15) * .255, .09, .110))
m = new('shelf_start'); gondola(m, .62, .72, 'wood', 'mint'); m.box(0, .75, -.05, .66, .17, .05, 'green', .03); quad(m, 0, .80, -.022, .46, .05, 'white')
tiers('shelf_start', 9, lambda m, i: kitbox(m, -.18 + (i % 3) * .18, .065 + (i // 3) * .228, .04, .70))
m = new('start_b'); m.box(0, 0, 0, 1.30, .10, .52, 'green', .03); m.box(0, .10, -.06, 1.22, .22, .34, 'wood', .02); m.box(0, .32, -.10, 1.10, .20, .20, 'mint', .02); m.cyl(-.46, .52, -.10, .012, .36, 'silver', seg=6); m.box(-.46, .74, -.10, .34, .20, .03, 'white', .02); text(m, 'START', -.46, .80, -.08, .07, 'green', .01)
tiers('start_b', 15, lambda m, i: kitbox(m, -.52 + (i % 7) * .172, .10, .19, .62) if i < 7 else kitbox(m, -.48 + (i - 7) * .16, .32, .06, .62) if i < 13 else kitbox(m, .14 + (i - 13) * .22, .52, -.10, .75))
ACC = [lambda m: m.box(0, 0, 0, .07, .15, .11, R.choice(['red', 'blue', 'purple', 'teal', 'orange']), .01), lambda m: deck(m, 0, 0, 0, 1), lambda m: (m.push((0, .035, 0), rz=90), m.cyl(0, -.06, 0, .035, .13, R.choice(['navy', 'gum', 'green']), seg=10, base=True), m.pop()), lambda m: [m.push((x, 0, z), ry=x * 300) or m.box(0, 0, 0, .05, .05, .05, c, .01) or m.pop() for x, z, c in ((-.03, 0, 'red'), (.03, .03, 'white'))]]
def acc(m, x, y, z, i): m.push((x, y, z)); ACC[i % 4](m); m.pop()
m = new('shelf_acc'); gondola(m, .62, .72, 'white', 'sky'); m.box(0, .75, -.05, .66, .17, .05, 'blue', .03); [m.push((x, .80, -.022), rz=r) or m.box(0, 0, 0, .06, .06, .02, 'white', .01) or m.pop() for x, r in ((-.08, 12), (.08, -14))]
tiers('shelf_acc', 12, lambda m, i: acc(m, -.21 + (i % 4) * .14, .065 + (i // 4) * .228, .04, i * 5 + i // 4))
m = new('acc_b'); gondola(m, 1.36, .74, 'white', 'sky'); m.box(0, .775, -.05, 1.40, .18, .06, 'blue', .03); m.push((0, .87, -.02)); m.box(0, -.05, 0, .30, .10, .03, 'white', .02); m.pop()
tiers('acc_b', 27, lambda m, i: acc(m, -.56 + (i % 9) * .14, .065 + (i // 9) * .235, .04, i * 5 + i // 9))
def case(m, w, c, c2, h=.52): m.box(0, 0, 0, w, .22, .44, c, .02); m.box(0, .22, -.205, w - .03, h - .22, .02, 'sky', 0); [m.box(0, h, z, w, .025, .03, c2, .005) for z in (-.205, .205)]; [m.box(x, h, 0, .03, .025, .44, c2, .005) for x in (-w / 2 + .015, w / 2 - .015)]; m.box(0, h + .004, -.12, w - .04, .012, .17, 'glass', 0); [m.box(x, .22, z, .02, h - .22, .02, c2, 0) for x in (-w / 2 + .012, w / 2 - .012) for z in (-.208, .208)]; m.push((0, .235, 0)); m.box(0, 0, 0, w - .06, .012, .38, 'navy', 0); m.pop(); m.box(0, .02, .222, w - .02, .02, .01, c2, 0)
def shown(m, i, w, n, gold): x = -w / 2 + .12 + (i % n) * (w - .24) / (n - 1); m.push((x, .255 + (i // n) * .06, .10 - (i // n) * .15), rx=-52); tcard(m, 0, 0, 0, CS[(i * 4 + i // n) % 9], s=1.0, up=True, art=CS[(i * 7 + 2) % 9]); (m.box(0, -.008, -.006, .116, .156, .006, 'gold', 0) if gold or i % 5 == 0 else None); m.pop()
m = new('case_a'); case(m, 1.38, 'wood', 'cream'); m.box(.44, .545, -.06, .22, .10, .02, 'white', .01); quad(m, .44, .56, -.049, .16, .06, 'gold')
tiers('case_a', 14, lambda m, i: shown(m, i, 1.38, 7, 0))
m = new('case_b'); case(m, 1.38, 'black', 'gold'); [m.cyl(x, .545, -.12, .05, .03, 'black', seg=10) or stamp(m, n, x, .575, -.12, .19) for x, n in ((-.46, 'c00'), (0, 'c44'), (.46, 'c91'))]; m.box(0, .50, -.18, 1.30, .015, .02, 'lamp', 0)
tiers('case_b', 14, lambda m, i: shown(m, i, 1.38, 7, 1))
m = new('goods'); m.box(0, 0, 0, .64, .06, .46, 'gum', .02); [m.box(0, .06 + i * .20, -.02 - i * .10, .60, .03, .40 - i * .11, 'white', .008) for i in range(3)]; [m.box(x, .06, -.16, .03, .74, .10, 'gum', 0) for x in (-.29, .29)]; m.box(0, .72, -.18, .62, .20, .05, 'gum', .04); m.extrude([(.0052 * 16 * math.sin(t) ** 3, .82 + .0052 * (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t))) for t in [6.283 * i / 20 for i in range(20)]][::-1], .03, 'white', (0, 0, -.15), bevel=.004)
tiers('goods', 6, lambda m, i: stamp(m, ('c02', 'c42', 'c91', 'c50', 'c70', 'c73')[i], -.15 + (i % 2) * .30, .09 + (i // 2) * .20, .08 - (i // 2) * .11, .185))
m = new('limit'); m.cyl(0, 0, 0, .15, .03, 'dark', seg=14); m.cyl(0, .03, 0, .018, .52, 'silver', seg=7); m.box(0, .50, 0, .44, .40, .04, 'red', .03); m.box(0, .52, .012, .39, .35, .03, 'white', .02); text(m, '3', -.10, .59, .03, .20, 'red', .012); packet(m, .09, .58, .036, .13)
m = new('bigpack'); m.cyl(0, 0, 0, .36, .06, 'dark', seg=20); m.torus(0, .06, 0, .33, .015, 'neony', 'y', 22, 5); packet(m, 0, .06, 0, .62); m.push((0, .40, .076), s=(1, 1, .3)); stamp(m, 'c00', 0, 0, 0, .30); m.pop()
m = new('goldcard'); m.cyl(0, 0, 0, .34, .07, 'darkwood', seg=22); m.cyl(0, .07, 0, .28, .30, 'marble' if 'marble' in P else 'white', .24, 20); m.cyl(0, .37, 0, .29, .04, 'gold', seg=22); m.torus(0, .03, 0, .345, .014, 'neony', 'y', 24, 5); m.piv[7] = [0, 0, 0, 24]; m.limb = 7
m.box(0, .50, 0, .40, .56, .035, 'gold', .03); quad(m, 0, .54, .020, .33, .48, 'ivory'); m.push((0, .62, .02), s=(1, 1, .25)); stamp(m, 'c00', 0, 0, 0, .28); m.pop(); m.extrude(star(5, .055, .026), .02, 'orange', (0, .575, .022), 0); m.push((0, 0, 0), ry=180); quad(m, 0, .54, .020, .33, .48, 'purple'); m.extrude(star(5, .12, .055), .02, 'gold', (0, .78, .022), 0); m.pop(); m.limb = 0
m = new('cutout'); m.box(0, 0, -.04, .44, .03, .24, 'brown', .01); m.box(0, .02, 0, .66, 1.02, .03, 'cream', .04); flat(m, 'c40', 0, .08, .03, .84)
m = new('dragon', ao=.4); m.box(0, 0, 0, 1.30, .14, 1.30, 'stone', .05); m.box(0, .14, 0, 1.14, .05, 1.14, 'grey', .03); quad(m, 0, .03, .652, .5, .08, 'gold'); stamp(m, 'c00', 0, .19, 0, 1.22)
m = new('knight', ao=.4); m.box(0, 0, 0, .62, .16, .62, 'dark', .03); quad(m, 0, .04, .312, .4, .08, 'gold')
m.push((0, .16, 0)); m.lathe(0, 0, [(.18, .30), (.21, .55), (.12, .62)], 'silver', 14); [m.cyl(a * .10, 0, 0, .07, .32, 'silver', .08, 10) or m.box(a * .10, 0, .04, .13, .07, .2, 'slate', .02) or m.sphere(a * .24, .55, 0, .09, 'silver', 10) or m.cyl(a * .26, .28, .02, .05, .24, 'silver', .06, 9) for a in (-1, 1)]; m.box(0, .32, .15, .20, .24, .08, 'red', .02); m.extrude(star(5, .06, .03), .02, 'gold', (0, .46, .20), .004); m.sphere(0, .78, 0, .18, 'silver', 14); m.box(0, .76, .15, .24, .035, .06, 'black', .005); m.box(0, .68, .165, .02, .18, .04, 'slate', 0); m.tube([(0, .95, -.02), (0, 1.08, -.06), (0, 1.0, -.22)], .045, 'red', 7); m.push((.30, .02, .14)); m.cyl(0, 0, 0, .018, 1.12, 'wood', seg=7); m.cyl(0, 1.12, 0, .05, .16, 'silver', 0, 6); m.pop(); m.push((-.32, .18, .14)); m.extrude([(-.15, .34), (.15, .34), (.15, .12), (0, -.04), (-.15, .12)][::-1], .04, 'blue', bevel=.01); m.extrude(star(5, .08, .04), .02, 'gold', (0, .20, .03), .004); m.pop(); m.pop()
m = new('banner'); m.cyl(0, 0, 0, .16, .03, 'dark', seg=14); m.cyl(0, .03, 0, .018, 1.18, 'gold', seg=7); m.sphere(0, 1.23, 0, .035, 'gold', 8); m.box(0, 1.14, .03, .50, .03, .03, 'gold', .005); m.limb = 15; m.extrude([(-.22, 0), (.22, 0), (.22, -.72), (0, -.86), (-.22, -.72)][::-1], .02, 'skA', (0, 1.14, .05), .003); m.extrude([(-.17, -.06), (.17, -.06), (.17, -.64), (0, -.76), (-.17, -.64)][::-1], .012, 'skB', (0, 1.14, .062), 0); m.extrude(star(5, .11, .05), .012, 'skM', (0, .84, .073), 0); m.limb = 0

# --- aux murs ---
for i, (n, c, c2) in enumerate((('c00', 'orange', 'yellow'), ('c70', 'purple', 'navy'), ('c20', 'navy', 'cyan'), ('c80', 'leaf', 'yellow'))):
    m = new('poster%d' % i, ao=0); m.box(0, .06, .012, .58, .80, .02, 'dark', .005); quad(m, 0, .09, .024, .53, .74, c); disc(m, 0, .50, .026, .22, c2, 20); flat(m, n, 0, .28, .035, .42, d=.10); quad(m, 0, .13, .028, .40, .09, 'white'); quad(m, 0, .155, .03, .30, .035, c)
m = new('frames', ao=0)
for x, c, n in ((-.44, 'blue', 'c02'), (0, 'red', 'c40'), (.44, 'green', 'c50')): m.box(x, .18, .014, .34, .46, .025, 'gold', .01); quad(m, x, .20, .029, .30, .42, 'ivory'); quad(m, x, .32, .031, .25, .26, c); flat(m, n, x, .34, .035, .21, d=.10); quad(m, x, .23, .031, .25, .06, 'cream')
m = new('bunting', ao=0); m.tube([(-.75, .72, .03), (-.38, .58, .03), (0, .72, .03), (.38, .58, .03), (.75, .72, .03)], .008, 'white', 5)
for i in range(9): x = -.66 + i * .165; y = .71 - .125 * abs(math.sin((x / .75) * math.pi)) ; m.extrude([(-.06, 0), (.06, 0), (0, -.16)][::-1], .012, ('red', 'yellow', 'cyan', 'green', 'gum')[i % 5], (x, y, .035), 0)
neon('cards', lambda m: (m.box(0, .15, .01, 1.24, .5, .02, 'black', .01), text(m, 'CARDS', 0, .27, .04, .26, 'neonb', .025), m.tube([(-.56, .20, .05), (.56, .20, .05)], .014, 'neonp', 6)))
m = new('board', ao=0); m.box(0, .04, .02, 1.24, .82, .04, 'darkwood', .01); quad(m, 0, .09, .044, 1.16, .72, 'night'); L = lambda x, y, w, h, c='white': quad(m, x, y, .048, w, h, c)
for s in (-1, 1): [L(s * .46, .16 + i * .155, .16, .07, ('neonb', 'neony', 'neonr', 'neong')[i]) for i in range(4)]; [L(s * .36, .19 + i * .31, .015, .17) or L(s * .30, .27 + i * .31, .11, .015) or L(s * .22, .25 + i * .31, .11, .06, 'cream') for i in range(2)]; L(s * .145, .28, .015, .31); L(s * .10, .425, .09, .015)
L(0, .36, .12, .13, 'neony'); text(m, 'TOURNOI', 0, .70, .05, .07, 'white', .006)
m = new('wscreen', ao=0); m.box(0, .02, .03, 1.34, .82, .06, 'black', .02); quad(m, 0, .07, .062, 1.24, .72, 'navy'); quad(m, 0, .07, .064, 1.24, .30, 'leaf'); [m.push((s * .32, .20, .068), s=(1, 1, .02)) or m.sphere(0, .30, 0, .13, 'skin', 12) or m.sphere(0, .10, 0, .17, ('red', 'blue')[s > 0], 12, .8) or m.sphere(0, .36, -.1, .14, ('brown', 'black')[s > 0], 10) or m.pop() for s in (-1, 1)]; [quad(m, -.18 + i * .12, .12, .074, .08, .11, CS[i]) for i in range(4)]; quad(m, -.5, .70, .066, .14, .05, 'neonr'); quad(m, .1, .70, .066, .7, .05, 'neony')

# === la salle de jeu ==================================================================================================
def table(m, w, d, top, mat, leg='dark', y=.36): m.box(0, y, 0, w, .04, d, top, .012); m.box(0, y + .038, 0, w - .06, .008, d - .06, mat, .002); [m.box(x, 0, z, .045, y, .045, leg, 0) for x in (-w / 2 + .06, w / 2 - .06) for z in (-d / 2 + .06, d / 2 - .06)]
def seat(m, x, z, ry, c='blue', c2='dark'): m.push((x, 0, z), ry=ry); [m.box(a, 0, b, .025, .22, .025, c2, 0) for a in (-.1, .1) for b in (-.1, .1)]; m.box(0, .20, 0, .26, .04, .26, c, .012); m.box(0, .28, -.115, .25, .24, .03, c, .012); [m.box(a, .22, -.115, .022, .20, .022, c2, 0) for a in (-.09, .09)]; m.pop()
RR = random.Random(11)
m = new('table_a'); table(m, .60, .56, 'wood', 'green'); layout(m, .408, RR); seat(m, -.49, 0, 90, 'cream', 'wood'); seat(m, .49, 0, -90, 'cream', 'wood')
m = new('demo'); table(m, .60, .56, 'white', 'yellow', 'orange'); [tcard(m, s * .15, .408, .12, c, s * 90, 1.7, art=a) for s, c, a in ((-1, 'red', 'neony'), (1, 'blue', 'white'))]; seat(m, -.49, 0, 90, 'orange', 'white'); seat(m, .49, 0, -90, 'orange', 'white'); m.cyl(0, .40, -.24, .012, .34, 'white', seg=6); m.box(0, .66, -.24, .34, .16, .025, 'orange', .02); text(m, '1 2 3', 0, .70, -.225, .08, 'white', .01)
m = new('trade'); table(m, .60, .56, 'darkwood', 'teal', 'darkwood'); [m.box(s * .15, .408, .02, .22, .02, .30, 'navy', .006) or m.box(s * .15, .428, .02, .20, .004, .28, 'white', 0) or [tcard(m, s * .15 + (a - .5) * .09, .433, .02 + (b - .5) * .13 + .055, RR.choice(CS), 0, .6) for a in range(2) for b in range(2)] for s in (-1, 1)]; [m.push((x, .408, -.20), ry=r) or packet(m, 0, 0, 0, .06) or m.pop() for x, r in ((-.04, 20), (.06, -15))]; seat(m, -.49, 0, 90, 'teal', 'darkwood'); seat(m, .49, 0, -90, 'teal', 'darkwood')
m = new('table_c'); table(m, .62, .58, 'black', 'skA', 'silver'); m.box(0, .409, 0, .02, .004, .46, 'gold', 0); layout(m, .410, RR); m.box(0, .41, -.235, .12, .06, .05, 'dark', .01); quad(m, 0, .422, -.209, .09, .035, 'neonr'); seat(m, -.49, 0, 90, 'red', 'black'); seat(m, .49, 0, -90, 'red', 'black')
def four(m, top, mat, c, c2, gold=0):
    table(m, .72, 1.24, top, mat, c2)
    for z in (-.32, .32): m.push((0, 0, z)); layout(m, .408, RR, .62, .40); m.pop()
    if gold: m.box(0, .409, 0, .60, .004, .02, 'gold', 0); m.cyl(0, .41, 0, .012, .18, 'gold', seg=6); m.extrude([(0, 0), (.16, .05), (0, .10)], .01, 'red', (0, .49, 0), 0)
    [seat(m, s * .53, z, s * -90, c, c2) for s in (-1, 1) for z in (-.33, .33)]
m = new('table_b'); four(m, 'wood', 'green', 'sand', 'wood')
m = new('table_d'); four(m, 'black', 'skA', 'red', 'black', 1)
m = new('film'); m.box(0, 0, -.02, 2.16, .16, 1.42, 'navy', .04); m.box(0, .16, -.02, 2.02, .02, 1.28, 'purple', .01); [m.box(0, .06, z, 2.17, .03, .015, 'neonb', 0) for z in (.70,)]; [m.box(x, .06, -.02, .015, .03, 1.4, 'neonb', 0) for x in (-1.085, 1.085)]
m.push((0, .18, .08)); table(m, .62, .58, 'gold', 'red', 'gold'); layout(m, .410, RR); seat(m, -.51, 0, 90, 'purple', 'gold'); seat(m, .51, 0, -90, 'purple', 'gold'); m.pop()
def camera(m, x, z, ry): m.push((x, .18, z), ry=ry); [m.tube([(0, .52, 0), (.16 * math.cos(a), 0, .16 * math.sin(a))], .014, 'dark', 5) for a in (.5, 2.6, 4.7)]; m.box(0, .52, 0, .13, .14, .26, 'black', .015); m.push((0, .59, .13), rx=90); m.cyl(0, 0, 0, .05, .06, 'slate', .06, 10); m.pop(); m.sphere(.05, .68, -.06, .02, 'neonr', 6); m.pop()
camera(m, -.86, .50, 118); camera(m, .86, .50, -118); [m.cyl(x, .18, -.60, .03, 1.24, 'dark', seg=8) for x in (-.95, .95)]; m.box(0, 1.40, -.60, 1.96, .06, .06, 'dark', .01); [m.push((x, 1.34, -.56), rx=38) or m.cyl(0, -.10, 0, .10, .16, 'black', .06, 10) or m.cyl(0, -.11, 0, .09, .015, 'lamp', seg=12) or m.pop() for x in (-.6, 0, .6)]; m.box(0, .62, -.62, 1.86, .62, .03, 'night', 0); [quad(m, x, .72, -.60, .30, .42, c) for x, c in ((-.66, 'skA'), (.66, 'skA'))]; m.extrude(star(5, .20, .09), .03, 'neony', (0, .93, -.59), .006)
m = new('bleacher')
for i in range(2): m.box(0, 0, .16 - i * .30, 1.40, .20 + i * .20, .28, 'purple', .015); m.box(0, .20 + i * .20, .16 - i * .30, 1.36, .03, .26, 'wood', .006); m.box(0, .10 + i * .20, .305 - i * .30, 1.40, .02, .01, 'neonb', 0)
m.box(0, 0, -.30, 1.40, .78, .04, 'navy', .01)
m = new('podium'); [m.box(x, 0, 0, .46, h, .46, c, .02) or m.box(x, h, 0, .46, .02, .46, 'red', .005) or text(m, t, x, h * .5 - .03, .235, .16, 'white', .012) for x, h, c, t in ((-.46, .28, 'silver', '2'), (0, .46, 'gold', '1'), (.46, .18, 'copper', '3'))]; m.push((0, .48, 0), s=.55); m.lathe(0, 0, [(.10, 0), (.03, .08), (.03, .16), (.14, .24), (.18, .48)], 'gold', 14); m.pop()
m = new('cookies'); m.box(0, .14, 0, .62, .26, .40, 'rose', .03); m.box(0, .40, 0, .66, .035, .44, 'white', .01); [m.push((x, .11, z), rz=90) or m.cyl(0, -.02, 0, .10, .04, 'gum', seg=12, base=True) or m.pop() for x in (-.27, .27) for z in (-.14, .14)]; [m.cyl(x, .43, -.17, .014, .56, 'white', seg=6) for x in (-.28, .28)]; [m.box(-.29 + i * .145, .97, 0, .145, .05, .46, ('gum', 'white')[i % 2], .01) for i in range(5)]; m.kit('f', 'donut-sprinkles', (-.18, .435, .04), .5); m.kit('f', 'waffle', (.02, .435, .04), .5); m.kit('f', 'cupcake', (.20, .435, .04), .5); m.box(0, .63, -.12, .56, .02, .16, 'white', 0); m.kit('f', 'donut-chocolate', (-.14, .65, -.12), .42); m.kit('f', 'cookie', (.12, .65, -.12), .5)
m = new('buvette'); [counter(m, x, 'teal', 'cream') for x in (-.36, .36)]; m.box(0, .02, .22, 1.44, .02, .01, 'neony', 0); m.box(-.44, .44, -.06, .28, .34, .24, 'red', .03); m.box(-.44, .52, .07, .16, .10, .05, 'black', .01); m.kit('f', 'sandwich', (-.10, .44, .04), .55); m.kit('f', 'cup-coffee', (.12, .44, .08), .7); m.kit('f', 'soda', (.28, .44, .06), .5); m.kit('f', 'cake', (.50, .44, .0), .5); [m.cyl(x, .40, -.18, .018, .92, 'wood', seg=7) for x in (-.66, .66)]; [m.push((-.63 + i * .21, 1.30, .0), rx=20) or m.box(0, 0, 0, .21, .035, .52, ('teal', 'white')[i % 2], .006) or m.pop() for i in range(7)]

# === l'atelier ========================================================================================================
def stool(m, c='blue', z=.30): m.push((0, 0, z)); m.cyl(0, 0, 0, .13, .03, 'black', seg=8); m.cyl(0, .03, 0, .02, .19, 'silver', seg=6); m.box(0, .20, 0, .25, .05, .25, c, .025); m.box(0, .28, .12, .24, .26, .04, c, .025); m.pop()
m = new('desk_c'); m.push((0, 0, -.12)); m.box(0, .36, 0, 1.36, .05, .48, 'wood', .012); [m.box(x, 0, 0, .05, .36, .42, 'white', 0) for x in (-.62, .62)]; desk_top(m, -.02, 2, .40); m.box(-.02, .41, .12, .30, .014, .10, 'silver', 0); [tcard(m, .30 + (i % 3) * .115, .413, .06 + (i // 3) * .15, CS[i], R.uniform(-12, 12), .8) for i in range(6)]; [m.push((-.42 + i * .04, .41 + i * .012, .04), ry=i * 17) or m.box(0, 0, 0, .22, .012, .28, ('white', 'cream', 'yellow')[i], 0) or m.pop() for i in range(3)]; m.cyl(-.60, .41, .12, .032, .06, 'coral', seg=8); stamp(m, 'c02', .58, .41, -.14, .13); m.pop(); stool(m, 'blue')
m = new('desk_a'); m.push((0, 0, -.12)); m.push((-.12, .40, 0), rx=16); m.box(0, 0, 0, 1.02, .04, .50, 'cream', .01); m.box(-.06, .04, .02, .42, .006, .34, 'white', 0); m.push((-.06, .05, .16), rx=-90, s=(1, 1, .15)); stamp(m, 'c50', 0, 0, 0, .28); m.pop(); m.box(.34, .04, 0, .22, .006, .28, 'sky', 0); m.pop(); [m.box(x, 0, z, .04, .38 + (z < 0) * .10, .04, 'darkwood', 0) for x in (-.56, .32) for z in (-.19, .19)]; m.box(.54, 0, 0, .26, .42, .40, 'darkwood', .015); [m.cyl(.47 + (i % 3) * .075, .42, -.08 + (i // 3) * .10, .028, .09, c, seg=8) for i, c in enumerate(('red', 'yellow', 'blue', 'green', 'gum'))]; m.cyl(.60, .42, .14, .035, .10, 'white', seg=9); [m.tube([(.60, .46, .14), (.60 + a, .64, .14)], .008, 'wood', 4) for a in (-.04, 0, .04)]; m.cyl(-.58, .42, -.18, .012, .44, 'black', seg=5); m.tube([(-.58, .86, -.18), (-.44, .94, -.10)], .012, 'black', 5); m.push((-.42, .90, -.08), rx=20); m.lathe(0, 0, [(.10, -.06), (.03, .05)], 'orange', 12); m.cyl(0, -.055, 0, .085, .01, 'lamp', seg=10); m.pop(); m.pop(); stool(m, 'orange')
m = new('ideas', ao=0); m.box(0, .02, .015, 1.32, .84, .03, 'wood', .01); quad(m, 0, .06, .032, 1.24, .76, 'sand'); IX = [(-.48, .56), (-.18, .62), (.16, .56), (.46, .62), (-.44, .20), (-.08, .24), (.24, .16), (.50, .26)]
[m.push((x, y, .036), rz=R.uniform(-9, 9)) or quad(m, 0, 0, 0, .20, .17, c) or quad(m, 0, .05, .001, .13, .02, 'dark') or m.sphere(0, .16, .004, .014, 'red', 5) or m.pop() for (x, y), c in zip(IX, ('yellow', 'white', 'pink', 'cyan', 'white', 'yellow', 'lime', 'white'))]; [m.tube([(IX[a][0], IX[a][1] + .16, .045), (IX[b][0], IX[b][1] + .16, .045)], .005, 'red', 4) for a, b in ((0, 5), (5, 1), (1, 6), (6, 3), (3, 7), (2, 5))]
m = new('testtab'); m.cyl(0, 0, 0, .16, .03, 'dark', seg=14); m.cyl(0, .03, 0, .035, .34, 'silver', seg=8); m.cyl(0, .37, 0, .32, .035, 'white', seg=22); [tcard(m, x, .407, z, CS[i], a, .85, art=CS[i + 3]) for i, (x, z, a) in enumerate(((-.10, .10, 10), (.04, .06, -14), (.14, .14, 30), (-.02, -.04, 80), (-.16, -.08, -20)))]; m.box(.12, .405, -.12, .10, .05, .07, 'skA', .004); m.push((-.05, .405, -.20), ry=20); m.box(0, 0, 0, .05, .05, .05, 'red', .01); m.pop(); m.cyl(.21, .405, .0, .03, .06, 'coral', seg=8)
m = new('lightbox'); m.box(0, 0, 0, .60, .34, .42, 'slate', .03); m.box(0, .34, 0, .64, .04, .46, 'white', .01); m.box(0, .378, 0, .54, .01, .36, 'lamp', 0); m.push((0, .392, .13), rx=-90, s=(1, 1, .06)); stamp(m, 'c40', 0, 0, 0, .24); m.pop(); m.cyl(.26, .38, -.16, .02, .10, 'red', seg=6)
m = new('library'); gondola(m, 1.38, 1.05, 'darkwood', 'brown', 4, .32)
for k in range(4):
    x = -.62
    while x < .60:
        w = R.uniform(.035, .065); h = R.uniform(.14, .19)
        if R.random() < .025: stamp(m, R.choice(['c00', 'c44', 'c52', 'c20']), x + .06, .068 + k * .2475, .02, .15); x += .14; continue
        m.box(x + w / 2, .068 + k * .2475, .02, w - .004, h, .18, R.choice(['red', 'navy', 'green', 'purple', 'orange', 'teal', 'cream', 'brown', 'gold']), .004); x += w
m.sphere(.42, 1.20, 0, .11, 'blue', 12); m.torus(.42, 1.20, 0, .13, .01, 'gold', 'z', 16, 5); m.cyl(.42, 1.085, 0, .07, .02, 'gold', seg=10)

# === l'imprimerie : 30 tourne quand ca marche, 31 monte et descend, 32 glisse ==========================================
def roller(m, limb, x, y, z, r, l, c, ax='x'):    # un rouleau couche ; il tourne autour de x
    m.piv[limb] = [x * m.stack[1][0][0, 0], y * m.stack[1][0][0, 0], z * m.stack[1][0][0, 0], 30]; m.limb = limb; m.push((x, y, z), rz=90); m.cyl(0, -l / 2, 0, r, l, c, seg=14, base=True); [m.box(0, -l / 2 + .02, a * r * .8, r * .5, l - .04, r * .5, 'silver', .004) for a in (-1, 1)]; m.pop(); m.limb = 0
def feedbox(m, x, z, w=.40): m.box(x, 0, z, w, .16, .40, 'slate', .015); m.box(x, .16, z, w - .04, .015, .36, 'wood', 0)
m = new('press_a'); m.box(0, 0, -.02, 1.36, .12, .50, 'dark', .02); m.box(-.16, .12, -.05, .84, .34, .42, 'green', .03); m.box(-.16, .46, -.12, .70, .22, .26, 'green', .03); m.push((.44, .30, .02), rz=-14); m.box(0, 0, 0, .42, .02, .36, 'wood', .005); m.pop(); m.box(-.62, .20, .0, .18, .02, .36, 'wood', .005)
roller(m, 5, -.16, .50, .10, .085, .62, 'black'); roller(m, 6, -.16, .35, .17, .065, .62, 'dark'); m.push((.29, .40, -.04), rz=-90); m.torus(0, .04, 0, .17, .022, 'black', 'y', 20, 6); [m.push(ry=a) or m.box(.08, .03, 0, .16, .02, .02, 'black', 0) or m.pop() for a in (0, 120, 240)]; m.pop(); m.box(-.16, .20, .165, .44, .07, .01, 'gold', 0); m.cyl(-.42, .68, -.12, .05, .16, 'black', .06, 9); m.cyl(-.16, .68, -.12, .07, .08, 'red', seg=10); m.cyl(.04, .68, -.12, .07, .08, 'navy', seg=10)
def unit(m, x, c, limb): m.box(x, .10, -.04, .22, .52, .46, 'slate', .02); m.box(x, .62, -.10, .20, .10, .30, 'dark', .02); quad(m, x, .20, .192, .14, .28, 'grey'); m.box(x, .50, .195, .14, .07, .012, c, 0); m.box(x, .72, -.10, .14, .03, .20, c, .008)
m = new('press_b'); m.box(0, 0, -.02, 1.40, .10, .52, 'dark', .015); [unit(m, -.33 + i * .25, c, 5) for i, c in enumerate(('cyan', 'gum', 'yellow', 'black'))]; m.box(-.60, .10, 0, .22, .26, .42, 'white', .02); m.box(-.60, .36, 0, .20, .03, .36, 'ivory', 0); m.push((.60, .28, 0), rz=-10); m.box(0, 0, 0, .22, .03, .40, 'silver', .005); m.pop(); m.box(.60, .06, 0, .20, .20, .36, 'white', .02); [roller(m, 5 + i, -.205 + i * .25, .42, .12, .055, .10, 'silver') for i in range(3)]; m.box(.42, .74, -.10, .03, .16, .03, 'dark', 0); m.sphere(.42, .92, -.10, .03, 'neong', 6)
m = new('press_c'); m.box(0, 0, -.04, 2.18, .12, .60, 'dark', .02); roller(m, 5, -.78, .42, -.02, .30, .44, 'ivory'); [m.box(x, .10, -.02, .05, .40, .30, 'blue', .01) for x in (-1.03, -.53)]
for i, c in enumerate(('cyan', 'gum', 'yellow', 'black')): x = -.28 + i * .30; m.box(x, .10, -.06, .27, .72, .50, 'blue', .03); m.box(x, .82, -.10, .24, .12, .34, c, .03); quad(m, x, .22, .192, .19, .40, 'navy'); m.box(x, .66, .195, .17, .05, .012, 'silver', 0)
roller(m, 6, .17, .42, .20, .07, 1.10, 'silver'); m.box(.90, .10, 0, .30, .34, .46, 'white', .03); m.push((.92, .46, .02), rz=-12); m.box(0, 0, 0, .34, .03, .42, 'silver', .005); m.pop(); m.box(.17, .94, -.10, 1.2, .03, .06, 'silver', .005); m.sphere(.74, 1.02, -.10, .035, 'neony', 7)
def frame_(m, c, c2='dark'): m.box(0, 0, 0, .62, .30, .52, c2, .02); m.box(0, .30, 0, .64, .035, .54, 'silver', .006)
m = new('cut_a'); frame_(m, 'orange'); [m.box(x, .30, -.10, .08, .46, .14, 'orange', .02) for x in (-.27, .27)]; m.box(0, .66, -.10, .62, .12, .16, 'orange', .03); m.piv[5] = [0, 0, 0, 31]; m.limb = 5; m.box(0, .46, -.10, .44, .16, .03, 'silver', .003); m.box(0, .60, -.10, .46, .08, .05, 'black', .01); m.limb = 0; m.push((.27, .72, .02), rx=40); m.cyl(0, 0, 0, .02, .30, 'black', seg=7); m.sphere(0, .31, 0, .035, 'red', 8); m.pop()
m = new('cut_b'); frame_(m, 'white', 'slate'); m.box(0, .33, -.08, .60, .30, .32, 'white', .04); quad(m, 0, .38, .083, .46, .15, 'black'); m.piv[5] = [0, 0, 0, 31]; m.limb = 5; m.box(0, .44, .05, .42, .05, .06, 'neonr', .005); m.limb = 0; m.box(.16, .63, -.02, .22, .10, .03, 'black', .01); quad(m, .16, .645, -.003, .18, .07, 'neonb'); m.box(0, .56, .085, .58, .025, .008, 'orange', 0)
m = new('cut_c'); frame_(m, 'night', 'night'); m.box(0, .335, -.02, .60, .06, .44, 'black', .01); m.box(0, .395, -.02, .58, .30, .42, 'glass', .01); m.box(0, .695, -.02, .62, .05, .46, 'night', .02); m.piv[5] = [0, 0, 0, 32]; m.limb = 5; m.box(0, .60, -.02, .08, .08, .10, 'silver', .01); m.box(0, .40, -.02, .012, .21, .012, 'neonr', 0); m.limb = 0; m.box(0, .20, .265, .5, .02, .01, 'neonr', 0); m.sphere(.24, .77, -.14, .03, 'neonr', 6)
def hopper(m, x, c): m.lathe(x, -.10, [(.06, .52), (.06, .60), (.20, .80), (.21, .84)], c, 12); m.cyl(x, .80, -.10, .185, .02, 'white', seg=12)
m = new('pack_a'); frame_(m, 'teal', 'teal'); m.box(0, .335, -.10, .30, .20, .24, 'silver', .02); hopper(m, 0, 'teal'); m.piv[5] = [0, 0, 0, 31]; m.limb = 5; m.box(0, .40, .08, .22, .08, .08, 'red', .01); m.limb = 0; [packet(m, x, .335, .19, .09, ry=r) for x, r in ((-.18, 14), (.20, -10))]
m = new('pack_b'); frame_(m, 'white', 'white'); m.box(0, .335, -.08, .58, .34, .30, 'teal', .03); quad(m, -.10, .40, .073, .30, .18, 'glass'); m.piv[5] = [-.10 * S, .49 * S, .06 * S, 30]; roller(m, 5, -.10, .49, .085, .05, .26, 'skA'); hopper(m, -.14, 'silver'); m.box(.17, .675, -.02, .20, .12, .03, 'black', .01); quad(m, .17, .69, -.003, .16, .09, 'neong'); [packet(m, x, .335, .19, .085) for x in (-.2, -.05, .1)]
m = new('pack_c'); m.box(0, 0, 0, 1.38, .28, .50, 'white', .03); m.box(0, .28, .06, 1.36, .03, .30, 'black', .005); m.box(-.46, .28, -.08, .40, .46, .36, 'teal', .04); quad(m, -.46, .38, .102, .28, .24, 'glass'); hopper(m, -.46, 'silver'); m.piv[5] = [.24 * S, .30 * S, -.12 * S, 24]; m.cyl(.24, .28, -.14, .10, .08, 'dark', seg=12); m.piv[6] = [.24 * S, .60 * S, -.14 * S, 33]; m.limb = 6; m.box(.24, .36, -.14, .09, .28, .09, 'orange', .02); m.push((.24, .62, -.14), rx=62); m.box(0, 0, 0, .08, .26, .08, 'orange', .02); m.sphere(0, .27, 0, .055, 'dark', 8); m.pop(); m.sphere(.24, .63, -.14, .06, 'dark', 9); m.limb = 0; [packet(m, x, .31, .07, .08) for x in (-.10, .06, .40, .56)]; m.box(.56, .12, .255, .16, .08, .01, 'neong', 0)
m = new('belt', 1); m.box(0, .30, 0, .44, .06, .26, 'dark', .01); m.box(0, .36, 0, .44, .012, .22, 'black', 0); [m.box(x, 0, 0, .04, .30, .18, 'slate', 0) for x in (-.16, .16)]; m.piv[5] = [0, 0, 0, 32]; m.limb = 5; m.box(-.02, .372, 0, .14, .05, .16, 'white', .004); m.limb = 0
def palette_(m, w=.62, d=.56): [m.box(0, y, z, w, .025, .09, 'wood', 0) for y in (.055,) for z in (-d / 2 + .05, -d / 6, d / 6, d / 2 - .05)]; [m.box(x, 0, 0, .06, .055, d, 'brown', 0) for x in (-w / 2 + .04, 0, w / 2 - .04)]
m = new('pallet'); palette_(m)
m = new('pallet_b'); [m.box(x, 0, z, .05, 1.16, .05, 'blue', 0) for x in (-.68, 0, .68) for z in (-.20, .20)]; [m.box(0, y, z, 1.40, .05, .04, 'orange', 0) for y in (.06, .44, .82) for z in (-.20, .20)]; [m.box(0, y + .045, 0, 1.34, .015, .42, 'silver', 0) for y in (.06, .44, .82)]
m = new('paper'); palette_(m); [m.push((x, .08 + r, z), rx=90) or m.cyl(0, -.22, 0, r, .44, 'ivory', seg=16, base=True) or m.cyl(0, .221, 0, r * .25, .004, 'brown', seg=10) or m.pop() for x, z, r in ((-.16, 0, .15), (.16, 0, .15))]; m.push((0, .34 + .15, 0), rx=90); m.cyl(0, -.22, 0, .15, .44, 'white', seg=16, base=True); m.cyl(0, .221, 0, .038, .004, 'brown', seg=10); m.pop()
m = new('qc'); table(m, .62, .46, 'white', 'cream', 'slate'); [tcard(m, -.18 + i * .12, .408, .10, CS[i], 0, .85) for i in range(3)]; m.cyl(.20, .40, -.14, .05, .02, 'black', seg=10); m.tube([(.20, .41, -.14), (.20, .70, -.12), (.04, .72, .04)], .012, 'black', 5); m.push((.02, .68, .05), rx=0); m.torus(0, 0, 0, .09, .014, 'black', 'y', 16, 5); m.cyl(0, -.004, 0, .085, .008, 'glass', seg=14); m.pop(); m.sphere(.02, .73, .05, .02, 'lamp', 6)
m = new('drum', 1); [m.cyl(x, 0, z, .15, .40, c, seg=14) or [m.torus(x, y, z, .152, .012, 'dark', 'y', 14, 4) for y in (.02, .20, .38)] or m.cyl(x, .40, z, .12, .01, 'dark', seg=12) for x, z, c in ((-.17, 0, 'cyan'), (.17, .04, 'gum'), (0, -.26, 'yellow'))]

# === le batiment et la cour ===========================================================================================
WALLS = [('wood', 'cream', None, 'brown'), ('slate', 'stone', None, None), ('night', 'purple', 'gold', None), ('teal', 'ivory', None, None), ('navy', 'sky', None, 'gold'), ('brown', 'brick', None, None), ('gum', 'rose', 'white', None), ('leaf', 'mint', None, 'green'), ('gold', 'night', None, 'gold'), ('darkwood', 'terra', None, 'gold')]
for i, (a, b, n1, n2) in enumerate(WALLS):
    for suf, h in (('', 1.85), ('l', .62)):
        m = new('w%d%s' % (i, suf), 1, ao=.6, ground=0); k = min(.55, h * .45); m.box(0, 0, 0, 1, k, .14, a, 0); m.box(0, k, 0, 1, h - k, .14, b, 0); m.box(0, h, 0, 1, .06, .19, 'dark', 0); m.box(0, 0, .076, 1, .08, .014, 'dark', 0); m.box(0, 0, -.076, 1, .08, .014, 'dark', 0)
        for sgn in (1, -1):
            if n2: m.box(0, k - .02, sgn * .078, 1, .04, .02, n2, 0)
            if n1 and h > 1: m.box(0, h - .13, sgn * .08, 1, .05, .02, n1, 0)
m = new('gate', 1); [m.box(x, 0, 0, .16, 1.75, .18, 'purple', .03) or m.box(x, .1, .095, .04, 1.55, .012, 'gold', 0) for x in (-1.08, 1.08)]; m.box(0, 1.60, 0, 2.36, .14, .22, 'purple', .03); m.box(0, 1.58, .112, 2.26, .03, .02, 'neony', 0)
for i, (c, n) in enumerate((('red', 'c00'), ('orange', 'c30'), ('purple', 'c40'), ('blue', 'c60'), ('green', 'c50'))):    # un eventail de cartes
    m.push((0, 1.52, .02 + i * .022), rz=(2 - i) * 21); m.push((0, .34, 0)); m.box(0, 0, 0, .40, .60, .02, 'white', .03); quad(m, 0, .17, .0125, .33, .36, c); quad(m, 0, .05, .0125, .33, .09, 'cream'); flat(m, n, 0, .20, .02, .28, d=.06); m.pop(); m.pop()
m = new('signboard', 1); m.box(0, 0, 0, 1, .62, .12, 'purple', .02); m.box(0, .02, .065, .98, .025, .02, 'gold', 0); m.box(0, .575, .065, .98, .025, .02, 'gold', 0)
m = new('dock', 1, ground=0); [m.box(x, 0, 0, .12, 1.6, .20, 'yellow', .01) for x in (-.94, .94)]; m.box(0, 1.5, 0, 2.0, .35, .22, 'slate', .02); [m.box(0, 1.14 + i * .075, .02, 1.78, .066, .05, ('grey', 'silver')[i % 2], 0) for i in range(5)]; m.box(0, 0, 0, 1.8, .02, .5, 'dark', 0); [m.box(-.75 + i * .30, .021, 0, .12, .004, .48, 'yellow', 0) for i in range(6)]
m = new('dockl', 1, ground=0); [m.box(x, 0, 0, .12, .62, .20, 'yellow', .01) for x in (-.94, .94)]; m.box(0, 0, 0, 1.8, .02, .5, 'dark', 0); [m.box(-.75 + i * .30, .021, 0, .12, .004, .48, 'yellow', 0) for i in range(6)]
def van(name, c, c2):
    m = new(name, 1); m.box(0, .20, -.30, 1.14, 1.20, 2.1, 'white', .05); m.box(0, .20, 1.06, 1.06, .62, .56, c, .10); m.box(0, .78, .92, 1.02, .40, .42, c, .08); m.box(0, .82, 1.10, .92, .28, .12, 'glass', .01); wheels(m, (-.46, .46), (-.85, .95), .20); [m.box(x, .36, 1.34, .16, .10, .02, 'lamp', 0) for x in (-.36, .36)]
    for s in (-1, 1): m.push((s * .575, .32, -.30), ry=s * 90); quad(m, 0, 0, 0, 1.86, .90, c); flat(m, 'c02' if name == 'van' else 'c20', -.55, .12, .012, .62, d=.03); quad(m, .28, .30, .006, 1.02, .30, 'white'); text(m, 'BOOSTER' if name == 'van' else 'CARTAMAX', .28, .37, .010, .16, c2, .006); m.pop()
van('van', 'orange', 'purple'); van('vanx', 'grey', 'dark')
m = new('bld_r', 1); m.box(0, 0, 0, 3.4, 2.3, 2.4, 'grey', .04); m.box(0, 2.3, 0, 3.5, .12, 2.5, 'dark', .02); [quad(m, -1.2 + i * .8, .9, 1.205, .5, .8, 'glassd') for i in range(4)]; m.box(0, 1.85, 1.24, 2.8, .38, .06, 'dark', .02); text(m, 'CARTAMAX', 0, 1.93, 1.28, .22, 'silver', .03); m.box(0, 0, 1.21, .7, .85, .04, 'black', 0)    # l'usine d'en face, tres grise

# === les gens =========================================================================================================
def stripes(m): [m.box(-.10 + i * .04, .17, .10, .04, .19, .05, ('black', 'white')[i % 2], 0) or m.box(-.10 + i * .04, .17, -.10, .04, .19, .05, ('black', 'white')[i % 2], 0) for i in range(6)]; m.cyl(0, .36, .13, .02, .03, 'silver', seg=6)
def beret(m): m.push((.03, .74, -.02), rz=-12); m.sphere(0, 0, 0, .20, 'red', 12, .38); m.sphere(0, .08, 0, .02, 'red', 5); m.pop(); m.tube([(-.05, .40, .16), (0, .37, .18), (.05, .40, .16)], .02, 'red', 5)
def cap_(c): return lambda m: (m.cyl(0, .68, 0, .19, .09, c, .16, 14), m.box(0, .68, .20, .26, .02, .16, c, .008), quad(m, 0, .70, .185, .09, .05, 'white'))
def guard_(m): m.cyl(0, .68, 0, .17, .05, 'navy', .22, 14); m.cyl(0, .73, 0, .22, .05, 'navy', .20, 14); m.box(0, .675, .17, .24, .02, .12, 'black', .006); m.extrude(star(5, .035, .016), .012, 'gold', (0, .74, .215), 0); m.box(0, .16, .115, .22, .20, .03, 'navy', .008); m.extrude(star(5, .035, .016), .012, 'gold', (.06, .29, .135), 0)
def tophat(m): m.cyl(0, .68, 0, .23, .025, 'black', seg=16); m.cyl(0, .70, 0, .15, .20, 'black', .16, 14); m.cyl(0, .71, 0, .154, .04, 'red', .155, 14); m.tube([(-.09, .42, .2), (-.03, .445, .21), (.03, .445, .21), (.09, .42, .2)], .014, 'black', 5); m.torus(.075, .53, .20, .05, .01, 'gold', 'z', 12, 5); m.box(0, .16, .115, .2, .2, .02, 'black', .006); m.box(0, .20, .128, .06, .16, .01, 'white', 0)
def shady_(m): m.cyl(0, .66, 0, .25, .025, 'brown', seg=16); m.cyl(0, .68, 0, .15, .13, 'brown', .13, 14); m.cyl(0, .69, 0, .153, .035, 'black', .15, 14); [m.sphere(a * .075, .52, .19, .05, 'black', 9) for a in (-1, 1)]; m.box(0, .52, .225, .06, .015, .02, 'black', 0); m.lathe(0, 0, [(.20, .10), (.15, .38)], 'sand', 12, False); m.box(0, .10, .165, .03, .27, .02, 'brown', 0); m.box(0, .22, 0, .33, .035, .31, 'brown', .01)
base.S = S
person('artist', 'character-female-b', extra=beret); person('referee', 'character-male-e', extra=lambda m: (stripes(m), cap_('black')(m))); person('courier', 'character-male-d', extra=cap_('orange')); person('guard', 'character-male-f', extra=guard_)
person('ines', 'character-female-f', extra=base.cam); person('rosa', 'character-female-e', extra=beret); person('victor', 'character-male-c', extra=tophat); person('shady', 'character-male-b', extra=shady_)
[person('cos%d' % i, 'character-%s' % n) for i, n in enumerate(('robot', 'alien', 'knight', 'zombie'))]    # des clients deguises, les jours de fete

# === les icones =======================================================================================================
m = new('trophy', 1, ao=.2); m.box(0, 0, 0, .4, .14, .4, 'darkwood', .02); m.lathe(0, 0, [(.14, .14), (.05, .22), (.05, .36), (.22, .5), (.3, .86)], 'gold', 16); [m.torus(a * .3, .66, 0, .12, .03, 'gold', 'z', 14, 6) for a in (-1, 1)]; m.extrude(star(5, .13, .06), .04, 'orange', (0, .66, .27))
m = new('bigcup', 1, ao=.2); m.cyl(0, 0, 0, .12, .05, 'darkwood', seg=12); m.lathe(0, 0, [(.08, .05), (.025, .12), (.025, .18), (.13, .28), (.17, .48)], 'gold', 16); [m.torus(a * .17, .37, 0, .07, .018, 'gold', 'z', 14, 6) for a in (-1, 1)]; [m.tube([(a * .1, .2, 0), (a * .16, .02, .06)], .012, 'red', 4) for a in (-1, 1)]
icon('ideas', lambda m: (m.sphere(0, .60, 0, .31, 'neony', 16), m.cyl(0, .16, 0, .13, .2, 'silver', .15, 12), m.cyl(0, .1, 0, .08, .06, 'dark', seg=10), [m.push((0, .6, 0), rz=a) or m.box(0, .38, 0, .05, .14, .05, 'orange', .01) or m.pop() for a in (-90, -45, 0, 45, 90)]))
icon('weigh', lambda m: (m.box(0, .06, 0, .84, .20, .5, 'silver', .05), m.box(0, .26, 0, .60, .04, .42, 'white', .02), quad(m, 0, .11, .255, .34, .10, 'neong'), packet(m, 0, .30, 0, .34)))
icon('boxno', lambda m: (m.box(0, .05, 0, .66, .5, .5, 'sand', .02), [m.push((0, .32, .32), rz=a) or m.box(0, -.42, 0, .13, .84, .08, 'red', .03) or m.pop() for a in (-45, 45)]))
icon('print', lambda m: (m.box(0, .12, 0, .9, .40, .5, 'blue', .05), m.box(0, .52, -.08, .7, .20, .3, 'navy', .03), m.push((0, .24, .28), rx=60), m.box(0, 0, 0, .56, .42, .02, 'white', .005), [quad(m, -.16 + i * .16, .10, .012, .12, .16, c) for i, c in enumerate(('red', 'yellow', 'cyan'))], m.pop()))
icon('pen', lambda m: (m.push((0, .5, 0), rz=-38), m.box(0, -.22, 0, .17, .56, .17, 'yellow', .02), m.box(0, .34, 0, .18, .08, .18, 'silver', .01), m.box(0, .42, 0, .17, .11, .17, 'gum', .04), m.pyramid(0, -.22, 0, .17, -.18, .17, 'sand'), m.pop()))
icon('album', lambda m: (m.push((0, .06, 0), ry=-12), m.box(0, 0, 0, .72, .86, .18, 'purple', .04), m.box(-.31, -.01, 0, .10, .88, .20, 'gold', .02), quad(m, .05, .28, .092, .42, .40, 'cream'), m.extrude(star(5, .15, .07), .03, 'orange', (.05, .48, .11), .008), m.pop()))
icon('van', lambda m: (m.box(-.14, .2, 0, .72, .56, .42, 'white', .04), m.box(.36, .2, 0, .32, .34, .40, 'orange', .06), m.box(.44, .36, 0, .16, .15, .42, 'glass', .01), packet(m, -.14, .28, .22, .24), [m.push((x, .16, .2), rx=90) or m.cyl(0, -.04, 0, .13, .08, 'black', seg=12) or m.cyl(0, .04, 0, .06, .02, 'silver', seg=8) or m.pop() for x in (-.28, .34)]))
icon('news', lambda m: (m.box(0, .22, 0, .92, .62, .12, 'white', .14), m.push((-.22, .24, 0), rz=205), m.extrude([(-.10, 0), (.10, 0), (0, .24)], .12, 'white', bevel=.01), m.pop(), [m.sphere(x, .53, .07, .06, 'purple', 9) for x in (-.24, 0, .24)]))
icon('paint', lambda m: (m.push((0, .5, 0), rx=90), m.cyl(0, -.05, 0, .44, .10, 'sand', seg=22, base=True), m.pop(), [m.sphere(.27 * math.cos(a), .5 + .27 * math.sin(a), .06, .085, c, 9, .8) for a, c in ((.3, 'red'), (1.3, 'yellow'), (2.3, 'green'), (3.3, 'blue'), (4.3, 'purple'))], m.sphere(.12, .32, .06, .07, 'dark', 8)))
icon('fun', lambda m: (m.push((-.16, .44, 0), ry=24, rz=8), m.box(0, -.24, 0, .46, .46, .46, 'red', .08), [m.sphere(x, y, .235, .05, 'white', 7) for x, y in ((-.11, .10), (.11, -.12), (0, -.01))], m.pop(), m.push((.26, .26, .16), ry=-20, rz=-12), m.box(0, -.18, 0, .32, .32, .32, 'cyan', .06), m.sphere(0, -.02, .165, .045, 'white', 7), m.pop()))
icon('bal', lambda m: (m.box(0, .02, 0, .44, .08, .3, 'gold', .02), m.cyl(0, .1, 0, .04, .66, 'gold', seg=9), m.box(0, .76, 0, .84, .06, .06, 'gold', .02), m.sphere(0, .84, 0, .07, 'gold', 9), [m.tube([(a * .38, .76, 0), (a * .38 - .15, .44, 0)], .012, 'silver', 4) or m.tube([(a * .38, .76, 0), (a * .38 + .15, .44, 0)], .012, 'silver', 4) or m.lathe(a * .38, 0, [(.04, .34), (.19, .44)], 'copper', 14) for a in (-1, 1)]))
LIST = OLD + ALL
