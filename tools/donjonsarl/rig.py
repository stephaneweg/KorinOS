"""rig.py -- les corps de Donjon SARL : personnages articules de KayKit (CC0), leurs animations et celles faites ici.

Le moteur ne connait pas les squelettes : chaque sommet porte un numero (son « membre »), et une texture de demi-flottants
donne pour chaque image de chaque clip la matrice 3 x 4 de chaque numero (gfx.cpp, KVA1). Un numero est un melange d'os
arrondi au quart ; pour les squelettes il porte aussi le morceau qui se detache quand ils tombent en tas.
"""
import math, os, random
import numpy as np
from glb import GLB, mat, load
from meshlib import KITS, KIT, LAYER, P

FPS = 12
_g = GLB(KITS + '/Rig_Medium_General.glb'); _m = GLB(KITS + '/Rig_Medium_MovementBasic.glb')


class Rig:
    def __init__(s, g):
        j = g.j; sk = j['skins'][0]; s.g = g; s.name = {k: j['nodes'][k]['name'] for k in sk['joints']}; s.idx = {n: k for k, n in s.name.items()}
        s.par = {}
        for k in sk['joints']:
            for c in j['nodes'][k].get('children', []):
                if c in s.name: s.par[s.name[c]] = s.name[k]
        s.order = []
        def walk(n): s.order.append(n); [walk(c) for c in s.idx if s.par.get(c) == n]
        walk('root')
        s.clips = {a['name']: a for a in j['animations']}
        ib = g.acc(sk['inverseBindMatrices']).reshape(-1, 4, 4).transpose(0, 2, 1)
        s.inv = {s.name[k]: ib[i].astype(float) for i, k in enumerate(sk['joints'])}
        s.cache = {}

    def length(s, clip):
        a = s.clips[clip]; return max(s.g.j['accessors'][q['input']]['max'][0] for q in a['samplers'])

    def pose(s, clip, t):
        a = s.clips[clip]; loc = {n: dict(s.g.j['nodes'][k]) for n, k in s.idx.items()}
        for c in a['channels']:
            n = s.name.get(c['target']['node'])
            if n is None: continue
            q = a['samplers'][c['sampler']]
            for w in ('input', 'output'):
                if q[w] not in s.cache: s.cache[q[w]] = s.g.acc(q[w]).astype(float)
            T, V = s.cache[q['input']][:, 0], s.cache[q['output']]
            i = int(np.clip(np.searchsorted(T, t) - 1, 0, max(len(T) - 2, 0)))
            if len(T) == 1: v = V[0]
            else:
                k = float(np.clip((t - T[i]) / max(T[i + 1] - T[i], 1e-6), 0, 1)); A, B = V[i], V[i + 1]
                if c['target']['path'] == 'rotation' and A @ B < 0: B = -B
                v = A * (1 - k) + B * k
                if c['target']['path'] == 'rotation': v = v / np.linalg.norm(v)
            loc[n][c['target']['path']] = list(v)
        G = {}
        for n in s.order: G[n] = (G[s.par[n]] if n in s.par else np.eye(4)) @ mat(loc[n])
        return G


GEN, MOV = Rig(_g), Rig(_m)
REST = {n: np.linalg.inv(m) for n, m in GEN.inv.items()}; PAR = GEN.par
ORDER = GEN.order
KIDS = {n: [c for c in ORDER if PAR.get(c) == n] for n in ORDER}


def under(n): r = [n]; [r.extend(under(c)) for c in KIDS[n]]; return r
def rotm(ax, a):
    ax = np.array(ax, float); ax /= np.linalg.norm(ax); c, s = math.cos(a), math.sin(a); x, y, z = ax
    return np.array([[c + x*x*(1-c), x*y*(1-c) - z*s, x*z*(1-c) + y*s], [y*x*(1-c) + z*s, c + y*y*(1-c), y*z*(1-c) - x*s], [z*x*(1-c) - y*s, z*y*(1-c) + x*s, c + z*z*(1-c)]])
def rigid(R, t, about=(0, 0, 0)):
    m = np.eye(4); m[:3, :3] = R; about = np.array(about, float); m[:3, 3] = about - R @ about + np.array(t, float); return m
def between(a, b):
    a = a / np.linalg.norm(a); b = np.array(b, float); b = b / np.linalg.norm(b); v = np.cross(a, b); c = float(a @ b)
    if np.linalg.norm(v) < 1e-6: return np.eye(3) if c > 0 else rotm([1, 0, 0] if abs(a[0]) < .9 else [0, 1, 0], math.pi)
    return rotm(v, math.atan2(np.linalg.norm(v), c))


class Pose:
    """une pose que l'on plie : rotations en axes du monde autour d'une articulation, avec tout ce qu'elle porte"""
    AIM = {'upperarm': 'lowerarm', 'lowerarm': 'hand', 'upperleg': 'lowerleg', 'lowerleg': 'foot'}
    def __init__(s, G): s.G = {k: v.copy() for k, v in G.items()}
    def at(s, j): return s.G[j][:3, 3].copy()
    def rot(s, j, ax, deg):
        d = rigid(rotm({'x': (1, 0, 0), 'y': (0, 1, 0), 'z': (0, 0, 1)}[ax] if isinstance(ax, str) else ax, math.radians(deg)), (0, 0, 0), s.at(j))
        for k in under(j): s.G[k] = d @ s.G[k]
        return s
    def aim(s, j, dx, dy, dz):
        b, _, side = j.partition('.'); c = s.AIM[b] + '.' + side
        d = rigid(between(s.at(c) - s.at(j), (dx, dy, dz)), (0, 0, 0), s.at(j))
        for k in under(j): s.G[k] = d @ s.G[k]
        return s
    def arm(s, side, up, low): s.aim('upperarm.' + side, *up); return s.aim('lowerarm.' + side, *low)
    def leg(s, side, up, low): s.aim('upperleg.' + side, *up); return s.aim('lowerleg.' + side, *low)
    def move(s, x=0, y=0, z=0):
        d = rigid(np.eye(3), (x, y, z)); s.G = {k: d @ v for k, v in s.G.items()}; return s
    def turn(s, ax, deg, about=(0, 0, 0)):
        d = rigid(rotm({'x': (1, 0, 0), 'y': (0, 1, 0), 'z': (0, 0, 1)}[ax], math.radians(deg)), (0, 0, 0), about); s.G = {k: d @ v for k, v in s.G.items()}; return s


# --- les numeros des sommets -----------------------------------------------------------------------------------------

IDS = {}            # (melange, morceau) -> numero
def ident(mix, part=None):
    k = (mix, part)
    if k not in IDS: IDS[k] = len(IDS)
    return IDS[k]
ident((('root', 4),))
MERGE = {'wrist.l': 'hand.l', 'wrist.r': 'hand.r'}
PART = {'head': 'skull', 'spine': 'torso', 'chest': 'torso', 'hips': 'hips', 'root': 'hips'}
for _s in 'lr':
    PART.update({'upperarm.' + _s: 'au' + _s, 'lowerarm.' + _s: 'al' + _s, 'hand.' + _s: 'al' + _s, 'wrist.' + _s: 'al' + _s, 'handslot.' + _s: 'w' + _s,
                 'upperleg.' + _s: 'lu' + _s, 'lowerleg.' + _s: 'lu' + _s, 'foot.' + _s: 'fo' + _s, 'toes.' + _s: 'fo' + _s})
PARTS = ['fol', 'for', 'lul', 'lur', 'hips', 'torso', 'aul', 'aur', 'all', 'alr', 'wl', 'wr', 'skull']   # l'ordre ou un squelette se remonte


def quant(js, ws):
    """poids -> quarts ; tuple trie ((os, quarts)...)"""
    d = {}
    for j, w in zip(js, ws):
        if w > .02: j = MERGE.get(j, j); d[j] = d.get(j, 0) + float(w)
    t = sum(d.values()); top = sorted(d.items(), key=lambda q: -q[1])[:2]; t = sum(w for _, w in top)
    if len(top) == 1: return ((top[0][0], 4),)
    a = int(round(top[0][1] / t * 4))
    if a == 4: return ((top[0][0], 4),)
    return tuple(sorted(((top[0][0], a), (top[1][0], 4 - a))))


def simplify(V, N, C, L, I, ratio, err=.035):
    """moins de triangles, sans toucher aux couleurs ni aux morceaux (meshoptimizer)"""
    if ratio >= 1: return V, N, C, L, I
    import meshoptimizer as mo, ctypes; z = ctypes.c_size_t   # pip install meshoptimizer
    key = np.c_[np.round(V, 5), np.round(N, 2), C[:, :2], C[:, 2] // 64, L]; _, f, inv = np.unique(key, axis=0, return_index=True, return_inverse=True); inv = inv.reshape(-1)
    V, N, C, L, I = V[f], N[f], C[f], L[f], inv[I]
    at = np.ascontiguousarray(np.c_[N * .25, (C[:, 0:1] * 3 + C[:, 1:2]) * .5, C[:, 2:3] / 128, L[:, None] * .02].astype(np.float32)); out = np.zeros(I.size, np.uint32); v = np.ascontiguousarray(V.astype(np.float32))
    n = mo.simplify_with_attributes(out, I.astype(np.uint32).ravel(), v, at, np.ones(at.shape[1], np.float32), index_count=z(I.size), vertex_count=z(len(V)), vertex_positions_stride=z(12), vertex_attributes_stride=z(at.shape[1] * 4), attribute_count=z(at.shape[1]), target_index_count=z(int(I.size * ratio) // 3 * 3), target_error=ctypes.c_float(err), options=0)
    J = out[:n].reshape(-1, 3).astype(int); u, inv = np.unique(J, return_inverse=True)
    return V[u], N[u], C[u], L[u], inv.reshape(-1, 3)


_kit = {}
def character(m, k, name, bones=False, only=None, skip=(), glow=('Eyes',), recolor=None, ratio=.5):
    """ajoute au modele m le personnage name du kit k, en pose de repos ; bones : il peut tomber en morceaux"""
    path = '%s/%s/Models/GLB format/%s.glb' % (KITS, KIT[k], name)
    if path not in _kit: _kit[path] = GLB(path)
    g = _kit[path]; j = g.j; W = {}; par = {}
    def walk(i, M, p):
        M = M @ mat(j['nodes'][i]); W[i] = M; par[i] = p
        for c in j['nodes'][i].get('children', []): walk(c, M, i)
    for r in j['scenes'][0]['nodes']: walk(r, np.eye(4), None)
    jn = [j['nodes'][q]['name'] for q in j['skins'][0]['joints']]
    for i, nd in enumerate(j['nodes']):
        if 'mesh' not in nd: continue
        nm = nd['name'].replace(name + '_', '').split('_')[-1]
        if (only and nm not in only) or nm in skip: continue
        for pr in j['meshes'][nd['mesh']]['primitives']:
            a = pr['attributes']; V = g.acc(a['POSITION']).astype(float); N = g.acc(a['NORMAL']).astype(float); UV = g.acc(a['TEXCOORD_0']).astype(float); I = g.acc(pr['indices']).reshape(-1, 3).astype(int)
            if 'JOINTS_0' in a and 'skin' in nd: J, Q = g.acc(a['JOINTS_0']), g.acc(a['WEIGHTS_0']); mix = [quant([jn[q] for q in x], y) for x, y in zip(J, Q)]
            else:
                p = par[i]
                while j['nodes'][p]['name'] not in REST: p = par[p]
                V = V @ W[i][:3, :3].T + W[i][:3, 3]; N = N @ np.linalg.inv(W[i][:3, :3]); mix = [((MERGE.get(j['nodes'][p]['name'], j['nodes'][p]['name']), 4),)] * len(V)
            u = np.clip((UV[:, 0] % 1.0001) * 16, 0, 15.99).astype(int); v = np.clip(UV[:, 1] * 256, 0, 255)
            row = np.zeros(len(V), int); row[I.ravel()] = np.repeat((v[I].mean(1) // 64).astype(int), 3); v = np.clip(v, row * 64 + 1, row * 64 + 62)
            C = np.c_[np.full(len(V), LAYER[k]), u, v].astype(float)
            def paint(ix, col): pc, pr = P[col][0], P[col][1]; C[ix] = np.c_[np.zeros(ix.sum()), np.full(ix.sum(), pc), pr * 64 + (v[ix] - row[ix] * 64)]
            if nm in glow: paint(np.ones(len(V), bool), 'neony')
            for (mesh, pair, r), col in (recolor or {}).items():
                if mesh in (None, nm): paint((u // 2 == pair) & (row == r), col)
            if bones:   # chaque triangle appartient a un morceau ; ses sommets sont a lui
                dom = [max(q, key=lambda z: z[1])[0] for q in mix]; pt = []
                for t in I: s = [PART[dom[q]] for q in t]; pt.append(max(set(s), key=s.count))
                key = {}; V2, N2, C2, L2, I2 = [], [], [], [], []
                for t, p in zip(I, pt):
                    r = []
                    for q in t:
                        z = (int(q), p)
                        if z not in key:
                            key[z] = len(V2); V2.append(V[q]); N2.append(N[q]); C2.append(C[q]); L2.append(ident(mix[q], p))
                        r.append(key[z])
                    I2.append(r)
                V, N, C, L, I = map(np.array, (V2, N2, C2, L2, I2))
            else: L = np.array([ident(q) for q in mix])
            V, N, C, L, I = simplify(V, N, C, L, I, ratio)
            m.add(V, N, C, I, L)
    m.piv[0] = [0, 0, 0, 100]


def held(m, side='r', bones=False):
    """pour un objet tenu : place la suite dans la main (pose de repos) ; m.pop() ensuite"""
    m.limb = ident((('handslot.' + side, 4),), 'w' + side if bones else None); m.piv[0] = [0, 0, 0, 100]
    M = REST['handslot.' + side]; A, t = m.stack[-1]; m.stack.append((A @ M[:3, :3], A @ M[:3, 3] + t)); return m
def worn(m, joint, bones=False):
    m.limb = ident(((joint, 4),), PART[joint] if bones else None); m.piv[0] = [0, 0, 0, 100]; return m


# les os d'autres corps (le dragon) : (parent, pivot) ; une image peut porter '#' : {os : [(axe, degres)...]}
EXTRA = {}
def bone(n, parent, piv): EXTRA[n] = (parent, np.array(piv, float)); return ident(((n, 4),))
def extra(fr):
    q = fr.get('#', {}); M = {}
    for n, (p, c) in EXTRA.items():
        m = np.eye(4)
        for ax, v in q.get(n, []): m = m @ (rigid(np.eye(3), v) if ax == 'm' else rigid(rotm({'x': (1, 0, 0), 'y': (0, 1, 0), 'z': (0, 0, 1)}[ax], math.radians(v)), (0, 0, 0), c))
        M[n] = (M[p] if p else np.eye(4)) @ m
    return M
def xclip(name, secs, f, loop=True):
    n = max(2, int(round(secs * FPS)) + 1); g = GEN.pose('Idle_A', 0); clip(name, [{**g, '#': f(i / (n - 1))} for i in range(n)], loop, (n - 1) / secs)


# --- les clips -------------------------------------------------------------------------------------------------------

CLIPS = []          # (nom, boucle, vitesse, [image])   image : {os : matrice} ou (image, {morceau : matrice})
def clip(name, frames, loop=False, fps=FPS): CLIPS.append([name, loop, fps, frames])
def kay(name, src, loop=False, speed=1.0, rig=None, fix=None, t0=0, t1=None):
    r = rig or (GEN if src in GEN.clips else MOV); L = (r.length(src) if t1 is None else t1) - t0; n = max(2, int(round(L * FPS)) + 1); F = []
    for i in range(n):
        p = Pose(r.pose(src, t0 + L * i / (n - 1)))
        if fix: fix(p, i / (n - 1))
        F.append(p.G)
    clip(name, F, loop, (n - 1) / (L / speed))
def act(name, secs, f, loop=True, base='Idle_A'):
    """f (pose, u) plie la pose d'attente ; u de 0 a 1"""
    n = max(2, int(round(secs * FPS)) + 1); L = GEN.length(base); F = []
    for i in range(n):
        u = i / (n - 1); p = Pose(GEN.pose(base, (u * L) if loop else 0)); f(p, u); F.append(p.G)
    clip(name, F, loop, (n - 1) / secs)


TAU = 2 * math.pi
sn = lambda u, k=1, o=0: math.sin(TAU * (u * k + o))
def keys(u, *k):
    """valeur a u dans une suite (instant, valeur), adoucie"""
    for (a, x), (b, y) in zip(k, k[1:]):
        if u <= b:
            q = np.clip((u - a) / max(b - a, 1e-6), 0, 1); q = q * q * (3 - 2 * q); return np.array(x, float) * (1 - q) + np.array(y, float) * q
    return np.array(k[-1][1], float)
def both(p, up, low):
    for s, q in (('l', 1), ('r', -1)): p.arm(s, (up[0] * q, up[1], up[2]), (low[0] * q, low[1], low[2]))


def build_clips():
    kay('idle', 'Idle_A', True); kay('idle2', 'Idle_B', True); kay('walk', 'Walking_A', True); kay('walk2', 'Walking_B', True); kay('walk3', 'Walking_C', True); kay('run', 'Running_A', True); kay('run2', 'Running_B', True)
    kay('use', 'Use_Item'); kay('interact', 'Interact'); kay('pick', 'PickUp'); kay('throw', 'Throw'); kay('hit', 'Hit_A'); kay('hit2', 'Hit_B'); kay('ko', 'Death_A'); kay('ko2', 'Death_B'); kay('jump', 'Jump_Full_Short'); kay('land', 'Spawn_Air')

    # la peur : on court les bras en l'air
    def flee(p, u): both(p, (.35, 1, .1 + .2 * sn(u, 2)), (.1, 1, .25 * sn(u, 2, .25))); p.rot('head', 'x', -8)
    kay('flee', 'Running_A', True, 1.15, fix=flee)
    def carry(p, u): both(p, (.25, -.75, .6), (-.25, .05, 1))
    kay('carry', 'Walking_A', True, fix=carry)
    def sneak(p, u): p.rot('spine', 'x', 22); p.rot('head', 'x', -14); both(p, (.3, -.6, .7), (-.1, .5, .9))
    kay('sneak', 'Walking_C', True, .8, fix=sneak)

    def swing(p, u):     # un grand coup d'epee, de haut en bas
        a = keys(u, (0, (-.5, -.6, .4)), (.32, (-.45, .85, -.35)), (.52, (-.25, -.15, 1)), (.68, (.1, -.75, .7)), (1, (-.5, -.6, .4))); b = keys(u, (0, (-.2, .2, 1)), (.32, (-.1, .9, -.6)), (.52, (.05, -.1, 1)), (.68, (.3, -.9, .6)), (1, (-.2, .2, 1)))
        p.arm('r', a, b); p.arm('l', (.7, -.6, .4), (-.2, .1, 1)); p.rot('spine', 'x', keys(u, (0, 0), (.3, -12), (.6, 20), (1, 0))); p.rot('spine', 'y', keys(u, (0, 0), (.3, -22), (.6, 24), (1, 0)))
    act('swing', .72, swing, False)
    def slash(p, u):     # un coup de cote
        x = keys(u, (0, -.3), (.3, -1.3), (.58, 1.0), (1, -.3)); z = keys(u, (0, .8), (.3, -.4), (.58, .9), (1, .8)); p.arm('r', (x, -.1, z), (x * .8 + .1, .05, z + .25)); p.arm('l', (.8, -.7, 0), (.3, -.2, .9))
        p.rot('spine', 'y', keys(u, (0, 0), (.3, -38), (.58, 38), (1, 0)))
    act('slash', .66, slash, False)
    def cast(p, u):      # un sort : on leve, puis on pousse
        k = keys(u, (0, (0.5, -.7, .4)), (.4, (.45, .9, .1)), (.55, (.15, .1, 1)), (.8, (.15, .1, 1)), (1, (.5, -.7, .4))); both(p, k, k + np.array([-.3, .15, .2])); p.rot('spine', 'x', keys(u, (0, 0), (.4, -14), (.58, 12), (1, 0)))
    act('cast', 1.1, cast, False)
    def block(p, u): p.arm('l', (.35, -.15, .9), (-.7, .55, .7)); p.arm('r', (-.6, -.6, -.2), (-.2, .3, .9)); p.rot('spine', 'x', 10 + 3 * sn(u)); p.rot('spine', 'y', -14); p.move(0, -.03)
    act('block', .8, block)
    def ready(p, u): p.arm('r', (-.6, -.45, .55), (-.05, .55 + .1 * sn(u), .85)); p.arm('l', (.55, -.55, .55), (-.2, .35, .9)); p.rot('spine', 'x', 8 + 2 * sn(u)); p.move(0, -.02 + .015 * sn(u, 2))
    act('ready', .9, ready)
    def cheer(p, u): both(p, (.55, 1, .05 + .15 * sn(u, 2)), (.15 + .2 * sn(u, 2), 1, .1)); p.rot('head', 'x', -12); p.move(0, .14 * abs(sn(u)))
    act('cheer', .9, cheer)
    def fist(p, u): p.arm('r', (-.35, .9, .25), (-.05, 1, .1 + .35 * max(0, sn(u, 2)))); p.arm('l', (.75, -.65, .1), (-.5, -.35, .5)); p.rot('head', 'x', -10); p.move(0, .05 * abs(sn(u, 2)))
    act('triumph', 1.2, fist)
    def scared(p, u): both(p, (.25, -.25, .8), (-.35, .9, .25)); p.rot('spine', 'x', 14); p.rot('head', 'y', 9 * sn(u, 2)); p.move(.012 * sn(u, 9), -.02)
    act('scared', 1.0, scared)
    def yawn(p, u): k = float(keys(u, (0, 0), (.25, 1), (.7, 1), (1, 0))); p.arm('r', (-.45, -.7 + .4 * k, .5 * k + .1), (-.25 + .65 * k, -.6 + 1.5 * k, .3 + .3 * k)); p.arm('l', (.4 + .4 * k, -.8 + 1.7 * k, 0), (.2, -.6 + 1.6 * k, .2)); p.rot('head', 'x', -24 * k); p.rot('spine', 'x', -7 * k)
    act('yawn', 2.0, yawn, False)
    def think(p, u): p.arm('r', (-.3, -.6, .65), (.35, .85, .45)); p.arm('l', (.45, -.75, .35), (-.95, -.05, .45)); p.rot('head', 'z', 7 + 5 * sn(u)); p.rot('head', 'x', 6)
    act('think', 2.4, think)
    def talk(p, u): p.arm('r', (-.5, -.65, .45), (-.15 + .25 * sn(u, 2), .25 + .3 * sn(u, 3), .9)); p.arm('l', (.5, -.7, .4), (.1 + .2 * sn(u, 2, .3), .1 + .25 * sn(u, 2, .5), .9)); p.rot('head', 'y', 7 * sn(u)); p.rot('head', 'x', 4 * sn(u, 4))
    act('talk', 1.9, talk)
    def look(p, u): p.rot('head', 'y', 42 * sn(u)); p.rot('spine', 'y', 12 * sn(u)); p.rot('head', 'x', -8)
    act('look', 2.6, look)
    def dance(p, u):
        for s, q in (('l', 1), ('r', -1)): k = sn(u, 2, 0 if q > 0 else .5); p.arm(s, (q * .8, .1 + .5 * k, .4), (q * .1, .8 + .3 * k, .5))
        p.rot('spine', 'z', 10 * sn(u, 2)); p.rot('spine', 'y', 16 * sn(u)); p.move(.07 * sn(u), .06 * abs(sn(u, 2)))
    act('dance', 1.25, dance)
    def bow(p, u): k = float(keys(u, (0, 0), (.3, 1), (.7, 1), (1, 0))); p.arm('r', (-.5, -.8 + .2 * k, .3 * k), (-.2 + .8 * k, -.6 + .3 * k, .5)); p.arm('l', (.5 + .4 * k, -.8 + .5 * k, -.3 * k), (.5, -.4, -.2)); p.rot('spine', 'x', 48 * k); p.rot('head', 'x', 12 * k)
    act('bow', 1.8, bow, False)
    def sit(p, u):
        p.move(0, -.24)
        for s, q in (('l', 1), ('r', -1)): p.leg(s, (q * .12, -.05, 1), (0, -1, .1)); p.arm(s, (q * .35, -.8, .35), (-q * .15, -.25, .9))
    def sitting(p, u): sit(p, u); p.rot('head', 'y', 12 * sn(u))
    act('sit', 2.4, sitting)
    def drink(p, u): sit(p, u); k = float(keys(u, (0, 0), (.22, 0), (.38, 1), (.62, 1), (.78, 0), (1, 0))); p.arm('r', (-.4, -.6 + .35 * k, .6), (.1 + .35 * k, .25 + .75 * k, .8 - .3 * k)); p.rot('head', 'x', -16 * k)
    act('drink', 2.6, drink)
    def ground(p, u):    # assis par terre
        p.move(0, -.40)
        for s, q in (('l', 1), ('r', -1)): p.leg(s, (q * .55, .12, .9), (-q * .55, -.35, .5)); p.arm(s, (q * .4, -.75, .35), (-q * .3, -.05, .9))
        p.rot('head', 'y', 14 * sn(u)); p.rot('spine', 'x', 6)
    act('ground', 2.4, ground)
    def hammer(p, u): k = float(keys(u, (0, 1), (.45, 1), (.62, 0), (1, 1))); p.arm('r', (-.35, -.5 + .7 * k, .75), (.05, -.45 + 1.4 * k, .9 - .5 * k)); p.arm('l', (.4, -.7, .55), (-.2, -.2, .9)); p.rot('spine', 'x', 20 - 9 * k)
    act('hammer', .62, hammer)
    def crank(p, u): a = TAU * u; both(p, (.25, -.5 + .3 * math.sin(a), .8), (-.15, .1 + .5 * math.sin(a), .9 + .3 * math.cos(a))); p.rot('spine', 'x', 12 + 7 * math.sin(a))
    act('crank', .7, crank)
    def pull(p, u): k = float(keys(u, (0, 0), (.3, 1), (.55, -.6), (.8, -.6), (1, 0))); both(p, (.2, .1 + .5 * k, .9), (-.1, .2 + .5 * k, .8)); p.rot('spine', 'x', 10 * k + 4)
    act('pull', 1.2, pull, False)
    def laugh(p, u): both(p, (.55, -.75, .3), (-.75, -.1, .65)); p.rot('spine', 'x', -10 + 5 * sn(u, 3)); p.rot('head', 'x', -14 + 7 * sn(u, 3)); p.move(0, .02 * abs(sn(u, 3)))
    act('laugh', 1.1, laugh)
    def sulk(p, u): both(p, (.18, -1, .05), (.02, -1, .12)); p.rot('spine', 'x', 14); p.rot('head', 'x', 24); p.rot('head', 'y', 8 * sn(u))
    act('sulk', 2.6, sulk)
    def kneel(p, u): p.move(0, -.22); p.leg('l', (.1, -.15, 1), (0, -1, 0)); p.leg('r', (-.1, -1, -.1), (0, -.15, -1)); p.arm('r', (-.3, -.1, 1), (0, .3, 1)); p.arm('l', (.5, -.7, .3), (-.6, .1, .7)); p.rot('head', 'x', -14)
    act('kneel', 2.0, kneel)
    def push(p, u): both(p, (.25, .05, .95), (0, .1, 1)); p.rot('spine', 'x', 16 + 5 * sn(u, 2)); p.move(0, 0, .04 * sn(u, 2))
    act('push', .8, push)
    def doc(p, u): p.arm('l', (.35, -.7, .55), (-.55, .2, .85)); k = sn(u, 4); p.arm('r', (-.4, -.65, .5), (.35 + .06 * k, .2 + .04 * k, .9)); p.rot('head', 'x', 16)
    act('write', 1.6, doc)
    def wave(p, u): p.arm('r', (-.6, .7, .1), (-.15 + .45 * sn(u, 2), 1, .1)); p.rot('head', 'z', -5)
    act('wave', 1.0, wave)
    def frozen(p, u): both(p, (.8, -.2, .3), (.3, .7, .5)); p.rot('head', 'x', -5); p.move(.008 * sn(u, 6))
    act('oops', .6, frozen)
    # la tete sous le bras : le squelette en retard ; puis il la remet
    def head_off(p, u):
        p.arm('r', (-.35, -.75, .35), (.35, .1, .9)); h = p.at('hand.r') + np.array([.10, .10, .12]); p.G['head'] = rigid(rotm((1, 0, 0), .15), (0, 0, 0)) @ p.G['head']; p.G['head'][:3, 3] = h + np.array([0, -.16, .06])
    kay('late', 'Running_B', True, fix=head_off)
    def head_on(p, u):
        k = float(keys(u, (0, 0), (.45, 1), (1, 1))); top = p.G['head'].copy(); a = np.array([-.3, -.75 + 1.2 * k, .45 - .2 * k]); b = np.array([.35, .1 + 1.0 * k, .9 - .6 * k])
        if u < .75: p.arm('r', a, b)
        if u < .45: h = p.at('hand.r') + np.array([.10, -.06, .18]); q = p.G['head'].copy(); q[:3, 3] = h * (1 - k) + top[:3, 3] * k + np.array([0, .25 * math.sin(math.pi * k), 0]); p.G['head'] = q
        else: p.rot('head', 'y', 200 * (1 - float(keys(u, (.45, 0), (.85, 1), (1, 1)))))
    act('headon', 1.3, head_on, False)
    L = GEN.pose('Death_A', .8); clip('lie', [L, L], True, 1); clip('getup', [GEN.pose('Death_A', .8 * (1 - i / 9)) for i in range(10)], False)
    falls()


# --- tomber en tas d'os, et se remonter --------------------------------------------------------------------------------

BODY = {}           # morceau -> points (pose de repos) : rempli par models.py avant build_clips, pour savoir ou est le sol
def falls():
    for v, (seed, src) in enumerate(((3, 'Hit_A'), (11, 'Hit_B'), (29, 'Hit_A'))):
        rnd = random.Random(seed); base = GEN.pose(src, .10); lead = [GEN.pose(src, t) for t in (0, .05)]; dt = 1 / 240; S = {}
        inv = GEN.inv
        for pt in PARTS:
            pts = BODY[pt]; M = np.stack([base[j] @ inv[j] for j, _ in pts]); X = np.einsum('nij,nj->ni', M[:, :3, :3], np.array([q for _, q in pts])) + M[:, :3, 3]
            c = (X.min(0) + X.max(0)) / 2; a = rnd.uniform(0, TAU); sp = rnd.uniform(.5, 1.35) * (1.5 if pt in ('skull', 'wl', 'wr') else 1)
            S[pt] = dict(X=X - c, c=c.copy(), c0=c, R=np.eye(3), v=np.array([math.cos(a) * sp, rnd.uniform(.2, 1.3) + (1.0 if pt == 'skull' else 0), math.sin(a) * sp]), w=np.array([rnd.uniform(-7, 7) for _ in range(3)]))
        F = []; steps = int(1.35 / dt); every = int(round(1 / FPS / dt))
        for i in range(steps + 1):
            if i % every == 0: F.append({pt: q['c'][None].repeat(1, 0) * 0 + 0 if False else (q['R'].copy(), q['c'].copy()) for pt, q in S.items()})
            for pt, q in S.items():
                q['v'][1] -= 11 * dt; q['c'] = q['c'] + q['v'] * dt; n = np.linalg.norm(q['w'])
                if n > 1e-5: q['R'] = rotm(q['w'], n * dt) @ q['R']
                Y = q['X'] @ q['R'].T; k = int(Y[:, 1].argmin()); low = Y[k, 1] + q['c'][1]
                if low < .012:
                    q['c'][1] += .012 - low; r = Y[k]
                    if q['v'][1] < 0: q['v'][1] *= -.32
                    q['v'][[0, 2]] *= .90
                    # le poids fait basculer la piece vers son assise
                    q['w'] = q['w'] * .90 + np.cross(np.array([0, 1, 0]), -np.array([r[0], 0, r[2]])) * -14 * dt * 6 * (-1)
                    if i > steps * .75: q['w'] *= .9; q['v'][[0, 2]] *= .8
        def mats(fr): return {pt: rigid(R, c - R @ S[pt]['c0']) for pt, (R, c) in fr.items()}
        fall = [(g, None) for g in lead] + [(base, mats(f)) for f in F]
        clip('fall%d' % v, fall, False, FPS)
        clip('pile%d' % v, [fall[-1], fall[-1]], True, 1)
        # se remonter : des pieds a la tete, chaque piece vole a sa place ; le crane arrive en dernier et rebondit
        end = GEN.pose('Idle_A', 0); last = F[-1]; n = int(round(.95 * FPS)) + 1; R = []
        for i in range(n):
            u = i / (n - 1); d = {}
            for o, pt in enumerate(PARTS):
                t0 = o / len(PARTS) * .60; k = float(np.clip((u - t0) / .30, 0, 1)); k = k * k * (3 - 2 * k); (A, c) = last[pt]; c0 = S[pt]['c0']
                ang = math.acos(np.clip((np.trace(A) - 1) / 2, -1, 1)); ax = np.array([A[2, 1] - A[1, 2], A[0, 2] - A[2, 0], A[1, 0] - A[0, 1]])
                Q = rotm(ax, ang * (1 - k)) if np.linalg.norm(ax) > 1e-6 else np.eye(3)
                p = c * (1 - k) + c0 * k + np.array([0, .30 * math.sin(math.pi * k), 0])
                if pt == 'skull' and u > .90: p = p + np.array([0, .05 * math.sin(math.pi * (u - .90) / .10), 0])
                d[pt] = rigid(Q, p - Q @ c0)
            R.append((base, d))
        R.append((end, None)); clip('rise%d' % v, R, False, FPS * 1.05)


def matrices():
    """-> (texture de demi-flottants, hauteur x largeur x 4) et la table des clips"""
    ids = sorted(IDS.items(), key=lambda q: q[1]); rows = []; tab = []
    def row(fr):
        parts = None
        if isinstance(fr, tuple): fr, parts = fr
        M = {j: fr[j] @ GEN.inv[j] for j in ORDER}; M.update(extra(fr)); out = np.zeros((len(ids), 3, 4))
        for (mix, pt), k in ids:
            m = sum(M[j] * (w / 4) for j, w in mix)
            if parts and pt in parts: m = parts[pt] @ m
            out[k] = m[:3]
        return out.reshape(-1, 4)
    for name, loop, fps, F in CLIPS:
        tab.append((name, len(rows), len(F), fps, int(loop))); rows += [row(f) for f in F]
    return np.stack(rows).astype(np.float16), tab


def body(k, name):
    """les points de chaque morceau, d'apres un squelette du kit (pour falls)"""
    g = GLB('%s/%s/Models/GLB format/%s.glb' % (KITS, KIT[k], name)); j = g.j; jn = [j['nodes'][q]['name'] for q in j['skins'][0]['joints']]
    for nd in j['nodes']:
        if 'mesh' not in nd or 'skin' not in nd: continue
        a = j['meshes'][nd['mesh']]['primitives'][0]['attributes']; V, J, W = g.acc(a['POSITION']).astype(float), g.acc(a['JOINTS_0']), g.acc(a['WEIGHTS_0'])
        for v, js, w in zip(V, J, W): q = jn[js[w.argmax()]]; q = MERGE.get(q, q); BODY.setdefault(PART[q], []).append((q, v))
    for s in 'lr': M = REST['handslot.' + s]; BODY['w' + s] = [('handslot.' + s, M[:3, 3] + M[:3, :3] @ np.array(p)) for p in ((.12, -.15, .12), (-.12, -.15, -.12), (.12, .75, .12), (-.12, .75, -.12), (.2, .3, 0), (-.2, .3, 0))]
