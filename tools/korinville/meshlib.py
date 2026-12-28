"""meshlib.py -- modeles de Korinville : lecture des kits de Kenney (CC0) et petit modeleur dans le meme style.

Un modele est une liste de morceaux (positions, normales, colonne et ligne de palette, couche, membre, triangles). Les
couleurs ne sont pas des textures : chaque sommet donne (couche, colonne, v) dans une palette 16 x 256 lue par le vertex
shader. Les kits de Kenney gardent leur palette ; les pieces faites ici prennent la couche « korin ».
"""
import glob, os, math
import numpy as np
from glb import load

KITS = os.environ.get('KENNEY_KITS', '')
KIT = {'c': 'kenney_city-kit-commercial_2.1', 'i': 'kenney_city-kit-industrial_2.0', 's': 'kenney_city-kit-suburban_20',
       'co': 'kenney_coaster-kit', 'p': 'kenney_mini-characters', 'm': 'kenney_modular-buildings',
       'r': 'kenney_road-block-kit_2.0', 'v': 'kenney_survival-kit', 'car': 'kenney_toy-car-kit', 't': 'kenney_train-kit',
       'w': 'kenney_watercraft-pack'}
LAYER = {'korin': 0}  # rempli par pack.py

# la palette « korin » : 4 lignes de 16 colonnes, (haut, bas) ; alpha : 0 mat, 128 vitre (s'allume la nuit), 255 lampe
P = {}
def _c(name, i, top, bot, a=0): P[name] = (i % 16, i // 16, top, bot, a)
for _i, _r in enumerate([
    ('white', 'ffffff', 'c9cbe0'), ('cream', 'fff3dc', 'f0cf9c'), ('sand', 'f3d9ae', 'd3a56f'), ('stone', 'd9d6cf', 'a9a5a8'),
    ('grey', 'a9adc0', '767a94'), ('dark', '5a5f70', '3b3e4e'), ('black', '3d3f49', '2a2b33'), ('brick', 'd8785e', 'ab4d42'),
    ('red', 'f0564f', 'c23243'), ('orange', 'ff9648', 'ee6a35'), ('yellow', 'ffd34f', 'f7a531'), ('lime', 'b4dd62', '7dbb4c'),
    ('green', '6fce80', '33a06a'), ('leaf', '58b86a', '2b8a5a'), ('teal', '4fd0c4', '2596a5'), ('cyan', '8fe0f5', '4db0e0'),
    ('blue', '5d9df0', '4467c8'), ('navy', '4a62a8', '333f78'), ('purple', 'a97bea', '7147bd'), ('pink', 'ff9ccb', 'e4639f'),
    ('rose', 'f9c3d4', 'e493b4'), ('brown', 'b57a4e', '87512f'), ('wood', 'dca36a', 'b87643'), ('darkwood', '8d5a3c', '5f3a2c'),
    ('gold', 'ffe07a', 'e8a02c'), ('silver', 'e8ecf5', 'a3a9bd'), ('copper', '7fd3b2', '43a08c'), ('soil', '9a6a48', '75492f'),
    ('soilwet', '7d5238', '5c3826'), ('wheat', 'ffdf77', 'dfa53a'), ('corn', 'ffe14d', 'f0b429'), ('pumpkin', 'ff9a3c', 'e0662a'),
    ('berry', 'f0405c', 'bd2350'), ('carrot', 'ff8f3a', 'e96a23'), ('grape', '9a5fd0', '6a3aa6'), ('water', '8edcf5', '55b5e6'),
    ('skin', 'fbd0ab', 'e6a57c'), ('straw', 'f7dc90', 'd8ab57'), ('mint', 'bff0d5', '8bd0b0'), ('sky', 'bfe4ff', '86bdf0'),
    ('lav', 'd6cbfa', 'a898e0'), ('choco', '7a4a35', '54301f'), ('terra', 'e79a6c', 'c46a48'), ('slate', '7c87a6', '555f80'),
    ('olive', 'a9b45a', '788440'), ('ivory', 'fffbe9', 'e5d9bb'), ('coral', 'ff8a75', 'e8584f'), ('night', '2f3a66', '1f2747'),
    ('glass', 'cfe7ff', '7fb2ea', 128), ('glassd', '8fb4e8', '5679c0', 128), ('lamp', 'fff4c8', 'ffdf8a', 255), ('neonr', 'ff6b6b', 'ff4d5e', 255),
    ('neong', '86f58a', '4fd970', 255), ('neonb', '7fd4ff', '4aa8ff', 255), ('neonp', 'ff9cf0', 'e060ff', 255), ('neony', 'ffe066', 'ffc233', 255)]):
    _c(_r[0], _i, _r[1], _r[2], _r[3] if len(_r) > 3 else 0)


def rot(ax, a):
    c, s = math.cos(a), math.sin(a)
    return np.array({'x': [[1, 0, 0], [0, c, -s], [0, s, c]], 'y': [[c, 0, s], [0, 1, 0], [-s, 0, c]], 'z': [[c, -s, 0], [s, c, 0], [0, 0, 1]]}[ax], float)


_cache = {}


class Model:
    def __init__(self, name, ao=0.5, ground=1):
        self.name, self.ao, self.ground = name, ao, ground
        self.V, self.N, self.C, self.L, self.I = [], [], [], [], []   # C : (couche, colonne, v 0..255)
        self.n = 0
        self.piv = np.zeros((16, 4))
        self.stack = [(np.eye(3), np.zeros(3))]
        self.limb = 0
        self.flat_ao = False

    # --- transformations -------------------------------------------------------------------------------------------
    def push(self, at=(0, 0, 0), ry=0, s=1, rx=0, rz=0):
        A, t = self.stack[-1]
        s = np.diag(np.array(s, float) * np.ones(3))
        self.stack.append((A @ rot('y', math.radians(ry)) @ rot('x', math.radians(rx)) @ rot('z', math.radians(rz)) @ s, A @ np.array(at, float) + t))
        return self

    def pop(self): self.stack.pop(); return self
    def __enter__(self): return self
    def __exit__(self, *a): self.pop()

    def pivot(self, limb, x, y, z, mode):
        A, t = self.stack[-1]
        self.piv[limb] = [*(A @ np.array([x, y, z], float) + t), mode]
        self.limb = limb
        return self

    def add(self, V, N, C, I, limb=None):
        A, t = self.stack[-1]
        V = np.asarray(V, float) @ A.T + t
        N = np.asarray(N, float) @ np.linalg.inv(A)
        N = N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
        I = np.asarray(I, int)
        if np.linalg.det(A) < 0: I = I[:, ::-1]
        self.V.append(V); self.N.append(N); self.C.append(np.asarray(C, float))
        self.L.append(np.full(len(V), self.limb if limb is None else limb) if np.isscalar(limb) or limb is None else limb)
        self.I.append(I + self.n); self.n += len(V)
        return self

    # --- kits ------------------------------------------------------------------------------------------------------
    def kit(self, k, name, at=(0, 0, 0), s=1, ry=0, recolor=None, only=None, skip=None, limbs=None, rx=0, rz=0):
        f = '%s/%s/Models/GLB format/%s.glb' % (KITS, KIT[k], name)
        if f not in _cache: _cache[f] = load(f)[1]
        self.push(at, ry, s, rx, rz)
        for (nm, M, V, N, UV, I, mt) in _cache[f]:
            if only and nm not in only: continue
            if skip and nm in skip: continue
            u = np.clip((UV[:, 0] % 1.0001) * 16, 0, 15.99).astype(int)
            v = np.clip(UV[:, 1] * 256, 0, 255)
            # (la ligne du centre du triangle : un sommet pose juste sur la limite d'une ligne ne change pas de couleur)
            row = np.zeros(len(V), int); vc = v[I].mean(1); row[I.ravel()] = np.repeat((vc // 64).astype(int), 3)
            v = np.clip(v, row * 64 + 1, row * 64 + 62)
            C = np.c_[np.full(len(V), LAYER[k]), u, v]
            if recolor:
                for (pair, r), col in recolor.items():
                    m = (u // 2 == pair) & (row == r)
                    pc, pr = P[col][0], P[col][1]
                    C[m] = np.c_[np.zeros(m.sum()), np.full(m.sum(), pc), pr * 64 + (v[m] - r * 64)]
            lb = None
            if limbs and nm in limbs: lb = limbs[nm]
            self.add(V, N, C, I, lb)
        self.pop()
        return self

    # --- primitives ------------------------------------------------------------------------------------------------
    def _col(self, color, t):
        p = P[color]
        return np.c_[np.zeros(len(t)), np.full(len(t), p[0]), p[1] * 64 + 2 + np.clip(t, 0, 1) * 58]

    def faces(self, polys, color, t0=None, t1=None):
        """polygones plans convexes (listes de points), normales plates ; le degrade suit la hauteur"""
        ys = [p[1] for q in polys for p in q]; lo, hi = min(ys) if t0 is None else t0, max(ys) if t1 is None else t1
        V, N, I, T = [], [], [], []
        for q in polys:
            q = [np.array(p, float) for p in q]
            n = np.zeros(3)
            for a in range(len(q)): n += np.cross(q[a], q[(a + 1) % len(q)])
            l = np.linalg.norm(n)
            if l < 1e-10: continue
            b = len(V)
            for p in q: V.append(p); N.append(n / l); T.append(1 - (p[1] - lo) / max(hi - lo, 1e-6))
            I += [[b, b + k, b + k + 1] for k in range(1, len(q) - 1)]
        if not I: return self
        return self.add(V, N, self._col(color, np.array(T)), I)

    def box(self, x, y, z, w, h, d, color, bevel=0.015, taper=1.0):
        """pose en y ; x, z : centre ; aretes chanfreinees"""
        a, b = w / 2, d / 2; e = min(bevel, a * .45, b * .45, h * .45)
        def ring(ax, bz, yy): return [(x + sx * ax, yy, z + sz * bz) for sx, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        ta, tb = a * taper, b * taper
        if e <= 0:
            B, T = ring(a, b, y), ring(ta, tb, y + h)
            q = [[B[(i + 1) % 4], B[i], T[i], T[(i + 1) % 4]] for i in range(4)] + [T[::-1]] + [B]
            return self.faces(q, color)
        # couronnes a 8 points
        def oct(ax, bz, yy, e):
            return [(x - ax + e, yy, z - bz), (x + ax - e, yy, z - bz), (x + ax, yy, z - bz + e), (x + ax, yy, z + bz - e),
                    (x + ax - e, yy, z + bz), (x - ax + e, yy, z + bz), (x - ax, yy, z + bz - e), (x - ax, yy, z - bz + e)]
        r0, r1, r2 = oct(a, b, y, e), oct(ta, tb, y + h - e, e), oct(ta - e, tb - e, y + h, e * .4)
        q = []
        for A, Bq in ((r0, r1), (r1, r2)):
            for i in range(8): j = (i + 1) % 8; q.append([A[j], A[i], Bq[i], Bq[j]])
        q.append(r2[::-1])
        return self.faces(q, color)

    def cyl(self, x, y, z, r, h, color, r2=None, seg=16, cap=True, smooth=True, bevel=0.0, base=False):
        """tronc de cone vertical"""
        r2 = r if r2 is None else r2
        prof = [(r, y), (r2, y + h)] if not bevel else [(r, y), (r2, y + h - bevel), (max(r2 - bevel, 0), y + h)]
        return self.lathe(x, z, prof, color, seg, cap, smooth, base)

    def lathe(self, x, z, prof, color, seg=16, cap=True, smooth=True, base=False):
        V, N, I, T = [], [], [], []
        lo, hi = min(p[1] for p in prof), max(p[1] for p in prof)
        for k in range(len(prof) - 1):
            (ra, ya), (rb, yb) = prof[k], prof[k + 1]
            sl = np.array([yb - ya, ra - rb]); L = np.linalg.norm(sl)
            if L < 1e-9: continue
            nr, ny = sl / L
            for i in range(seg):
                a0, a1 = 2 * math.pi * i / seg, 2 * math.pi * (i + 1) / seg; am = (a0 + a1) / 2
                b = len(V)
                for (rr, yy, a) in ((ra, ya, a0), (rb, yb, a0), (rb, yb, a1), (ra, ya, a1)):
                    V.append((x + rr * math.cos(a), yy, z + rr * math.sin(a))); an = a if smooth else am
                    N.append((nr * math.cos(an), ny, nr * math.sin(an))); T.append(1 - (yy - lo) / max(hi - lo, 1e-6))
                if ra > 1e-6: I.append([b, b + 1, b + 3])
                if rb > 1e-6: I.append([b + 1, b + 2, b + 3])
        def disc(r, yy, up):
            b = len(V); V.append((x, yy, z)); N.append((0, up, 0)); T.append(1 - (yy - lo) / max(hi - lo, 1e-6))
            for i in range(seg):
                a = 2 * math.pi * i / seg; V.append((x + r * math.cos(a), yy, z + r * math.sin(a))); N.append((0, up, 0)); T.append(T[b])
            for i in range(seg):
                j = (i + 1) % seg; I.append([b, b + 1 + j, b + 1 + i] if up > 0 else [b, b + 1 + i, b + 1 + j])
        if cap and prof[-1][0] > 1e-6: disc(prof[-1][0], prof[-1][1], 1)
        if base and prof[0][0] > 1e-6: disc(prof[0][0], prof[0][1], -1)
        return self.add(V, N, self._col(color, np.array(T)), I)

    def sphere(self, x, y, z, r, color, seg=14, sy=1.0, half=False, rings=None, low=False):
        n = rings or max(4, seg // 2); a0 = 0 if half else -math.pi / 2
        V, N, I, T = [], [], [], []
        for k in range(n + 1):
            a = a0 + (math.pi / 2 - a0) * k / n
            for i in range(seg + 1):
                b = 2 * math.pi * i / seg; nx, ny, nz = math.cos(a) * math.cos(b), math.sin(a), math.cos(a) * math.sin(b)
                V.append((x + r * nx, y + r * sy * ny, z + r * nz)); N.append((nx, ny / sy, nz)); T.append(.5 - .5 * ny if not half else 1 - ny)
        for k in range(n):
            for i in range(seg):
                p = k * (seg + 1) + i; q = p + seg + 1
                if k > 0 or half: I.append([p, q, p + 1])
                if k < n - 1: I.append([q, q + 1, p + 1])
        N = np.array(N); N /= np.linalg.norm(N, axis=1, keepdims=True)
        if low:  # facettes
            V = np.array(V); T = np.array(T); I = np.array(I); v2 = V[I].reshape(-1, 3); f = np.cross(V[I[:, 1]] - V[I[:, 0]], V[I[:, 2]] - V[I[:, 0]])
            return self.add(v2, np.repeat(f, 3, 0), self._col(color, T[I].ravel()), np.arange(len(v2)).reshape(-1, 3))
        return self.add(V, N, self._col(color, np.array(T)), I)

    def torus(self, x, y, z, R, r, color, axis='y', seg=24, tube=8, a0=0, a1=360):
        V, N, I, T = [], [], [], []
        for i in range(seg + 1):
            a = math.radians(a0 + (a1 - a0) * i / seg)
            for k in range(tube + 1):
                b = 2 * math.pi * k / tube; n = np.array([math.cos(b) * math.cos(a), math.sin(b), math.cos(b) * math.sin(a)]); p = np.array([R * math.cos(a), 0, R * math.sin(a)]) + r * n
                if axis == 'z': p, n = p[[0, 2, 1]] * [1, 1, -1], n[[0, 2, 1]] * [1, 1, -1]
                if axis == 'x': p, n = p[[1, 0, 2]] * [-1, 1, 1], n[[1, 0, 2]] * [-1, 1, 1]
                V.append(p + [x, y, z]); N.append(n); T.append(.5 - .5 * n[1])
        for i in range(seg):
            for k in range(tube):
                p = i * (tube + 1) + k; q = p + tube + 1; I += [[p, p + 1, q], [p + 1, q + 1, q]]
        return self.add(V, N, self._col(color, np.array(T)), I)

    def tube(self, pts, r, color, seg=8, closed=False):
        """tuyau le long d'une ligne brisee"""
        pts = [np.array(p, float) for p in pts]; n = len(pts); V, N, I, T = [], [], [], []
        lo, hi = min(p[1] for p in pts) - r, max(p[1] for p in pts) + r; u = None
        for i, p in enumerate(pts):
            d = pts[(i + 1) % n if closed else min(i + 1, n - 1)] - pts[(i - 1) % n if closed else max(i - 1, 0)]; d /= max(np.linalg.norm(d), 1e-9)
            if u is None: u = np.cross(d, [0, 1, 0] if abs(d[1]) < .9 else [1, 0, 0])
            u = u - d * np.dot(u, d); u /= max(np.linalg.norm(u), 1e-9); w = np.cross(d, u)
            for k in range(seg + 1):
                b = 2 * math.pi * k / seg; q = u * math.cos(b) + w * math.sin(b); V.append(p + q * r); N.append(q); T.append(1 - (V[-1][1] - lo) / (hi - lo))
        m = n if closed else n - 1
        for i in range(m):
            for k in range(seg):
                p = i * (seg + 1) + k; q = ((i + 1) % n) * (seg + 1) + k; I += [[p, p + 1, q], [p + 1, q + 1, q]]
        return self.add(V, N, self._col(color, np.array(T)), I)

    def prism(self, x, y, z, w, h, d, color, over=0.0, side=None):
        """toit a deux pans, faite le long de x ; side : couleur des pignons"""
        a, b = w / 2 + over, d / 2 + over; A = [(x - a, y, z - b), (x + a, y, z - b), (x + a, y, z + b), (x - a, y, z + b)]; r0, r1 = (x - a, y + h, z), (x + a, y + h, z)
        self.faces([[A[2], r1, r0, A[3]][::1], [A[0], r0, r1, A[1]], A], color)
        return self.faces([[A[3], r0, A[0]], [A[1], r1, A[2]]], side or color)

    def pyramid(self, x, y, z, w, h, d, color, top=0.0):
        a, b = w / 2, d / 2; A = [(x - a, y, z - b), (x + a, y, z - b), (x + a, y, z + b), (x - a, y, z + b)]
        if top <= 0: t = (x, y + h, z); return self.faces([[A[(i + 1) % 4], A[i], t] for i in range(4)] + [A], color)
        B = [(x + (p[0] - x) * top, y + h, z + (p[2] - z) * top) for p in A]
        return self.faces([[A[(i + 1) % 4], A[i], B[i], B[(i + 1) % 4]] for i in range(4)] + [B[::-1], A], color)

    def extrude(self, pts, depth, color, at=(0, 0, 0), bevel=0.02, holes=False):
        """contour 2D (x, y) sens direct, etoile depuis son centre, epaisseur selon z, bords chanfreines"""
        p = np.array(pts, float); c = p.mean(0); n = len(p); h = depth / 2; at = np.array(at, float)
        e1 = np.roll(p, -1, 0) - p; e0 = p - np.roll(p, 1, 0)
        nm = np.c_[e1[:, 1], -e1[:, 0]] / np.linalg.norm(e1, axis=1)[:, None] + np.c_[e0[:, 1], -e0[:, 0]] / np.linalg.norm(e0, axis=1)[:, None]
        nm /= np.maximum(np.linalg.norm(nm, axis=1)[:, None], .3); q = p - nm * bevel
        def P3(a, z): return tuple(np.array([a[0], a[1], z]) + at)
        F = []
        for i in range(n):
            j = (i + 1) % n
            F.append([P3(p[i], h - bevel), P3(p[i], -h + bevel), P3(p[j], -h + bevel), P3(p[j], h - bevel)][::1])
            F.append([P3(q[i], h), P3(p[i], h - bevel), P3(p[j], h - bevel), P3(q[j], h)])
            F.append([P3(q[j], -h), P3(p[j], -h + bevel), P3(p[i], -h + bevel), P3(q[i], -h)])
            F.append([P3(c, h), P3(q[i], h), P3(q[j], h)]); F.append([P3(c, -h), P3(q[j], -h), P3(q[i], -h)])
        return self.faces(F, color)

    # --- sortie ----------------------------------------------------------------------------------------------------
    def arrays(self):
        return np.concatenate(self.V), np.concatenate(self.N), np.concatenate(self.C), np.concatenate(self.L), np.concatenate(self.I)
