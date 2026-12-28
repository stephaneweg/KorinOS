#!/usr/bin/env python3
# gen_consts.py -- fait d'un JSON de constantes (gd_consts.py) un en-tête et un source C++ :
# les scalaires deviennent des variables typées (inline, modifiables comme les « static var » de GDScript), les
# tableaux et dictionnaires des Var, remplis au démarrage depuis le JSON embarqué dans l'exécutable.
#   python3 -I gen_consts.py consts.json Espace sortie_sans_extension
import json, sys

src, ns, out = sys.argv[1], sys.argv[2], sys.argv[3]
data = json.load(open(src, encoding='utf-8'))
base = out.split('/')[-1]
h = ['// %s.h -- généré par tools/gen_consts.py depuis %s : ne pas modifier à la main.' % (base, src.split('/')[-1]),
     '#pragma once', '#include <string>', '#include "core/var.h"', '', 'namespace %s {' % ns]
c = ['// %s.cpp -- généré par tools/gen_consts.py : ne pas modifier à la main.' % base, '#include "%s.h"' % out.split('src/')[-1], '',
     'namespace %s {' % ns]
compound = []
for k, v in data.items():
    if isinstance(v, bool):
        h.append('inline bool %s = %s;' % (k, 'true' if v else 'false'))
    elif isinstance(v, int):
        h.append('inline long %s = %d;' % (k, v))
    elif isinstance(v, float):
        h.append('inline double %s = %r;' % (k, v))
    elif isinstance(v, str):
        h.append('inline std::string %s = %s;' % (k, json.dumps(v, ensure_ascii=False)))
    else:
        h.append('extern Var %s;' % k)
        c.append('Var %s;' % k)
        compound.append(k)
h += ['void load_consts ();', '}', '']
blob = json.dumps({k: data[k] for k in compound}, ensure_ascii=False, separators=(',', ':'))
# découpé en morceaux (une chaîne littérale trop longue gêne certains compilateurs)
parts = [blob[i:i + 4000] for i in range(0, len(blob), 4000)]
c.append('')
c.append('static const char *const s_parts[] = {')
for p in parts:
    c.append('\tR"__json__(%s)__json__",' % p)
c.append('};')
c.append('')
c.append('void load_consts ()')
c.append('{')
c.append('\tstd::string s;')
c.append('\tfor (const char *p : s_parts) s += p;')
c.append('\tVar d = json_parse (s);')
for k in compound:
    c.append('\t%s = d.at ("%s");' % (k, k))
c.append('}')
c.append('}')
open(out + '.h', 'w', encoding='utf-8').write('\n'.join(h))
open(out + '.cpp', 'w', encoding='utf-8').write('\n'.join(c) + '\n')
print('gen_consts : %s -> %s.h/.cpp (%d scalaires, %d Var)' % (src, out, len(data) - len(compound), len(compound)))
