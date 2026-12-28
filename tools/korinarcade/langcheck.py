#!/usr/bin/env python3
"""langcheck.py -- les textes de Korin Arcade sans traduction anglaise, et les formats (%d, %s) qui different.

    python3 -I tools/korinarcade/langcheck.py          (code de sortie 1 s'il en manque)
"""
import glob, os, re, sys
A = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../src/apps/korinarcade')
D = {}
for l in open(A + '/data/lang/en.txt', encoding='utf-8'):
    if l[:1] != '#' and ' = ' in l: k, v = l.rstrip('\n').split(' = ', 1); D[k] = v
LIT = r'"((?:[^"\\]|\\.)*)"'
un = lambda s: s.replace('\\"', '"')
T = set()
for f in glob.glob(A + '/*.cpp'):
    s = open(f, encoding='utf-8').read()
    if f.endswith('defs.cpp'): T |= {un(m) for m in re.findall(LIT, s) if re.search(r'[A-ZÀ-Ýa-zà-ÿ]{2}', m) and (re.search(r'[A-ZÀ-Ý ]', m)) and not re.search(r'\.(h|cpp)$', m)}
    for m in re.finditer(r'\btr \(', s):     # tout litteral entre les parentheses de tr ()
        i, n = m.end(), 1; b = i; q = False
        while n and i < len(s):
            c = s[i]
            if q: i += c == '\\'; q = c != '"'
            elif c == '"': q = True
            else: n += (c == '(') - (c == ')')
            i += 1
        T |= {un(x) for x in re.findall(LIT, s[b:i]) if len(x) > 1}
    T |= {un(x) for x in re.findall(r'(?:why = tr|no|toggle|buyRow) \([^"]*' + LIT, s)}
# (pareil dans les deux langues, ou pas un texte)
SAME = set('Air hockey|Aquarium|Blaster|Bugs|Burger|Cactus|Candy|Champion|Cosmo|Cosmo Blaster|Cup|DJ|DJ Pixel|Dance Fever|Disco Dragon|Donut|Drone|Duo|Flash|Frisbee|Grand Prix|Happy hour|Isa|Jungle|Machines|Marcel|Menu|Moto Fury|Nachos|Nina|Ninja|Ninjas|Pirate|Pirates|Pizza|Remix|Robert|Robo|Robots|Rock Star|Secrets|Skateboard|Snack|Studio|Surf|Tacos|Tempo|Terrazzo|Tickets|Titan|Turbo 86|Western|Yo-yo|Zombie|Zombies|Zoé|click|virgule'.split('|'))
s = open(A + '/defs.cpp', encoding='utf-8').read(); i = s.index('FIRST[] = {'); SAME |= set(re.findall(LIT, s[i:s.index('};', i)]))
miss = sorted(t for t in T if t not in D and t not in SAME and not re.match(r'i_[a-z]+$', t))
bad = [k for k, v in D.items() if sorted(re.findall(r'%[-+0-9.]*[a-z%]', k)) != sorted(re.findall(r'%[-+0-9.]*[a-z%]', v))]
for t in miss: print('manque :', t)
for t in bad: print('format :', t)
sys.exit(bool(miss or bad))
