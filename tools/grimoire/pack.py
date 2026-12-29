#!/usr/bin/env python3
"""pack.py -- les modeles d'un jeu de Grimoire : games/<jeu>/assets/models.py -> games/<jeu>/assets/models.pak.

    KENNEY_KITS=~/kits python3 tools/grimoire/pack.py games/corbeaux     (~/kits : tools/donjonsarl/kaykit.py SORTIE DOSSIERS)

Le format et le modeleur sont ceux de Korinville (tools/korinville : meshlib, pakfile), les corps ceux de Donjon SARL (rig).
"""
import os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
game = os.path.abspath(sys.argv[1]); assets = os.path.join(game, 'assets')
sys.path[1:1] = [os.path.join(HERE, '../korinville')]
sys.path.append(os.path.join(HERE, '../donjonsarl'))       # rig (models.py du jeu passe avant celui de Donjon SARL)
sys.path.insert(0, assets)
import meshlib, palette
meshlib.KIT.clear(); meshlib.KIT.update(palette.KIT)
free = [i for i in range(64) if i not in {p[1] * 16 + p[0] for p in meshlib.P.values()}] + [meshlib.P[n][1] * 16 + meshlib.P[n][0] for n in palette.UNUSED]
for n in palette.UNUSED: del meshlib.P[n]
assert len(free) >= len(palette.COLORS), 'pas assez de couleurs libres : %d pour %d' % (len(free), len(palette.COLORS))
for (n, c), i in zip(palette.COLORS.items(), free): meshlib._c(n, i, *c)
for n, k in getattr(palette, 'ALIAS', {}).items(): meshlib.P[n] = meshlib.P[k]      # un nom de couleur de plus, sans place de plus
import pakfile
pakfile.TINTS = {}; pakfile.RAWVAR = {}
pal, _ = pakfile.layers()
import models, rig
if getattr(models, 'ONLY_USED', False):     # seulement ce que nomment les fichiers du jeu
    text = ''.join(open(os.path.join(d, f), encoding='utf-8').read() for d in (game, os.path.join(game, 'areas')) for f in sorted(os.listdir(d)) if f.endswith('.json'))
    models.ALL[:] = [m for m in models.ALL if '"%s"' % m.name in text]
names = [m.name for m in models.ALL]; assert len(set(names)) == len(names), [n for n in names if names.count(n) > 1]
rig.build_clips(); rig.CLIPS[:] = [c for c in rig.CLIPS if c[0] in models.CLIPS]
assert len(rig.CLIPS) == len(models.CLIPS), set(models.CLIPS) - {c[0] for c in rig.CLIPS}
assert all(len(m.V) for m in models.ALL), ('modele vide', [m.name for m in models.ALL if not len(m.V)])
anim = rig.matrices(); assert len(rig.IDS) < 256 and anim[0].shape[0] <= 4096
pakfile.write(os.path.join(assets, 'models.pak'), models.ALL, pal, set(), anim)
if '-v' in sys.argv:
    for m in models.ALL: V = np.concatenate(m.V); print('%-18s %5d  %s %s' % (m.name, sum(len(i) for i in m.I), V.min(0).round(2), V.max(0).round(2)))
