#!/usr/bin/env python3
# gd_consts.py -- extrait les constantes (const X := ... et static var X := ...) d'un script GDScript et les écrit
# en JSON : les données du jeu Godot (Defs, Models.LOOKS...) deviennent des fichiers lus par le port natif, sans
# recopie à la main. Color(r, g, b[, a]) -> [r, g, b, a] ; Vector2/3(i) -> [x, y(, z)] ; ce qui ne s'évalue pas
# (appel de fonction, expression d'un autre script) est signalé et omis.
#   python3 -I gd_consts.py fichier.gd sortie.json [Préfixe=fichier.json ...]
import json, math, re, sys

def color(*a):
    if len(a) == 1 and isinstance(a[0], str):
        h = a[0].lstrip('#')
        v = [int(h[i:i + 2], 16) / 255.0 for i in range(0, len(h), 2)]
        return v + [1.0] * (4 - len(v))
    if len(a) == 2 and isinstance(a[0], list):
        return a[0][:3] + [float(a[1])]
    a = [float(x) for x in a]
    return a + [1.0] * (4 - len(a))

class Ns(dict):
    def __missing__(self, k):
        raise NameError(k)

def evaluate(expr, ns):
    e = expr
    e = re.sub(r'\btrue\b', 'True', e)
    e = re.sub(r'\bfalse\b', 'False', e)
    e = re.sub(r'\bnull\b', 'None', e)
    # « 1. » -> « 1.0 », hors des chaînes
    parts = re.split(r'("(?:[^"\\]|\\.)*")', e)
    e = ''.join(pt if pt.startswith('"') else re.sub(r'(\d)\.(?=[^\d\w]|$)', r'\1.0', pt) for pt in parts)
    return eval(e, {'__builtins__': {}}, ns)

def main():
    src, out = sys.argv[1], sys.argv[2]
    ns = Ns(Color=color, Vector2i=lambda *a: list(a), Vector2=lambda *a: [float(x) for x in a],
            Vector3=lambda *a: [float(x) for x in a], Vector3i=lambda *a: list(a), INF=1e300, PI=math.pi, TAU=2 * math.pi,
            deg_to_rad=math.radians, str=str, int=int, float=float, pow=pow, sqrt=math.sqrt)
    for extra in sys.argv[3:]:
        name, path = extra.split('=', 1)
        data = json.load(open(path, encoding='utf-8'))
        class P: pass
        p = P()
        for k, v in data.items():
            setattr(p, k, v)
        ns[name] = p
    lines = open(src, encoding='utf-8').read().split('\n')
    res = {}
    i = 0
    while i < len(lines):
        m = re.match(r'^(?:const|static var)\s+([A-Z_][A-Z0-9_]*)\s*(?::\s*[\w\[\]]+\s*)?:?=\s*(.*)$', lines[i])
        if not m:
            i += 1
            continue
        name, expr = m.group(1), m.group(2)
        # les lignes suivantes tant que les parenthèses ne sont pas fermées
        def depth(s):
            d, q, k = 0, None, 0
            while k < len(s):
                c = s[k]
                if q:
                    if c == '\\': k += 1
                    elif c == q: q = None
                elif c in '"\'': q = c
                elif c == '#': break
                elif c in '([{': d += 1
                elif c in ')]}': d -= 1
                k += 1
            return d
        def strip_comment(s):
            q, k = None, 0
            while k < len(s):
                c = s[k]
                if q:
                    if c == '\\': k += 1
                    elif c == q: q = None
                elif c in '"\'': q = c
                elif c == '#': return s[:k]
                k += 1
            return s
        body = [strip_comment(expr)]
        d = depth(expr)
        while d > 0 and i + 1 < len(lines):
            i += 1
            body.append(strip_comment(lines[i]))
            d += depth(lines[i])
        i += 1
        text = '\n'.join(body).strip()
        try:
            v = evaluate(text, ns)
            ns[name] = v
            res[name] = v
        except Exception as ex:
            print('gd_consts : %s omis (%s)' % (name, ex), file=sys.stderr)
    json.dump(res, open(out, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
    print('gd_consts : %s -> %s (%d constantes)' % (src, out, len(res)))

main()
