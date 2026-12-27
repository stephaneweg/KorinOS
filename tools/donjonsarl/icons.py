"""icons.py -- lettres, petits dessins et icones de l'interface, repris de Korin Arcade (tools/korinarcade/models.py)."""
import math
from meshlib import *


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


def make(new):
    global icon, coin_, ticket_, face_, gear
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
    icon('market', lambda m: (m.push((.05, .55, 0), rz=-50), m.box(0, 0, 0, .52, .28, .28, 'brown', .05), [m.box(x, -.015, 0, .07, .31, .31, 'gold', .02) for x in (-.2, .2)], m.box(0, -.52, 0, .09, .56, .09, 'wood', .02), m.pop(), m.cyl(.15, 0, 0, .34, .1, 'darkwood', seg=16)))
    icon('prize', lambda m: (m.box(0, .05, 0, .7, .5, .7, 'gum', .02), m.box(0, .5, 0, .78, .16, .78, 'gum', .03), m.box(0, .05, 0, .16, .62, .79, 'yellow', 0), m.box(0, .05, 0, .79, .62, .16, 'yellow', 0), [m.push((a * .13, .74, 0), rz=a * -30) or m.torus(0, 0, 0, .12, .04, 'yellow', 'z', 14, 6) or m.pop() for a in (-1, 1)])); icon('door', lambda m: (m.box(0, 0, 0, .7, .95, .1, 'wood', .02), m.box(0, .05, .02, .54, .82, .1, 'darkwood', .02), m.sphere(.2, .45, .1, .045, 'gold', 8)))
    icon('gift', lambda m: ticket_(m, 'purple', 'lav')); icon('cup', lambda m: m.kit('f', 'cup-coffee', (0, 0, 0), 2.6)); icon('photo', lambda m: (m.box(0, .15, 0, .84, .56, .3, 'dark', .05), m.box(-.2, .7, 0, .24, .1, .2, 'dark', .02), m.push((0, .43, .15), rx=90), m.cyl(0, 0, 0, .2, .14, 'silver', seg=16), m.cyl(0, .14, 0, .14, .02, 'neonb', seg=16), m.pop()))
    icon('up', lambda m: (m.push((0, .5, 0)), m.extrude([(-.15, -.45), (.15, -.45), (.15, .02), (.36, .02), (0, .46), (-.36, .02), (-.15, .02)], .2, 'neong', bevel=.04), m.pop())); icon('card', lambda m: (m.push((0, .5, 0), rz=8), m.box(0, -.42, 0, .62, .84, .06, 'white', .03), quad(m, 0, -.32, .034, .48, .5, 'purple'), quad(m, 0, .24, .034, .48, .08, 'gold'), m.pop())); icon('crown', lambda m: (m.lathe(0, 0, [(.3, .2), (.38, .44)], 'gold', 14, True), [m.push(ry=i * 60) or m.pyramid(.34, .42, 0, .16, .3, .1, 'gold') or m.sphere(.35, .74, 0, .05, 'neonr', 7) or m.pop() for i in range(6)]))
    icon('rotate', lambda m: (m.torus(0, .5, 0, .32, .075, 'white', 'z', 22, 7, 20, 310), m.push((.33, .56, 0), rz=8), m.extrude([(-.2, -.02), (.2, -.02), (0, .26)], .14, 'white', bevel=.02), m.pop())); icon('crossw', lambda m: [m.push((0, .5, 0), rz=a) or m.box(0, -.42, 0, .2, .84, .16, 'white', .04) or m.pop() for a in (-45, 45)])
