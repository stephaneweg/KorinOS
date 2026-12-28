#!/usr/bin/env python3
"""pack.py -- src/apps/boostercie/data/booster.pak, avec les outils de Korinville (tools/korinville : meshlib, pakfile) et
les modeles communs de Korin Arcade (tools/korinarcade/models.py : la rue, les passants, les icones, quelques meubles).

    KENNEY_KITS=~/kits python3 tools/boostercie/pack.py [sortie] [nom...]     (~/kits : voir tools/korinarcade/kaykit.py)
"""
import colorsys, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path += [os.path.join(HERE, '../korinarcade'), os.path.join(HERE, '../korinville')]   # models.py : celui de l'arcade
import meshlib, pakfile
from meshlib import LAYER, P
meshlib.KIT.clear()
meshlib.KIT.update({'a': 'kenney_mini-arcade', 'sh': 'kenney_mini-shop_2.1', 'f': 'kenney_food-kit', 'k': 'kk_rest', 'u': 'kk_furn', 'p': 'kenney_mini-characters', 'hall': 'kk_hall',
                    'r': 'kenney_road-block-kit_2.0', 'car': 'kenney_toy-car-kit', 'c': 'kenney_city-kit-commercial_2.1', 's': 'kenney_city-kit-suburban_20', 'co': 'kenney_coaster-kit', 'pr': 'kenney_prototype-kit'})
# les couleurs d'une extension : le sachet, son bandeau, son eclat ; une variante par theme (skA, skB, skM)
SKINS = ['f0604a b02c3c ffd34f 8a2436 ffe066', '3cc0b4 1f7f8c f4e2b8 1a4f66 fff4c8', '8aa6dc 4a639c e8ecf5 33456e 7fd4ff', 'ffb04a e8742c fff3dc b04a1c ffe066', 'a970f5 6a3cc0 ffd34f 46258c ff9cf0',
         '6fcc62 2f8f4c fff0c0 1f5a3c b8ff7a', '4c62e0 2634a0 ffd34f 161c4a 7fd4ff', 'c4d0f0 8890c4 a97bea 4a4a78 fff4c8', 'a4dc58 5c9c3c ff9648 3c6428 ffe066', '4cc0f8 2078c8 fff3dc 14508c 8fe0f5']
meshlib._c('skA', 56, *SKINS[0].split()[:2]); meshlib._c('skB', 57, *SKINS[0].split()[2:4]); meshlib._c('skM', 58, SKINS[0].split()[4], SKINS[0].split()[4], 0)
meshlib._c('screen', 59, '20264e', '141834', 0); meshlib._c('gum', 60, 'ff5fa8', 'd12f8e'); meshlib._c('greyhair', 61, 'eceaf2', 'b8b6c8')
pakfile.TINTS = {}; pakfile.RAWVAR = {'a': 2}
pal, nvar = pakfile.layers()
hexc = pakfile.hexc
def turned(q, turn):    # les teintes des passants : ni la peau, ni les cheveux bruns, ni les gris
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
import pieces
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '../../src/apps/boostercie/data/booster.pak')
ms = [m for m in pieces.LIST if m.V and (not sys.argv[2:] or any(m.name.startswith(a) for a in sys.argv[2:]))]
names = [m.name for m in ms]; assert len(set(names)) == len(names), [n for n in names if names.count(n) > 1]
pakfile.write(out, ms, pal, {LAYER['korin'], LAYER['a'], LAYER['p']})
if '-v' in os.environ.get('PACK', ''):
    for m in ms: V = np.concatenate(m.V); print('%-14s %5d  %s %s' % (m.name, sum(len(i) for i in m.I), V.min(0).round(2), V.max(0).round(2)))
