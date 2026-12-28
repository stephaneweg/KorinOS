"""catalog.py -- tous les modeles bruts d'un choix de kits dans un pak, pour les voir (host --catalog)."""
import sys, glob, os
import pakfile
from meshlib import *
pal, nv = pakfile.layers()
ms = []
for spec in sys.argv[2:]:
    k, pat = spec.split(':')
    for f in sorted(glob.glob('%s/%s/Models/GLB format/%s.glb' % (KITS, KIT[k], pat))):
        n = os.path.basename(f)[:-4]; m = Model((k + '/' + n)[:31]); m.kit(k, n); ms.append(m)
pakfile.write(sys.argv[1], ms, pal, set())
