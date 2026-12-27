#!/usr/bin/env python3
"""kaykit.py -- range les kits d'assets de Korin Arcade pour models.py : liens vers ceux de Kenney, et ceux de KayKit
(Kay Lousberg) convertis de .gltf en .glb avec une palette de 512 points. Tous sont CC0.

    python3 -I tools/korinarcade/kaykit.py SORTIE DOSSIER...     (les dossiers ou les archives sont decompressees)
"""
import glob, json, os, struct, sys
from PIL import Image
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
for src in sys.argv[2:]:
    for d in sorted(os.listdir(src)):
        if d.startswith('kenney') and not os.path.lexists(os.path.join(out, d)): os.symlink(os.path.abspath(os.path.join(src, d)), os.path.join(out, d))
    for name, dst in (('KayKit_Restaurant_Bits', 'kk_rest'), ('KayKit_Furniture_Bits', 'kk_furn')):
        fs = [f for f in glob.glob(os.path.join(src, name + '*', '**', 'gltf', '*.gltf'), recursive=True)]
        if not fs: continue
        r = os.path.dirname(sorted(fs)[0]); o = os.path.join(out, dst, 'Models', 'GLB format'); os.makedirs(o + '/Textures', exist_ok=True)
        Image.open(glob.glob(r + '/*texture.png')[0]).convert('RGB').resize((512, 512), 0).save(o + '/Textures/colormap.png')
        for f in glob.glob(r + '/*.gltf'):
            j = json.load(open(f)); u = os.path.basename(j['buffers'][0]['uri']); b = open(os.path.join(r, u), 'rb').read(); del j['buffers'][0]['uri']
            b += b'\0' * (-len(b) % 4); t = json.dumps(j).encode(); t += b' ' * (-len(t) % 4)
            with open('%s/%s.glb' % (o, os.path.basename(f)[:-5]), 'wb') as g:
                g.write(struct.pack('<4sII', b'glTF', 2, 28 + len(t) + len(b)) + struct.pack('<I4s', len(t), b'JSON') + t + struct.pack('<I4s', len(b), b'BIN\0') + b)
