#!/usr/bin/env python3
"""mkgame.py -- range un dossier de jeu de Grimoire dans une archive .grim (l'equivalent d'un .wad).

    python3 tools/grimoire/mkgame.py games/corbeaux corbeaux.grim

Format : « GRIM1 » et trois zeros, le nombre de fichiers (u32), puis par fichier son nom (64 octets), sa place et sa taille (u32) ;
les donnees suivent, telles quelles. Les sources des modeles (assets/*.py) n'y vont pas.
"""
import os, struct, sys
src, out = sys.argv[1:3]
files = []
for d, sub, names in os.walk(src):
    sub[:] = sorted(q for q in sub if q[0] not in '._')
    for n in sorted(names):
        p = os.path.join(d, n); r = os.path.relpath(p, src).replace(os.sep, '/')
        if n[0] == '.' or n.endswith(('.py', '.pyc')): continue
        if len(r.encode()) > 63: sys.exit('nom trop long : ' + r)
        files.append((r, open(p, 'rb').read()))
if not files: sys.exit('aucun fichier dans ' + src)
at, toc = 12 + 72 * len(files), b''
for r, b in files: toc += struct.pack('<64sII', r.encode(), at, len(b)); at += len(b)
with open(out + '.tmp', 'wb') as f: f.write(b'GRIM1\0\0\0' + struct.pack('<I', len(files)) + toc + b''.join(b for _, b in files))
os.replace(out + '.tmp', out)
print('%s : %d fichiers, %d octets' % (out, len(files), at))
