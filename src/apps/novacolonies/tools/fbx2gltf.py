#!/usr/bin/env python3
# fbx2gltf.py -- convertit un FBX binaire (vaisseaux CraftPix) en glTF 2.0 (.gltf + .bin), lu ensuite par le même
# chargeur que les modèles KayKit. Géométries, UV, normales, hiérarchie des modèles (Lcl Translation/Rotation/Scaling,
# PreRotation), axes de GlobalSettings ramenés en Y vers le haut ; la texture (palette) est donnée en argument.
#   python3 -I fbx2gltf.py modele.fbx sortie.gltf [texture.png]
import json, math, struct, sys, zlib


def read_fbx(data):
    if not data.startswith(b'Kaydara FBX Binary'):
        raise SystemExit('fbx2gltf : pas un FBX binaire')
    version = struct.unpack_from('<I', data, 23)[0]
    wide = version >= 7500
    pos = 27

    def prop(p):
        t = chr(data[p]); p += 1
        if t == 'Y': return struct.unpack_from('<h', data, p)[0], p + 2
        if t == 'C': return data[p] != 0, p + 1
        if t == 'I': return struct.unpack_from('<i', data, p)[0], p + 4
        if t == 'F': return struct.unpack_from('<f', data, p)[0], p + 4
        if t == 'D': return struct.unpack_from('<d', data, p)[0], p + 8
        if t == 'L': return struct.unpack_from('<q', data, p)[0], p + 8
        if t in 'SR':
            n = struct.unpack_from('<I', data, p)[0]; p += 4
            raw = data[p:p + n]
            return (raw.decode('utf-8', 'replace') if t == 'S' else raw), p + n
        if t in 'fdlib':
            n, enc, clen = struct.unpack_from('<III', data, p); p += 12
            raw = data[p:p + clen]; p += clen
            if enc == 1:
                raw = zlib.decompress(raw)
            fmt = {'f': 'f', 'd': 'd', 'l': 'q', 'i': 'i', 'b': 'B'}[t]
            return list(struct.unpack('<%d%s' % (n, fmt), raw[:n * struct.calcsize(fmt)])), p
        raise SystemExit('fbx2gltf : propriété inconnue %r' % t)

    def node(p):
        if wide:
            end, nprops, plen = struct.unpack_from('<QQQ', data, p); p += 24
        else:
            end, nprops, plen = struct.unpack_from('<III', data, p); p += 12
        nl = data[p]; p += 1
        if end == 0:
            return None, p
        name = data[p:p + nl].decode('ascii', 'replace'); p += nl
        props = []
        for _ in range(nprops):
            v, p = prop(p)
            props.append(v)
        kids = []
        while p < end:
            k, p = node(p)
            if k is None:
                break
            kids.append(k)
        return {'name': name, 'props': props, 'kids': kids}, end

    top = []
    while pos < len(data) - 13:
        n, pos = node(pos)
        if n is None:
            break
        top.append(n)
    return top


def child(n, name):
    for k in n['kids']:
        if k['name'] == name:
            return k
    return None


def props70(n):
    out = {}
    p = child(n, 'Properties70')
    if p:
        for k in p['kids']:
            if k['name'] == 'P':
                out[k['props'][0]] = k['props'][4:]
    return out


def euler_matrix(deg, order=0):
    # FBX : rotation XYZ (eEulerXYZ) = Rz * Ry * Rx appliquée au vecteur
    x, y, z = [math.radians(a) for a in deg]
    cx, sx, cy, sy, cz, sz = math.cos(x), math.sin(x), math.cos(y), math.sin(y), math.cos(z), math.sin(z)
    rx = [[1, 0, 0], [0, cx, -sx], [0, sx, cx]]
    ry = [[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]]
    rz = [[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]]
    return mm(rz, mm(ry, rx))


def mm(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def mv(a, v):
    return [sum(a[i][k] * v[k] for k in range(3)) for i in range(3)]


def main():
    src, out = sys.argv[1], sys.argv[2]
    tex = sys.argv[3] if len(sys.argv) > 3 else None
    top = read_fbx(open(src, 'rb').read())
    gs = {}
    for n in top:
        if n['name'] == 'GlobalSettings':
            gs = props70(n)
    up = int(gs.get('UpAxis', [1])[0]); ups = int(gs.get('UpAxisSign', [1])[0])
    front = int(gs.get('FrontAxis', [2])[0]); fs = int(gs.get('FrontAxisSign', [1])[0])
    coord = int(gs.get('CoordAxis', [0])[0]); cs = int(gs.get('CoordAxisSign', [1])[0])
    unit = float(gs.get('UnitScaleFactor', [1.0])[0])
    # matrice du repère du fichier vers X droite, Y haut, Z avant
    axes = [[0.0] * 3 for _ in range(3)]
    axes[0][coord] = cs
    axes[1][up] = ups
    axes[2][front] = fs
    print('fbx2gltf : %s : haut %d%+d, avant %d%+d, droite %d%+d, unité %g' % (src.split('/')[-1], up, ups, front, fs, coord, cs, unit))
    objects = {}
    conns = []
    for n in top:
        if n['name'] == 'Objects':
            for o in n['kids']:
                objects[o['props'][0]] = o
        elif n['name'] == 'Connections':
            for c in n['kids']:
                if c['name'] == 'C' and c['props'][0] == 'OO':
                    conns.append((c['props'][1], c['props'][2]))
    parent = {}
    geom_of = {}
    for ch, pa in conns:
        co, po = objects.get(ch), objects.get(pa)
        if co and co['name'] == 'Geometry' and po and po['name'] == 'Model':
            geom_of.setdefault(pa, []).append(ch)
        elif co and co['name'] == 'Model':
            parent[ch] = pa if po and po['name'] == 'Model' else 0

    def local(mid):
        p = props70(objects[mid])
        t = p.get('Lcl Translation', [0, 0, 0])
        r = p.get('Lcl Rotation', [0, 0, 0])
        s = p.get('Lcl Scaling', [1, 1, 1])
        pre = p.get('PreRotation', [0, 0, 0])
        rot = mm(euler_matrix(pre), euler_matrix(r))
        m = [[rot[i][j] * s[j] for j in range(3)] for i in range(3)]
        return m, list(t)

    def world(mid):
        m, t = local(mid)
        pa = parent.get(mid, 0)
        while pa:
            pm, pt = local(pa)
            t = [a + b for a, b in zip(mv(pm, t), pt)]
            m = mm(pm, m)
            pa = parent.get(pa, 0)
        return m, t

    positions, normals, uvs, indices = [], [], [], []
    for mid, geoms in geom_of.items():
        m, t = world(mid)
        nm = m  # (échelle uniforme supposée pour les normales)
        for gid in geoms:
            g = objects[gid]
            verts = child(g, 'Vertices')['props'][0]
            pvi = child(g, 'PolygonVertexIndex')['props'][0]
            le_n = child(g, 'LayerElementNormal')
            le_uv = child(g, 'LayerElementUV')

            def layer(le, key, idxkey, comps):
                if not le:
                    return None
                mapping = child(le, 'MappingInformationType')['props'][0]
                ref = child(le, 'ReferenceInformationType')['props'][0]
                vals = child(le, key)['props'][0]
                idx = child(le, idxkey)['props'][0] if ref != 'Direct' and child(le, idxkey) else None
                return mapping, vals, idx, comps

            ln = layer(le_n, 'Normals', 'NormalsIndex', 3)
            lu = layer(le_uv, 'UV', 'UVIndex', 2)

            def fetch(l, pv, vi):
                mapping, vals, idx, c = l
                k = pv if mapping.startswith('ByPolygonVertex') else vi
                if idx is not None:
                    k = idx[k]
                return vals[k * c:k * c + c]

            poly = []
            pv = 0
            for raw in pvi:
                vi = raw if raw >= 0 else ~raw
                p = verts[vi * 3:vi * 3 + 3]
                p = [a + b for a, b in zip(mv(m, p), t)]
                p = mv(axes, p)
                nn = fetch(ln, pv, vi) if ln else [0, 1, 0]
                nn = mv(axes, mv(nm, nn))
                l = math.sqrt(sum(a * a for a in nn)) or 1
                nn = [a / l for a in nn]
                uv = fetch(lu, pv, vi) if lu else [0, 0]
                poly.append((p, nn, [uv[0], 1.0 - uv[1]]))
                pv += 1
                if raw < 0:
                    base = len(positions)
                    for (pp, nnn, uu) in poly:
                        positions.append(pp); normals.append(nnn); uvs.append(uu)
                    for k in range(1, len(poly) - 1):
                        indices += [base, base + k, base + k + 1]
                    poly = []
    # le repère d'axes peut être miroir : remettre l'ordre des faces
    det = (axes[0][0] * (axes[1][1] * axes[2][2] - axes[1][2] * axes[2][1]) - axes[0][1] * (axes[1][0] * axes[2][2] - axes[1][2] * axes[2][0])
           + axes[0][2] * (axes[1][0] * axes[2][1] - axes[1][1] * axes[2][0]))
    if det < 0:
        for i in range(0, len(indices), 3):
            indices[i + 1], indices[i + 2] = indices[i + 2], indices[i + 1]
    binp = out[:-5] + '.bin'
    blob = b''.join(struct.pack('<3f', *p) for p in positions)
    nb = b''.join(struct.pack('<3f', *n) for n in normals)
    ub = b''.join(struct.pack('<2f', *u) for u in uvs)
    ib = b''.join(struct.pack('<I', i) for i in indices)
    open(binp, 'wb').write(blob + nb + ub + ib)
    lo = [min(p[k] for p in positions) for k in range(3)]
    hi = [max(p[k] for p in positions) for k in range(3)]
    n = len(positions)
    views = [(0, len(blob)), (len(blob), len(nb)), (len(blob) + len(nb), len(ub)), (len(blob) + len(nb) + len(ub), len(ib))]
    doc = {
        'asset': {'version': '2.0', 'generator': 'novacolonies fbx2gltf'},
        'scene': 0, 'scenes': [{'nodes': [0]}],
        'nodes': [{'mesh': 0, 'name': src.split('/')[-1][:-4]}],
        'buffers': [{'uri': binp.split('/')[-1], 'byteLength': len(blob) + len(nb) + len(ub) + len(ib)}],
        'bufferViews': [{'buffer': 0, 'byteOffset': o, 'byteLength': l} for o, l in views],
        'accessors': [
            {'bufferView': 0, 'componentType': 5126, 'count': n, 'type': 'VEC3', 'min': lo, 'max': hi},
            {'bufferView': 1, 'componentType': 5126, 'count': n, 'type': 'VEC3'},
            {'bufferView': 2, 'componentType': 5126, 'count': n, 'type': 'VEC2'},
            {'bufferView': 3, 'componentType': 5125, 'count': len(indices), 'type': 'SCALAR'},
        ],
        'meshes': [{'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1, 'TEXCOORD_0': 2}, 'indices': 3, 'material': 0}]}],
        'materials': [{'name': 'palette', 'pbrMetallicRoughness': {'metallicFactor': 0.0, 'roughnessFactor': 1.0}}],
    }
    if tex:
        doc['images'] = [{'uri': tex}]
        doc['textures'] = [{'source': 0}]
        doc['materials'][0]['pbrMetallicRoughness']['baseColorTexture'] = {'index': 0}
    json.dump(doc, open(out, 'w'))
    print('fbx2gltf : %s : %d sommets, %d triangles, boîte %s..%s' % (out.split('/')[-1], n, len(indices) // 3,
          [round(a, 2) for a in lo], [round(a, 2) for a in hi]))


main()
