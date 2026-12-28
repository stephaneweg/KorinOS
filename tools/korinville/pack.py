#!/usr/bin/env python3
"""pack.py -- src/apps/korinville/data/city.pak, depuis les kits de Kenney (CC0, KENNEY_KITS=dossier des kits decompresses).

    KENNEY_KITS=~/kits python3 tools/korinville/pack.py [sortie] [nom...]

Demande numpy, scipy, pillow et g++ (ao.cpp, l'occlusion cuite).
"""
import os, sys
import pakfile
from meshlib import LAYER
pal, nvar = pakfile.layers()   # (remplit LAYER avant les modeles)
import models
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(pakfile.HERE, '../../src/apps/korinville/data/city.pak')
ms = [m for m in models.ALL if not sys.argv[2:] or any(m.name.startswith(a) for a in sys.argv[2:])]
assert len({m.name for m in ms}) == len(ms)
ms = [m for m in ms if m.V]
pakfile.write(out, ms, pal, {LAYER['s'], LAYER['c'], LAYER['car']})
print({k: v for k, v in nvar.items() if v > 1})
