"""models.py -- les modeles de « La Montagne de braise ». Les outils (corps, armes, rochers, maisons, donjon) sont ceux du premier
jeu, games/corbeaux/assets/models.py, execute ici avec les couleurs de celui-ci ; s'y ajoutent la neige, l'ouvrage des nains, le
golem et le dragon. Seuls les modeles nommes dans les fichiers du jeu vont dans models.pak.
"""
import os
exec(compile(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../corbeaux/assets/models.py'), encoding='utf-8').read(), 'corbeaux/models.py', 'exec'))
ONLY_USED = True
CLIPS = CLIPS + ('dragon_idle', 'dragon_ready', 'dragon_talk', 'dragon_hit', 'dragon_ko', 'dragon_lie', 'dragon_getup', 'dragon_slash', 'dragon_swing', 'dragon_fire', 'dragon_roar')

# --- la neige ---------------------------------------------------------------------------------------------------------

def snowpine(name, h, n, c, s=1.0):
    m = new(name, s, ao=.9); trunk(m, .4, .09); m.pivot(1, 0, .4, 0, WIND)
    for i in range(n):
        k = i / n; r = .54 * (1 - k * .72); y = .28 + h * k; d = h / n * 1.35
        m.lathe(0, 0, [(r * .15, y - .02), (r, y), (r * .92, y + .06), (r * .28, y + d)], c, 9, True, False, True)
        m.lathe(0, 0, [(r * .80, y + .115), (r * .62, y + d * .46), (r * .30, y + d * .99), (0, y + d * 1.05)], 'white', 9, False, False)
    m.limb = 0
snowpine('snowpine_a', 1.6, 4, 'pine'); snowpine('snowpine_b', 2.0, 5, 'pine2'); snowpine('snowpine_c', 1.2, 3, 'pine', .85)
def snowrock(name, parts):
    m = new(name, ao=.6)
    for x, y, z, r, sy in parts: blob(m, x, y, z, r, 'rock', sy, 7); blob(m, x - r * .05, y + r * sy * .62, z - r * .05, r * .74, 'white', .42 * sy, 8)
snowrock('snowrock_a', [(0, .16, 0, .32, .8), (.28, .08, .14, .17, .8)]); snowrock('snowrock_b', [(0, .26, 0, .44, .9), (-.32, .10, .18, .22, .8), (.30, .12, -.1, .24, .9)])
snowrock('snowcliff', [(0, .55, 0, .66, 1.25), (-.34, .3, .26, .42, 1.1), (.36, .36, .2, .42, 1.2), (.1, 1.1, -.12, .42, .9)])
m = new('snowdrift', ao=.4); blob(m, 0, .02, 0, .42, 'white', .36, 10); blob(m, .3, .0, .1, .26, 'white', .34, 9)
m = new('snowbush', ao=.6); [blob(m, x, .15, z, r, 'foliage', .8, 8) for x, z, r in ((0, 0, .28), (.24, .08, .2), (-.22, .1, .21))]; [blob(m, x, .27, z, r, 'white', .5, 8) for x, z, r in ((0, 0, .22), (.24, .08, .15), (-.22, .1, .16))]
m = new('snowman', ao=.6); blob(m, 0, .24, 0, .30, 'white', .95, 10); blob(m, 0, .62, 0, .21, 'white', .95, 10); m.sphere(0, .90, 0, .155, 'white', 10); m.push((0, .90, .14), rx=86); m.cyl(0, 0, 0, .03, .18, 'orange', .004, 6); m.pop(); [m.sphere(a * .055, .945, .135, .02, 'black', 5) for a in (-1, 1)]; [m.sphere(0, y, .2, .022, 'black', 5) for y in (.56, .66)]; m.torus(0, .76, 0, .15, .04, 'red', 'y', 12, 5); m.cyl(0, 1.02, 0, .17, .03, 'dark', seg=10); m.cyl(0, 1.05, 0, .11, .15, 'dark', seg=10)
cottage('snowhouse_a', 2.0, 1.5, 'white'); cottage('snowhouse_b', 1.8, 1.5, 'white', 'cream', chim=False); cottage('snowinn', 2.9, 1.9, 'white', sign=True, h=1.25)
cottage('snowchapel', 1.6, 2.0, 'white', 'ivory', False); m = ALL[-1]; m.box(0, 1.9, .5, .5, .55, .5, 'ivory', .02); m.pyramid(0, 2.45, .5, .66, .7, .66, 'white'); m.box(0, 3.1, .5, .05, .34, .05, 'gold', 0); m.box(0, 3.26, .5, .2, .05, .05, 'gold', 0); m.box(0, 1.98, .76, .30, .36, .02, 'black', 0); m.lathe(0, .79, [(.10, 2.02), (.07, 2.10), (.05, 2.18), (0, 2.20)], 'gold', 9)
m = new('sled', ao=.5); [m.tube([(-.55, .04, b * .22), (.4, .04, b * .22), (.62, .12, b * .22), (.66, .26, b * .22)], .025, 'darkwood', 5) for b in (-1, 1)]; [m.box(-.42 + i * .2, .12, 0, .16, .04, .52, 'plank', .01) for i in range(5)]; m.box(-.2, .16, 0, .42, .22, .36, 'thatch', .05)
m = new('icefall', ao=.8)
for i in range(9): x = -1.3 + i * .325; h = 1.55 + .35 * math.sin(i * 2.3); z = -.12 + .10 * math.cos(i * 1.7); m.push((x, 0, z)); m.lathe(0, 0, [(.24, 0), (.20, .25), (.155, h * .55), (.20, h * .9), (0, h * 1.02)], 'ice', 7, False, False); m.pop()
[m.lathe(-1.15 + i * .46, .16, [(0, .55 + .2 * (i % 3)), (.055, 1.35), (.02, 1.6)], 'crystal', 6, False) for i in range(6)]; blob(m, 0, .02, .28, .5, 'white', .3, 10); blob(m, -.8, .02, .24, .42, 'white', .34, 9); blob(m, .85, .02, .22, .45, 'white', .3, 9)
m = new('icespike', ao=.5); [m.push((x, 0, z), rz=a, rx=b) and m.lathe(0, 0, [(r, 0), (r * .8, h * .3), (0, h)], 'ice', 6, True, False) and m.pop() for x, z, r, h, a, b in ((0, 0, .17, .85, 4, 0), (.18, .1, .11, .5, -22, 10), (-.17, .06, .12, .6, 20, 4), (.02, -.15, .1, .45, 0, -20))]
m = new('cage', ao=.4); m.box(0, 0, 0, .9, .07, .9, 'darkwood', .01); [m.box(x * .43, 1.05, 0, .07, .07, .94, 'darkwood', .01) and m.box(0, 1.05, x * .43, .94, .07, .07, 'darkwood', .01) for x in (-1, 1)]; m.box(0, 1.05, 0, .05, .05, .9, 'wood', .01); [m.cyl(x * .42, .06, z * .42, .028, 1.0, 'wood', seg=5) for x in (-1, -.5, 0, .5, 1) for z in (-1, -.5, 0, .5, 1) if (abs(x) == 1 or abs(z) == 1) and not (z == 1 and abs(x) < 1)]; m.pivot(1, -.42, 0, .42, DOOR); [m.cyl(x * .42, .06, .42, .028, 1.0, 'wood', seg=5) for x in (-.5, 0, .5)]; m.limb = 0
m = new('totem', ao=.5); m.cyl(0, 0, 0, .13, 1.15, 'bark', .11, 8); [m.sphere(0, y, .04, .16, c, 8, .8) for y, c in ((.45, 'rock'), (.8, 'goblin'))]; [m.sphere(a * .06, .84, .17, .03, 'black', 5) for a in (-1, 1)]; [m.push((0, 1.12, 0), rz=a * 50) and m.cyl(0, 0, 0, .04, .42, 'ivory', .01, 6) and m.pop() for a in (-1, 1)]
# la tour du guet, trois cases sur trois, son toit perdu et sa cloche
m = new('tower', ao=1.2); q = random.Random(4)
for j in range(15):
    y = j * .165; n = 16
    for i in range(n):
        a = (i + .5 * (j % 2)) / n * 2 * math.pi
        if y > 1.5 and math.sin(a * 1.0 + .6) > .25 + (2.5 - y) * .9: continue
        m.push((0, y, 0), ry=math.degrees(a)); m.box(0, 0, 1.12, .43, .158, .30 + .03 * q.random(), 'stone' if q.random() < .7 else 'rock', .018); m.pop()
m.cyl(0, 0, 0, 1.05, 1.62, 'dcap', seg=16); m.cyl(0, 1.62, 0, 1.02, .02, 'white', seg=16); m.box(0, 0, 1.22, .62, .95, .16, 'dcap', .02); m.box(0, 0, 1.25, .46, .82, .14, 'black', 0); m.box(0, .95, 1.27, .78, .14, .2, 'stone', .02)
[blob(m, 1.18 * math.cos(a), .03, 1.18 * math.sin(a), .24, 'white', .5, 7) for a in (.3, 1.0, 2.3, 3.2, 4.1, 5.2)]
[m.box(a * .34, 1.62, -.1, .08, 1.05, .08, 'darkwood', .01) for a in (-1, 1)]; m.box(0, 2.64, -.1, .9, .09, .12, 'darkwood', .01)

# --- les cloches et l'ouvrage des nains --------------------------------------------------------------------------------

def bell(m, x, y, z, s, c='gold', band='rune'): m.lathe(x, z, [(.20 * s, y), (.215 * s, y + .03 * s), (.15 * s, y + .12 * s), (.12 * s, y + .27 * s), (.05 * s, y + .33 * s), (0, y + .335 * s)], c, 12, True); m.lathe(x, z, [(.158 * s, y + .125 * s), (.148 * s, y + .165 * s)], band, 12, False); m.sphere(x, y - .02 * s, z, .045 * s, 'dark', 6); m.torus(x, y + .37 * s, z, .045 * s, .014 * s, c, 'z', 10, 5)
for n, c, b in (('bell_eau', 'silver', 'crystal'), ('bell_vent', 'gold', 'rune'), ('bell_pierre', 'dstone', 'ember')):
    m = new(n, ao=.2); m.box(0, 0, 0, .34, .10, .34, 'dcap', .02); bell(m, 0, .16, 0, 1.4, c, b)
for n, b in (('stand_eau', 'crystal'), ('stand_vent', 'rune'), ('stand_pierre', 'ember')):
    m = new(n, ao=.6); m.box(0, 0, 0, .74, .14, .74, 'dcap', .02); m.box(0, .14, 0, .50, .46, .50, 'dstone', .04, .86); m.box(0, .60, 0, .60, .09, .60, 'dcap', .02); m.box(0, .24, .25, .16, .22, .03, b, 0); m.box(0, .31, .265, .28, .05, .02, b, 0)
    [m.box(a * .24, .69, 0, .05, .55, .05, 'dark', .01) for a in (-1, 1)]; m.box(0, 1.22, 0, .56, .06, .08, 'dark', .01); m.cyl(0, 1.10, 0, .012, .14, 'dark', seg=4)
m = new('karn_gate', ao=1.2)      # cinq cases de large, adossee a la falaise ; le vantail monte (herse)
for a in (-1, 1): m.box(a * 1.55, 0, 0, .95, 2.35, .85, 'dstone', .05); m.box(a * 1.55, 2.35, 0, 1.10, .16, 1.0, 'dcap', .03); m.box(a * 1.55, 0, .12, 1.08, .24, .85, 'dcap', .03); [m.box(a * 1.55, .55 + i * .55, .44, .34 - .06 * i, .10, .03, 'rune', 0) for i in range(3)]; blob(m, a * 1.55, 2.52, 0, .5, 'white', .28, 9)
m.box(0, 1.75, 0, 2.3, .72, .80, 'dstone', .05); m.box(0, 2.47, 0, 2.5, .14, .95, 'dcap', .03); blob(m, 0, 2.6, 0, .8, 'white', .2, 10); m.prism(0, 2.6, -.1, 1.8, .55, .5, 'dstone', .05); m.box(0, 0, -.28, 2.2, 1.75, .1, 'black', 0)
m.torus(0, 2.12, .41, .22, .035, 'rune', 'z', 20, 5); [m.push((0, 2.12, .42), rz=i * 120) and m.box(0, .02, 0, .05, .18, .03, 'rune', 0) and m.pop() for i in range(3)]
m.pivot(1, 0, 0, 0, GATE); m.box(0, 0, .02, 2.14, 1.72, .22, 'slate', .02); [m.box(x, .1, .14, .07, 1.5, .03, 'dark', 0) for x in (-.7, 0, .7)]; [m.box(0, y, .14, 2.0, .08, .04, 'dark', 0) for y in (.35, 1.3)]; [m.sphere(x, .82, .15, .10, c, 9, 1, True) for x, c in ((-.35, 'crystal'), (0, 'rune'), (.35, 'ember'))]; m.limb = 0
m = new('statue', ao=.8)          # un roi nain de pierre, appuye sur sa hache
m.box(0, 0, 0, .86, .26, .86, 'dcap', .03); m.box(0, .26, 0, .62, .62, .46, 'dstone', .08, .9); m.box(0, .84, 0, .74, .34, .44, 'dstone', .08); m.sphere(0, 1.36, .02, .22, 'dstone', 10); m.pyramid(0, .72, .26, .34, .01, .12, 'stone'); m.push((0, 1.26, .18), rx=-172); m.pyramid(0, 0, 0, .34, .55, .16, 'stone'); m.pop(); m.lathe(0, 0, [(.24, 1.42), (.20, 1.56), (0, 1.64)], 'dcap', 10); [m.push((a * .22, 1.48, 0), rz=-a * 50) and m.cyl(0, 0, 0, .045, .24, 'ivory', .01, 6) and m.pop() for a in (-1, 1)]
m.box(0, .26, .36, .06, .82, .06, 'darkwood', .01); [m.box(a * .16, .82, .36, .26, .30, .05, 'silver', .02) for a in (-1, 1)]; [m.box(a * .32, .84, .22, .16, .16, .34, 'dstone', .04) for a in (-1, 1)]
m = new('furnace', ao=1.0); stones(m, 1.9, 1.25, 1.1, 'dstone', 6); m.box(0, 1.25, 0, 2.05, .14, 1.25, 'dcap', .03); stones(m, .8, .9, .7, 'dstone', 9, y0=1.39); m.box(0, .22, .54, .92, .66, .08, 'dcap', .02); m.box(0, .28, .57, .74, .52, .06, 'ember', 0); m.box(0, .28, .61, .5, .26, .03, 'flame', 0); [m.box(x, .24, .66, .04, .60, .04, 'dark', 0) for x in (-.25, 0, .25)]
m = new('anvil', ao=.5); m.cyl(0, 0, 0, .27, .30, 'bark', .25, 10); m.box(0, .30, 0, .26, .10, .20, 'dark', .02); m.box(0, .40, 0, .48, .15, .24, 'slate', .02); m.push((.24, .475, 0), rz=-90); m.cyl(0, 0, 0, .075, .24, 'slate', .01, 8); m.pop(); m.box(-.05, .55, 0, .34, .03, .06, 'ember', 0)
m = new('crystals', ao=.3); [m.push((x, 0, z), rz=a, rx=b) and m.lathe(0, 0, [(r, 0), (r * 1.1, h * .65), (0, h)], 'crystal', 6, True, False) and m.pop() for x, z, r, h, a, b in ((0, 0, .11, .72, 3, 0), (.17, .08, .08, .45, -25, 8), (-.16, .05, .085, .5, 22, 5), (.05, -.14, .07, .4, -6, -22))]; blob(m, 0, .02, 0, .27, 'rock', .4, 7)
m = new('minecart', ao=.6); m.push((0, .16, 0)); m.box(0, 0, 0, .86, .08, .56, 'dark', .01); [m.box(0, .08, b * .27, .86, .36, .05, 'slate', .01) for b in (-1, 1)]; [m.box(a * .42, .08, 0, .05, .36, .54, 'slate', .01) for a in (-1, 1)]; [blob(m, x, .40, z, .17, c, .8, 7) for x, z, c in ((-.2, 0, 'rock'), (.16, .08, 'char'), (.12, -.1, 'rock'))]; m.pop(); [m.torus(a * .26, .11, b * .30, .085, .03, 'dark', 'z', 12, 5) for a in (-1, 1) for b in (-1, 1)]
m = new('rails', ao=0); [m.box(-.38 + i * .25, .005, 0, .10, .035, .82, 'darkwood', .005) for i in range(4)]; [m.box(0, .04, b * .30, 1.0, .045, .05, 'slate', 0) for b in (-1, 1)]
m = new('beam', ao=.6, ground=0); [m.box(a * .92, 0, 0, .16, 1.30, .18, 'darkwood', .02) for a in (-1, 1)]; m.box(0, 1.28, 0, 2.2, .17, .2, 'wood', .02)
m = new('winch', ao=.5); m.box(0, 0, 0, .7, .10, .6, 'dcap', .02); [m.box(a * .28, .10, 0, .08, .60, .20, 'darkwood', .01) for a in (-1, 1)]; m.push((-.3, .55, 0), rz=-90); m.cyl(0, 0, 0, .13, .60, 'wood', seg=10, base=True); m.cyl(0, .10, 0, .15, .38, 'thatch', seg=10); m.pop(); m.box(.40, .50, 0, .06, .10, .10, 'dark', 0)
m = new('span', ao=.6, ground=0)          # le pont mobile : deux cases de large, trois de long
m.pivot(1, 0, 0, 0, GATE); m.push((0, -1.15, 0))
for i in range(11): m.box(0, -.04, -1.42 + i * .284, 1.92, .10, .265, ('wood', 'plank', 'plank2')[i % 3], .012)
[m.box(a * .93, .0, 0, .12, .15, 3.05, 'dark', .02) for a in (-1, 1)]; [m.box(a * .93, .1, z, .12, .42, .12, 'dstone', .02) for a in (-1, 1) for z in (-1.35, 0, 1.35)]; m.pop(); m.limb = 0
m = new('lectern', ao=.4); m.box(0, 0, 0, .44, .08, .36, 'dcap', .02); m.box(0, .08, 0, .13, .62, .13, 'darkwood', .02); m.push((0, .74, 0), rx=24); m.box(0, 0, 0, .56, .05, .40, 'wood', .01); m.box(-.13, .05, 0, .24, .045, .32, 'ivory', .01); m.box(.13, .05, 0, .24, .045, .32, 'ivory', .01); m.pop()
m = new('hoard', ao=.6); m.lathe(0, 0, [(1.0, 0), (.72, .16), (.35, .34), (0, .42)], 'gold', 14, smooth=False); q = random.Random(2)
for i in range(46): a, r = q.random() * 6.28, q.random() ** .5 * .98; m.push((r * math.cos(a), .40 * (1 - r) + .01, r * math.sin(a)), rx=q.uniform(-30, 30), rz=q.uniform(-30, 30)); m.cyl(0, 0, 0, .065, .02, 'gold' if i % 6 else 'silver', seg=8); m.pop()
[m.sphere(.55 * math.cos(a), .22, .55 * math.sin(a), .07, c, 6, 1, True) for a, c in ((.4, 'red'), (1.9, 'neonb'), (3.6, 'green'), (5.1, 'purple'))]
m = new('emberrock', ao=.5); [blob(m, x, y, z, r, 'char', sy, 7) for x, y, z, r, sy in ((0, .2, 0, .38, .95), (.28, .1, .16, .2, .8))]; [m.push((0, .2, 0), ry=a) and m.box(0, -.10, .33, .05, .26, .06, 'ember', 0) and m.pop() for a in (10, 95, 200)]
m = new('stalagmite', ao=.6); [m.push((x, 0, z), rz=a) and m.lathe(0, 0, [(r, 0), (r * .62, h * .35), (0, h)], 'char', 7, True, False) and m.pop() for x, z, r, h, a in ((0, 0, .32, 1.35, 2), (.28, .14, .2, .7, -8), (-.26, .1, .18, .6, 8))]
m = new('ingot', ao=.2); m.box(0, 0, 0, .46, .14, .20, 'crystal', .03, .8)
m = new('brazier', ao=.4); m.cyl(0, 0, 0, .20, .06, 'dark', .16, 8); m.cyl(0, .06, 0, .05, .42, 'dark', seg=6); m.lathe(0, 0, [(.06, .46), (.27, .62), (.29, .70), (.24, .70)], 'dark', 10); flame(m, 0, .66, 0, 1.8)

# --- les personnages ---------------------------------------------------------------------------------------------------

def dwarf(name, extra=None, **q):
    m = new(name, .42, ao=.35); m.ground = 0; m.scale = .42; character(m, 'ba', 'Barbarian', skip=('BearHat',), **q); beard(m, 'autumn2'); m.sphere(0, 1.18, .30, .24, 'autumn2', 9, 1.1)
    if extra: extra(m)
    fix(m)
def horns(m): head(m); m.lathe(0, 0, [(.60, 1.84), (.55, 2.05), (.32, 2.26), (0, 2.34)], 'slate', 12); m.torus(0, 1.86, 0, .58, .05, 'gold', 'y', 16, 5); [m.push((a * .52, 1.98, 0), rz=-a * 48) and m.cyl(0, 0, 0, .10, .42, 'ivory', .015, 8) and m.pop() for a in (-1, 1)]
dwarf('dwarf', horns)
cast('hero_priest', 'ma', 'Mage', skip=('Hat',), recolor={(None, 1, 0): 'autumn2', (None, 0, 1): 'plaster', (None, 7, 1): 'gold', (None, 2, 2): 'gold'})
cast('mayor', 'ma', 'Mage', lambda m: apron(m, 'cream'), skip=('Hat', 'Cape'), recolor={(None, 1, 0): 'silver', (None, 0, 1): 'brick', (None, 7, 1): 'bark'})
cast('child', 'ro', 'Rogue', skip=('Cape',), recolor={(None, 0, 1): 'red', (None, 1, 1): 'plank2'}); m = ALL[-1]; m.piv[0] = [B * .78, 0, 0, 100]
cast('huntress', 'ra', 'Ranger', recolor={(None, 0, 1): 'white', (None, 1, 0): 'autumn2'})
def founder(m): head(m); m.lathe(0, 0, [(.60, 1.30), (.60, 1.75), (.40, 2.14), (0, 2.28)], 'char', 12); m.torus(0, 1.98, .02, .50, .03, 'rune', 'y', 18, 5); worn(m, 'chest'); bell(m, 0, .66, .36, .9)
cast('founder', 'ma', 'Mage', founder, skip=('Hat',), recolor={(None, 1, 0): 'black', (None, 0, 1): 'die', (None, 7, 1): 'char', (None, 2, 2): 'ember'})
def ghost(m): horns(m); beard(m, 'ivory'); m.sphere(0, 1.16, .30, .23, 'ivory', 9, 1.1)
cast('dorin', 'sk', 'Skeleton_Warrior', ghost, bones=True)
def imp(m):
    head(m); [m.push((a * .30, 1.98, .05), rz=-a * 24, rx=-10) and m.cyl(0, 0, 0, .09, .38, 'char', .01, 7) and m.pop() for a in (-1, 1)]; [m.sphere(a * .16, 1.64, .44, .09, 'flame', 7) for a in (-1, 1)]
    worn(m, 'chest'); [m.push((x, .95 - i * .12, -.32), rx=-55) and m.pyramid(0, 0, 0, .16, .34, .10, 'ember') and m.pop() for i, x in enumerate((0, .12, -.12))]
cast('imp', 'ro', 'Rogue', imp, skip=('Cape',), recolor={(None, 0, 0): 'ember', (None, 1, 0): 'ember', (None, 0, 1): 'char', (None, 1, 1): 'black'}); ALL[-1].piv[0] = [B * .84, 0, 0, 100]
def golem(name, c, top, eye, s):
    m = new(name, s, ao=.35); m.ground = 0; m.scale = s; character(m, 'kn', 'Knight', only=('Nothing',))
    for j, bx in (('hips', (0, .34, 0, .56, .26, .42)), ('chest', (0, .62, 0, .92, .62, .60)), ('head', (0, 1.30, .04, .62, .50, .54)), ('upperarm.l', (.40, .94, 0, .32, .32, .34)), ('upperarm.r', (-.40, .94, 0, .32, .32, .34)), ('lowerarm.l', (.70, .90, 0, .40, .42, .42)), ('lowerarm.r', (-.70, .90, 0, .40, .42, .42)),
                  ('hand.l', (.98, .88, 0, .26, .46, .46)), ('hand.r', (-.98, .88, 0, .26, .46, .46)), ('upperleg.l', (.18, .26, 0, .26, .26, .30)), ('upperleg.r', (-.18, .26, 0, .26, .26, .30)), ('foot.l', (.18, 0, .05, .32, .22, .42)), ('foot.r', (-.18, 0, .05, .32, .22, .42))): worn(m, j); m.box(*bx, c, .06)
    worn(m, 'head'); [m.box(a * .15, 1.52, .31, .13, .09, .03, eye, 0) for a in (-1, 1)]; m.box(0, 1.79, 0, .5, .09, .44, top, .03); worn(m, 'chest'); [m.box(a * .30, 1.22, 0, .34, .08, .5, top, .03) for a in (-1, 1)]; m.torus(0, .94, .31, .15, .03, eye, 'z', 14, 5); m.box(0, .88, .31, .05, .13, .02, eye, 0); fix(m)
golem('golem', 'rock', 'white', 'crystal', .78); golem('golem_forge', 'char', 'dcap', 'ember', .82)
hold('h_frostblade', None, None, extra=lambda m: (m.box(0, -.10, 0, .07, .26, .07, 'darkwood', .01), m.box(0, .14, 0, .34, .07, .10, 'silver', .01), m.box(0, .20, 0, .15, .86, .05, 'crystal', .01, .8), m.push((0, 1.06, 0)), m.pyramid(0, 0, 0, .12, .16, .04, 'crystal'), m.pop()))
hold('h_hammer', 't', 'hammer')

# --- le dragon : ses os a lui -------------------------------------------------------------------------------------------

BD = dict(body=(None, (0, .5, -.1)), neck=('body', (0, .95, .45)), head=('neck', (0, 1.62, .95)), jaw=('head', (0, 1.58, 1.0)), wl=('body', (.38, 1.05, 0)), wr=('body', (-.38, 1.05, 0)), wl2=('wl', (1.15, 1.45, -.1)), wr2=('wr', (-1.15, 1.45, -.1)), t1=('body', (0, .45, -.75)), t2=('t1', (0, .30, -1.45)), al=('body', (.36, .72, .5)), ar=('body', (-.36, .72, .5)))
ids = {k: rig.bone('dr.' + k, 'dr.' + p if p else None, c) for k, (p, c) in BD.items()}
DS = 1.22; m = new('dragon', DS, ao=.6); m.ground = 0; m.scale = DS
def on(k): m.limb = ids[k]
on('body'); m.push((0, .72, -.15), rx=-16); m.sphere(0, 0, 0, .62, 'dscale', 14, .92); m.pop(); m.push((0, .70, .10), rx=-12); m.sphere(0, 0, 0, .52, 'dbelly', 12, .95); m.pop()
for a in (-1, 1): m.sphere(a * .44, .40, -.22, .34, 'dscale', 10, 1.1); m.box(a * .48, 0, .02, .30, .14, .52, 'dscale', .05); [m.push((a * .48 + (i - 1) * .10, .02, .28)) and m.pyramid(0, 0, 0, .07, .10, .10, 'ivory') and m.pop() for i in range(3)]
for i, (y, z, s) in enumerate(((1.30, -.10, .22), (1.18, -.42, .20), (.92, -.68, .16))): m.push((0, y, z), rx=-30 - i * 22); m.pyramid(0, 0, 0, .08, s * 1.3, s, 'char'); m.pop()
on('neck'); m.tube([(0, .92, .38), (0, 1.22, .62), (0, 1.45, .76), (0, 1.66, .84)], .24, 'dscale', 10); m.tube([(0, .90, .52), (0, 1.18, .74), (0, 1.40, .88), (0, 1.54, .94)], .17, 'dbelly', 8); [m.push((0, y, z), rx=-52) and m.pyramid(0, 0, 0, .07, .22, .18, 'char') and m.pop() for y, z in ((1.28, .48), (1.52, .60), (1.74, .66))]
on('head'); m.sphere(0, 1.76, .96, .32, 'dscale', 12, .88); m.box(0, 1.62, 1.24, .38, .22, .46, 'dscale', .08, .86); [m.sphere(a * .10, 1.84, 1.44, .05, 'char', 6) for a in (-1, 1)]
for a in (-1, 1): m.sphere(a * .20, 1.90, 1.15, .085, 'rune', 9); m.box(a * .235, 1.86, 1.215, .025, .10, .05, 'black', 0); m.push((a * .20, 1.96, 1.15), rz=-a * 20); m.box(0, 0, 0, .22, .06, .18, 'dscale', .02); m.pop(); m.push((a * .16, 1.98, .82), rx=-52, rz=-a * 14); m.cyl(0, 0, 0, .075, .56, 'ivory', .008, 8); m.pop(); m.push((a * .30, 1.80, .80), rz=-a * 70, rx=-30); m.pyramid(0, 0, 0, .18, .30, .05, 'dwing'); m.pop(); [m.pyramid(a * .15, 1.56, 1.26 + i * .10, .05, .08, .05, 'white') for i in range(2)]
on('jaw'); m.box(0, 1.50, 1.20, .34, .10, .46, 'dscale', .04); m.box(0, 1.585, 1.20, .22, .03, .38, 'ember', .01)
for s, (w, w2) in ((1, ('wl', 'wl2')), (-1, ('wr', 'wr2'))):
    on(w); A, Bq, C, E = (s * .34, 1.05, .05), (s * 1.15, 1.45, -.10), (s * 1.02, .88, -.55), (s * .34, .72, -.45); m.tube([A, Bq], .055, 'dscale', 7); m.faces([[A, Bq, C, E], [E, C, Bq, A]], 'dwing')
    on(w2); F, H = (s * 1.95, 1.72, -.35), (s * 1.62, 1.02, -.80); m.tube([Bq, F], .042, 'dscale', 6); m.tube([Bq, C], .03, 'dscale', 5); m.tube([Bq, H], .03, 'dscale', 5); m.faces([[Bq, F, H, C], [C, H, F, Bq]], 'dwing')
on('t1'); m.tube([(0, .52, -.55), (0, .36, -1.0), (0, .28, -1.5)], .25, 'dscale', 9); [m.push((0, y, z), rx=-20) and m.pyramid(0, 0, 0, .07, .18, .17, 'char') and m.pop() for y, z in ((.72, -.85), (.56, -1.2))]
on('t2'); m.tube([(0, .28, -1.45), (.06, .25, -1.85), (.16, .28, -2.2)], .15, 'dscale', 8); m.push((.18, .28, -2.2), rx=-90, ry=10); m.pyramid(0, 0, 0, .34, .34, .09, 'char'); m.pop()
for s, k in ((1, 'al'), (-1, 'ar')): on(k); m.tube([(s * .34, .74, .46), (s * .42, .58, .70), (s * .36, .58, .90)], .08, 'dscale', 7); m.sphere(s * .35, .59, .93, .10, 'dscale', 7); [m.push((s * .35 + (i - 1) * .06, .55, 1.0), rx=70) and m.pyramid(0, 0, 0, .04, .10, .04, 'ivory') and m.pop() for i in range(3)]
fix(m); m.limb = 0
sn, keys = rig.sn, lambda u, *k: float(rig.keys(u, *k))
def wings(a, b=0): return {'dr.wl': [('z', a)], 'dr.wr': [('z', -a)], 'dr.wl2': [('z', b)], 'dr.wr2': [('z', -b)]}
def dragon_clips():
    X = rig.xclip; up = lambda u: keys(u, (0, 0), (.3, 1), (.75, 1), (1, 0))
    rest = lambda u, k=1: {'dr.body': [('m', (0, .02 * sn(u), 0))], 'dr.neck': [('y', 9 * k * sn(u)), ('x', 4 * sn(u, 1, .2))], 'dr.head': [('y', 8 * k * sn(u, 1, .1)), ('z', 5 * sn(u))], 'dr.t1': [('y', 14 * sn(u))], 'dr.t2': [('y', 18 * sn(u, 1, -.15))], **wings(-10 + 7 * sn(u), -12 + 6 * sn(u, 1, -.1)), 'dr.jaw': [('x', 3)]}
    X('dragon_idle', 3.0, rest)
    X('dragon_ready', 2.0, lambda u: {**rest(u, .5), **wings(14 + 9 * sn(u), 8 + 6 * sn(u, 1, -.1)), 'dr.jaw': [('x', 12 + 4 * sn(u))]})
    X('dragon_talk', 1.6, lambda u: {**rest(u, .4), 'dr.jaw': [('x', 10 + 9 * sn(u, 3))], 'dr.head': [('x', 4 * sn(u, 2)), ('y', 6 * sn(u))]})
    X('dragon_roar', 1.8, lambda u: {'dr.body': [('x', -10 * up(u))], 'dr.neck': [('x', -20 * up(u))], 'dr.head': [('x', -16 * up(u)), ('y', 6 * sn(u, 8))], 'dr.jaw': [('x', 40 * up(u))], **wings(keys(u, (0, -10), (.3, 34), (.75, 28 + 5 * sn(u, 6)), (1, -10)), 12), 'dr.t1': [('y', 26 * sn(u, 2))]}, False)
    X('dragon_fire', 2.2, lambda u: {'dr.neck': [('x', keys(u, (0, 0), (.22, -26), (.38, 22), (.85, 20), (1, 0))), ('y', 24 * sn(max(0, u - .38), 1.7))], 'dr.head': [('x', keys(u, (0, 0), (.22, -10), (.38, 12), (.85, 12), (1, 0)))], 'dr.jaw': [('x', keys(u, (0, 0), (.22, 4), (.38, 36), (.85, 36), (1, 0)))], **wings(keys(u, (0, -10), (.25, 24), (.5, -4), (1, -10)), 6), 'dr.t1': [('y', 12 * sn(u))]}, False)
    X('dragon_hit', .6, lambda u: {'dr.body': [('z', 8 * sn(u, 2) * (1 - u))], 'dr.neck': [('y', 30 * sn(u, 1.5) * (1 - u))], 'dr.jaw': [('x', 22 * (1 - u))], **wings(-10 + 30 * (1 - u) * abs(sn(u, 2)), 0)}, False)
    bite = lambda u: {'dr.body': [('m', (0, 0, .28 * keys(u, (0, 0), (.25, -.5), (.45, 1), (1, 0))))], 'dr.neck': [('x', keys(u, (0, 0), (.25, -24), (.45, 34), (1, 0)))], 'dr.head': [('x', keys(u, (0, 0), (.25, -8), (.45, 10), (1, 0)))], 'dr.jaw': [('x', keys(u, (0, 0), (.25, 34), (.42, 36), (.5, 0), (1, 0)))], **wings(keys(u, (0, 0), (.3, 26), (1, 0)), 0)}
    X('dragon_slash', .9, bite, False)
    X('dragon_swing', .9, lambda u: {'dr.body': [('z', keys(u, (0, 0), (.25, -10), (.5, 9), (1, 0)))], 'dr.al': [('x', keys(u, (0, 0), (.25, -70), (.48, 40), (1, 0)))], 'dr.ar': [('x', keys(u, (0, 0), (.35, -70), (.58, 40), (1, 0)))], 'dr.neck': [('x', keys(u, (0, 0), (.25, -14), (.5, 12), (1, 0)))], 'dr.jaw': [('x', 20 * up(u))], **wings(18 * up(u), 4)}, False)
    die = lambda k, u=0: {'dr.body': [('m', (0, -.16 * k, 0)), ('z', 10 * k)], 'dr.neck': [('x', 62 * k), ('y', 16 * k)], 'dr.head': [('x', -34 * k), ('z', 24 * k + 2 * sn(u))], 'dr.jaw': [('x', 16 * k)], **wings(-10 - 34 * k, -34 * k), 'dr.t1': [('y', 20 * k + 6 * sn(u, 2) * k)], 'dr.t2': [('y', 26 * k)]}
    def fall(u):
        k = keys(u, (0, 0), (.62, .15), (.86, 1), (1, 1)); d = die(k); d['dr.body'] = [('z', 9 * sn(u, 2.5) * (1 - k))] + d['dr.body']; d['dr.neck'] = [('y', 26 * sn(u, 2) * (1 - k))] + d['dr.neck']; return d
    X('dragon_ko', 2.6, fall, False); X('dragon_lie', 2.0, lambda u: die(1, u)); X('dragon_getup', 1.2, lambda u: die(1 - keys(u, (0, 0), (1, 1))), False)
_build = rig.build_clips
def build_clips(): _build(); dragon_clips()
rig.build_clips = build_clips
# --- les icones des sacs (celles du premier jeu servent aussi) ---
m = new('i_balm', ao=.2); m.cyl(0, 0, 0, .25, .24, 'ice', .23, 18); m.cyl(0, .24, 0, .26, .07, 'silver', .26, 18); m.sphere(0, .33, 0, .10, 'crystal', 10, .6)
m = new('i_soup', ao=.2); m.sphere(0, .20, 0, .22, 'plank2', 14); m.sphere(0, .44, 0, .12, 'plank2', 12); m.cyl(0, .54, 0, .045, .08, 'cream', seg=10); m.torus(0, .335, 0, .115, .025, 'die')
m = new('i_medal', ao=.2); m.push((0, .46, 0), rx=80); m.torus(0, 0, 0, .22, .018, 'gold'); m.pop(); m.push((0, .16, .05), rx=80); m.cyl(0, 0, 0, .17, .05, 'gold', .16, 18); m.sphere(0, .05, 0, .07, 'crystal', 10, .6); m.pop()
m = new('i_crank', ao=.2); m.push((0, 0, 0), rz=-18); m.cyl(0, 0, 0, .05, .34, 'dstone', seg=10); m.box(.14, .32, 0, .38, .07, .09, 'silver', .015); m.cyl(.29, .36, 0, .055, .30, 'plank2', seg=10); m.pop()
m = new('i_frostblade', ao=.2); m.push((0, 0, 0), ry=35); m.push((0, 0, 0), rz=-42); m.box(0, -.10, 0, .07, .26, .07, 'darkwood', .01); m.box(0, .14, 0, .34, .07, .10, 'silver', .01); m.box(0, .20, 0, .15, .86, .05, 'crystal', .01, .8); m.pyramid(0, 1.06, 0, .12, .16, .04, 'crystal'); m.pop(); m.pop()
frame_icons()
