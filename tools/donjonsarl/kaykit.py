#!/usr/bin/env python3
"""kaykit.py -- range les kits de KayKit (Kay Lousberg, CC0) pour Donjon SARL : modeles .gltf et personnages .glb convertis
avec une palette de 512 points, animations gardees telles quelles (rig.py). Suit tools/korinarcade/kaykit.py.

    python3 -I tools/donjonsarl/kaykit.py SORTIE DOSSIER...     (les dossiers ou les archives sont decompressees)
"""
import glob, json, os, struct, sys
from PIL import Image
KITS = (('KayKit_Dungeon', 'kk_dung'), ('KayKit_Skeletons', 'kk_skel'), ('KayKit_Adventurers', 'kk_adv'), ('KayKit_RPGTools', 'kk_tool'), ('KayKit_Halloween', 'kk_hall'), ('KayKit_FantasyWeapons', 'kk_weap'))
CHARS = ('knight', 'mage', 'barbarian', 'ranger', 'rogue')


def main():
    out = sys.argv[1]; os.makedirs(out, exist_ok=True)
    def dirs(name):
        o = os.path.join(out, name, 'Models', 'GLB format'); os.makedirs(o + '/Textures', exist_ok=True); return o
    def pal(src, o): Image.open(src).convert('RGB').resize((512, 512), 0).save(o + '/Textures/colormap.png')
    def link(src, dst):
        if os.path.lexists(dst): os.remove(dst)
        os.symlink(os.path.abspath(src), dst)
    for src in sys.argv[2:]:
        for name, dst in KITS:
            fs = [f for f in glob.glob(os.path.join(src, '**', name + '*', '**', '*.gltf'), recursive=True) if 'unity' not in f]
            if not fs: continue
            r = os.path.dirname(sorted(fs)[0]); root = r[:r.index(name)] + r[r.index(name):].split('/')[0]; o = dirs(dst)
            pal([p for p in sorted(glob.glob(root + '/**/*texture.png', recursive=True)) if dst != 'kk_adv' or 'knight' in p][0], o)
            done = set()
            for f in sorted(fs):
                b = os.path.basename(f)
                if b in done: continue
                done.add(b); r = os.path.dirname(f)
                j = json.load(open(f)); o2 = o
                if dst == 'kk_adv': o2 = dirs('kk_' + os.path.basename(j['images'][0]['uri']).split('_')[0])   # (chaque classe a sa palette)
                u = os.path.basename(j['buffers'][0]['uri']); d = open(os.path.join(r, u), 'rb').read(); del j['buffers'][0]['uri']
                d += b'\0' * (-len(d) % 4); t = json.dumps(j).encode(); t += b' ' * (-len(t) % 4)
                with open('%s/%s.glb' % (o2, b[:-5]), 'wb') as g:
                    g.write(struct.pack('<4sII', b'glTF', 2, 28 + len(t) + len(d)) + struct.pack('<I4s', len(t), b'JSON') + t + struct.pack('<I4s', len(d), b'BIN\0') + d)
            for f in glob.glob(root + '/**/*.glb', recursive=True):   # les personnages et leurs animations
                b = os.path.basename(f)
                if b.startswith('Rig_'): link(f, os.path.join(out, b)); continue
                link(f, os.path.join(dirs('kk_' + b[:-4].split('_')[0].lower()) if dst == 'kk_adv' else o, b))
            if dst == 'kk_adv':
                for c in CHARS: pal(glob.glob(root + '/**/%s_texture.png' % c, recursive=True)[0], dirs('kk_' + c))


main()
