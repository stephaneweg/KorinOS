#!/usr/bin/env python3
"""pack.py -- src/apps/donjonsarl/data/dungeon.pak, avec les outils de Korinville (tools/korinville : meshlib, pakfile).

    KENNEY_KITS=~/kits python3 tools/donjonsarl/pack.py [sortie] [nom...]     (~/kits : voir kaykit.py)
"""
import colorsys, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.join(HERE, '../korinville'))
import meshlib, pakfile
from meshlib import LAYER, P
HERO = {'kn': 'kk_knight', 'ma': 'kk_mage', 'ba': 'kk_barbarian', 'ra': 'kk_ranger', 'ro': 'kk_rogue'}
meshlib.KIT.clear()
meshlib.KIT.update({'d': 'kk_dung', 'sk': 'kk_skel', **HERO, 't': 'kk_tool', 'h': 'kk_hall', 'w': 'kk_weap', 'k': 'kk_rest', 'u': 'kk_furn', 'f': 'kenney_food-kit', 'mp': 'kenney_mini-characters', 's': 'kenney_city-kit-suburban_20', 'v': 'kenney_survival-kit'})
meshlib._c('dscale', 56, '57b86a', '2a7d55'); meshlib._c('dbelly', 57, 'ffe3a0', 'e8b264'); meshlib._c('dwing', 58, 'ff8a5c', 'd8503f'); meshlib._c('flame', 59, 'ffe27a', 'ff8a2a', 255); meshlib._c('goblin', 60, 'a6cf5c', '6d9b3c')
meshlib._c('card', 61, 'e2b982', 'c0905a'); meshlib._c('gum', 62, 'ff5fa8', 'd12f8e'); meshlib._c('ember', 63, 'ff9a4a', 'e8401e', 255)
pakfile.TINTS = {}; pakfile.RAWVAR = {}
pal, nvar = pakfile.layers()


def each(q, f):
    """f (ligne, colonne, teinte, clarte, saturation du milieu) -> fonction (h, l, s) -> (h, l, s) ou None"""
    q = q.copy()
    for r in range(4):
        for c in range(16):
            px = q[r * 64:(r + 1) * 64, c, :3].astype(float) / 255; g = f(r, c, *colorsys.rgb_to_hls(*px[24]))
            if g is None: continue
            for i in range(64): px[i] = np.clip(colorsys.hls_to_rgb(*g(*colorsys.rgb_to_hls(*px[i]))), 0, 1)
            q[r * 64:(r + 1) * 64, c, :3] = (px * 255).round()
    return q
def isskin(h, l, s): return .02 < h < .09 and l > .72 and s > .5
def cloth(h, l, s): return s > .22 and not (.02 < h < .115)
TONE = [(0, 0), (-.18, -.05), (-.34, -.08), (0, 0), (-.10, -.03)]
def person(q, turn, tone):
    dl, ds = tone
    def f(r, c, h, l, s):
        if isskin(h, l, s): return (lambda a, b, d: (a, max(0, b * (1 + dl)), max(0, d + ds * 3))) if dl else None
        if cloth(h, l, s): return lambda a, b, d: ((a + turn) % 1, b, d)
    return each(q, f)
def goblin(q):
    def f(r, c, h, l, s):
        if isskin(h, l, s): return lambda a, b, d: (.215, b * .60, .40)
        if cloth(h, l, s): return lambda a, b, d: (.09, b * .8, d * .45)
        if l > .6: return lambda a, b, d: (.10, b * .75, .22)
    return each(q, f)
def dark(q): return each(q, lambda r, c, h, l, s: None if isskin(h, l, s) else (lambda a, b, d: (.72, b * .42, .22) if s < .22 else (.98, b * .62, .75)))
def grey(q): return each(q, lambda r, c, h, l, s: None if isskin(h, l, s) else (lambda a, b, d: (a, min(1, b * 1.05 + .12), d * .25)))
def statue(q): return each(q, lambda r, c, h, l, s: lambda a, b, d: (.10, .22 + b * .55, .06))
HVAR = 9        # 0 d'origine, 1 a 4 autres vetements et autres peaux, 5 gobelin, 6 noir, 7 grisonnant, 8 statue
def hero(q): return [q] + [person(q, t, TONE[i + 1]) for i, t in enumerate((.17, .42, .62, .83))] + [goblin(q), dark(q), grey(q), statue(q)]
def stone(q, hue, sat, mul):   # la pierre d'un autre monde ; le bois et les couleurs restent
    return each(q, lambda r, c, h, l, s: (lambda a, b, d: (hue, min(1, b * mul), sat)) if s < .20 and .12 < l < .9 else None)
def bone(q, hue, sat, mul): return each(q, lambda r, c, h, l, s: (lambda a, b, d: (hue, min(1, b * mul), sat)) if .05 < h < .13 and l > .55 else (lambda a, b, d: ((a + hue + .4) % 1, b, d)) if h > .85 and s > .3 else None)
VAR = {k: hero for k in HERO}
VAR['d'] = lambda q: [stone(q, .075, .16, 1.02), stone(q, .10, .50, 1.22), stone(q, .74, .24, .88), stone(q, .55, .38, 1.22), q]
VAR['h'] = VAR['d']
VAR['sk'] = lambda q: [q, bone(q, .27, .45, .92), bone(q, .55, .42, 1.0), bone(q, .13, .85, .92)]
out, base = [], {}
for k, at in sorted(LAYER.items(), key=lambda q: q[1]):
    base[k] = len(out); out += VAR[k](pal[at]) if k in VAR else [pal[at]]
LAYER.update(base); pal = np.stack(out)
import models, rig
path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '../../src/apps/donjonsarl/data/dungeon.pak')
ms = [m for m in models.ALL if m.V and (not sys.argv[2:] or any(m.name.startswith(a) for a in sys.argv[2:]))]
names = [m.name for m in ms]; assert len(set(names)) == len(names), [n for n in names if names.count(n) > 1]
rig.build_clips(); anim = rig.matrices(); print('%d numeros, %d images, %d clips' % (len(rig.IDS), anim[0].shape[0], len(anim[1]))); assert len(rig.IDS) < 256 and anim[0].shape[0] <= 4096
pakfile.write(path, ms, pal, {LAYER[k] for k in VAR}, anim)
if '-v' in os.environ.get('PACK', ''):
    for m in ms: V = np.concatenate(m.V); print('%-14s %5d  %s %s' % (m.name, sum(len(i) for i in m.I), V.min(0).round(2), V.max(0).round(2)))
