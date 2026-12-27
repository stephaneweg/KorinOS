#!/usr/bin/env python3
"""pack.py -- src/apps/korinarcade/data/arcade.pak, avec les outils de Korinville (tools/korinville : meshlib, pakfile).

    KENNEY_KITS=~/kits python3 tools/korinarcade/pack.py [sortie] [nom...]     (~/kits : voir kaykit.py)
"""
import colorsys, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.join(HERE, '../korinville'))
import meshlib, pakfile
from meshlib import LAYER, P
meshlib.KIT.clear()
meshlib.KIT.update({'a': 'kenney_mini-arcade', 'sh': 'kenney_mini-shop_2.1', 'f': 'kenney_food-kit', 'k': 'kk_rest', 'u': 'kk_furn', 'p': 'kenney_mini-characters',
                    'r': 'kenney_road-block-kit_2.0', 'car': 'kenney_toy-car-kit', 'c': 'kenney_city-kit-commercial_2.1', 's': 'kenney_city-kit-suburban_20', 'co': 'kenney_coaster-kit', 'pr': 'kenney_prototype-kit'})
# les couleurs d'une borne : ses flancs, son meuble, son enseigne ; une variante par theme du studio, puis par rarete du marche
SKINS = ['ff9648 ee5a35 c23243 8e2030 ffe066', '46507e 2b3258 f0564f b02c3c ff6b6b', '8a5fd8 5b37a8 3a2a6e 251a4c 7fd4ff', 'a86a40 74422a 4fd0c4 2596a5 ffe066', '6fce60 3a9a4a 8a7a3a 5e5228 b8ff7a',
         'ffb0d4 f07cb0 fff3dc f0cf9c ff9cf0', 'd4dcec 98a2bc 5d9df0 3f62b8 7fd4ff', 'c8bcf6 8c7cd0 3d3f63 26284a 86f58a', 'ffd76a dc9a2c 6d7894 48506e ffe066', '8fe0f5 45acdc ffd34f f2a42e fff4c8',
         # les douze raretes
         'e0b070 a87038 7a4a30 4c2c1c ffdf8a', 'f4f5fa bcc2d8 f0564f b02c3c ff6b6b', '30323e 1c1d26 86f58a 3cb860 86f58a', 'ffe07a d8932a 8a5a20 5a3812 fff4c8', 'ff7ab0 c8407c 5d9df0 3f50b8 7fd4ff', '4a8a7a 2c5a50 e8d8a8 b89c5c ffe066',
         'f0705a a83a34 fff3dc e0c090 ffe066', '5d6cf0 3038a0 ffd34f e09a28 ffe066', 'a8b45a 6c7a34 5a4a30 382c1c b8ff7a', 'c87af0 7a3ab8 30244c 1c1430 ff9cf0', '7fd3f2 3888c0 f4f5fa b0bcd4 7fd4ff', 'ffc83a c87a18 c23243 7c1c2c fff4c8']
meshlib._c('skA', 56, *SKINS[0].split()[:2]); meshlib._c('skB', 57, *SKINS[0].split()[2:4]); meshlib._c('skM', 58, SKINS[0].split()[4], SKINS[0].split()[4], 255)
meshlib._c('screen', 59, '20264e', '141834', 0); meshlib._c('gum', 60, 'ff5fa8', 'd12f8e'); meshlib._c('greyhair', 61, 'eceaf2', 'b8b6c8')
O, V, G, B = (2, 2), (6, 2), (1, 2), (5, 2)
pakfile.TINTS = {}; pakfile.RAWVAR = {'a': 2}
pal, nvar = pakfile.layers()
hexc = pakfile.hexc
# les teintes des passants : tout ce qui n'est ni peau, ni cheveux bruns, ni gris tourne dans le cercle des couleurs
def turned(q, turn):
    q = q.copy()
    for r in range(4):
        for c in range(16):
            px = q[r * 64:(r + 1) * 64, c, :3].astype(float) / 255; h, l, s = colorsys.rgb_to_hls(*px[24])
            if s < .16 or (.03 < h < .125): continue
            for i in range(64): a, b, d = colorsys.rgb_to_hls(*px[i]); px[i] = colorsys.hls_to_rgb((a + turn) % 1, b, d)
            q[r * 64:(r + 1) * 64, c, :3] = (px * 255).round()
    return q
people = np.stack([turned(pal[LAYER['p']], t) for t in (.2, .42, .62, .82)])
skins = []
for sk in SKINS:
    q = pal[0].copy(); a = sk.split(); g = np.linspace(0, 1, 64)[:, None]
    for (n, t, b) in (('skA', a[0], a[1]), ('skB', a[2], a[3]), ('skM', a[4], a[4])): c, r = P[n][:2]; q[r * 64:(r + 1) * 64, c, :3] = (hexc(t) * (1 - g) + hexc(b) * g).round()
    skins.append(q)
at = LAYER['p'] + 1
pal = np.concatenate([pal[:1], np.stack(skins), pal[1:at], people, pal[at:]])
for k in LAYER: LAYER[k] += (0 if k == 'korin' else len(skins)) + (len(people) if LAYER[k] >= at else 0)
import models
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '../../src/apps/korinarcade/data/arcade.pak')
ms = [m for m in models.ALL if m.V and (not sys.argv[2:] or any(m.name.startswith(a) for a in sys.argv[2:]))]
names = [m.name for m in ms]; assert len(set(names)) == len(names), [n for n in names if names.count(n) > 1]
pakfile.write(out, ms, pal, {LAYER['korin'], LAYER['a'], LAYER['p']})
if '-v' in os.environ.get('PACK', ''):
    for m in ms: V = np.concatenate(m.V); print('%-14s %5d  %s %s' % (m.name, sum(len(i) for i in m.I), V.min(0).round(2), V.max(0).round(2)))
