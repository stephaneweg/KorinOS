"""pakfile.py -- ecrit data/city.pak (lu par gfx.cpp) : palettes, sommets de 16 octets soudes, indices, modeles."""
import ctypes, glob, os, struct, subprocess, tempfile
import numpy as np
from PIL import Image
import meshlib
from meshlib import KIT, KITS, LAYER, P

HERE = os.path.dirname(os.path.abspath(__file__))
# les couches de palette d'un kit : la sienne, ses variantes, puis des teintes faites ici ; (paire, ligne) -> (haut, bas)
W, R, D = (3, 2), (0, 1), (1, 2)
TINTS = {
    's': [  # (toits verts, murs blancs, gris fonces)
        {R: ('f0705a', 'c2404a')}, {R: ('5d9df0', '3f62b8'), W: ('fff3dc', 'eccf9f')}, {R: ('ff9f52', 'e06a3a'), W: ('ffe9d2', 'f0c090')},
        {R: ('8d6bd0', '5f43a0'), W: ('f3ecff', 'cdbdec')}, {R: ('4fc3c0', '2a8896'), W: ('ffffff', 'cfd6e6')}, {R: ('a2674a', '74432f'), W: ('ffe3a6', 'f0b765')},
        {R: ('7c87a6', '525a78'), W: ('ffc9b8', 'ea9a8c')}],
    'c': [{W: ('ffe3b8', 'edb983'), D: ('8d5a48', '5c3a34')}, {W: ('ffd0bf', 'e89a88'), D: ('6d4f63', '46364a')}, {W: ('cfe9ff', '98bfe6'), D: ('46608f', '2f4168')},
          {W: ('f7efb8', 'e0c873'), D: ('56705c', '37503f')}, {W: ('d9f2e0', 'a0d2b4'), D: ('3f6e6a', '2a4a4c')}, {W: ('ff9a86', 'd86458'), D: ('70434a', '4a2c36')},
          {W: ('e3d7fa', 'b5a2e0'), D: ('5a4c86', '3b325e')}],
    'm': [], 'i': [], 'car': [{(p, 2): t for p in (1, 4, 7)} for t in (
        ('ffd34f', 'f7a531'), ('5d9df0', '3f62b8'), ('f4f5fa', 'c4c8d8'), ('4fd0c4', '2596a5'), ('ff9ccb', 'e4639f'), ('6b7086', '43475a'), ('ff9648', 'e06230'))],
}
RAWVAR = {'s': 0, 'c': 0, 'i': 3, 'm': 2, 'car': 0, 'v': 0, 'r': 0}  # variantes de Kenney gardees


def hexc(h): return np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)], float)


def shrink(path):
    im = np.array(Image.open(path).convert('RGB')).astype(float)          # 512 x 512
    a = im[:, 16::32][:, :16]                                              # le milieu de chaque colonne
    a = (a[0::2] + a[1::2]) / 2
    out = np.zeros((256, 16, 4), np.uint8); out[..., :3] = a.round()
    return out


def glassy(px):
    """les colonnes bleu tres clair des kits sont les vitres"""
    for r in range(4):
        for c in range(16):
            top = px[r * 64 + 2, c, :3].astype(int)
            if abs(top - [207, 231, 255]).max() < 12: px[r * 64:(r + 1) * 64, c & ~1:(c | 1) + 1, 3] = 128
    return px


def layers():
    """-> tableau des palettes ; remplit LAYER ; et {kit : nombre de variantes}"""
    L = []; nvar = {}
    k = np.zeros((256, 16, 4), np.uint8)
    for n, (c, r, t, b, a) in P.items():
        g = np.linspace(0, 1, 64)[:, None]; k[r * 64:(r + 1) * 64, c, :3] = (hexc(t) * (1 - g) + hexc(b) * g).round(); k[r * 64:(r + 1) * 64, c, 3] = a
    LAYER['korin'] = 0; L.append(k)
    for kit, d in KIT.items():
        base = '%s/%s/Models/' % (KITS, d); LAYER[kit] = len(L)
        b = shrink(base + 'GLB format/Textures/colormap.png')
        gl = kit in ('c', 'i', 's', 'm', 't', 'w', 'car')
        L.append(glassy(b.copy()) if gl else b)
        for v in 'abc'[:RAWVAR.get(kit, 0)]:
            q = shrink(base + 'Textures/variation-%s.png' % v); L.append(glassy(q) if gl else q)
        for t in TINTS.get(kit, []):
            q = L[LAYER[kit]].copy(); g = np.linspace(0, 1, 64)[:, None]
            for (pair, row), (a, bb) in t.items():
                # (les deux colonnes d'une paire : la claire et la sombre)
                A, B = hexc(a), hexc(bb)
                q[row * 64:(row + 1) * 64, pair * 2, :3] = (A * (1 - g * .25) + B * g * .25).round()
                q[row * 64:(row + 1) * 64, pair * 2 + 1, :3] = (A * (1 - g) + B * g).round()
            L.append(q)
        nvar[kit] = len(L) - LAYER[kit]
    return np.stack(L), nvar


_ao = None


def ao_lib():
    global _ao
    if _ao is None:
        so = os.path.join(tempfile.gettempdir(), 'korinville_ao.so'); src = os.path.join(HERE, 'ao.cpp')
        if not os.path.exists(so) or os.path.getmtime(so) < os.path.getmtime(src):
            subprocess.check_call(['g++', '-O2', '-shared', '-fPIC', '-fopenmp', src, '-o', so])
        _ao = ctypes.CDLL(so).bake_ao
    return _ao


def bake(V, N, I, maxd, ground):
    out = np.ones(len(V), np.float32)
    if maxd <= 0: return out
    a, b, t = V.astype(np.float32).copy(), N.astype(np.float32).copy(), I.astype(np.int32).copy(); p = lambda q: q.ctypes.data_as(ctypes.c_void_p)
    ao_lib()(p(a), p(b), len(a), p(t), len(t), ctypes.c_float(maxd), int(ground), p(out))
    return out


def write(path, models, pal, variant_ok, anim=None):
    """variant_ok : couches de base dont une instance peut choisir la variante ; anim : clips (tools/donjonsarl/rig.py)"""
    ext = max(np.abs(np.concatenate(m.V)).max() for m in models) * 1.0001
    vb, ib, tab, nv, ni = [], [], [], 0, 0
    for m in models:
        V, N, C, L, I = m.arrays()
        ao = bake(V, N, I, m.ao, m.ground)
        q = np.zeros(len(V), [('p', '<i2', 3), ('l', 'u1'), ('ao', 'u1'), ('n', 'i1', 4), ('c', 'u1', 4)])
        q['p'] = np.round(V / ext * 32767); q['l'] = L; q['ao'] = np.round(np.clip(ao, 0, 1) * 255 / 6) * 6
        q['n'][:, :3] = np.round(N * 127); q['c'][:, 0] = C[:, 1]; q['c'][:, 1] = np.clip(np.round(C[:, 2]), 0, 255); q['c'][:, 2] = C[:, 0]
        q['c'][:, 3] = np.isin(C[:, 0], list(variant_ok))
        u, inv = np.unique(q, return_inverse=True); J = inv.reshape(-1)[I]
        J = J[(J[:, 0] != J[:, 1]) & (J[:, 1] != J[:, 2]) & (J[:, 0] != J[:, 2])]
        lo, hi = V.min(0), V.max(0)
        tab.append(struct.pack('<32sII6f', m.name.encode(), ni, J.size, *lo, *hi) + m.piv.astype('<f4').tobytes() + struct.pack('<I', int(np.bincount(C[:, 0].astype(int)).argmax())))
        vb.append(u.tobytes()); ib.append((J + nv).astype('<u4').tobytes()); nv += len(u); ni += J.size
    with open(path, 'wb') as f:
        f.write(b'KVP1' + struct.pack('<IIIIf', len(models), nv, ni, len(pal), ext))
        for t in tab: f.write(t)
        f.write(pal.tobytes())
        for v in vb: f.write(v)
        for i in ib: f.write(i)
        if anim:   # demi-flottants, puis la table des clips
            a, tab = anim; f.write(b'KVA1' + struct.pack('<III', a.shape[1], a.shape[0], len(tab)))
            for n, r0, n_, fps, loop in tab: f.write(struct.pack('<24sIIfI', n.encode(), r0, n_, fps, loop))
            f.write(a.tobytes())
    print('%s : %d modeles, %d sommets, %d triangles, %.1f Mo' % (path, len(models), nv, ni // 3, os.path.getsize(path) / 1e6))
