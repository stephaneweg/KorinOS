#!/usr/bin/env python3
# strings.py -- les textes de Manuscrit qui manquent a data/lang-en.txt, et ceux qui n'y servent plus.
# python3 -I tools/manuscript/strings.py   (code de retour 1 s'il en manque)
import re, os, sys
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
A = R + "/src/apps/manuscript/"
STR = r'"((?:[^"\\]|\\.)*)"'
def lits(t): return [x.encode().decode("unicode_escape").encode("latin1").decode("utf-8") if "\\" in x else x for x in re.findall(STR, t)]
want = set()
def args(src, name):            # les chaines des appels name (...), parentheses equilibrees
    for m in re.finditer(r'\b' + name + r'\s*\(', src):
        i, d, q = m.end(), 1, False
        while d and i < len(src):
            c = src[i]
            if c == '\\' and q: i += 1
            elif c == '"': q = not q
            elif not q: d += (c == '(') - (c == ')')
            i += 1
        yield src[m.end():i - 1]
for f in ("main.cpp", "write.cpp", "side.cpp", "home.cpp", "cards.cpp", "repo.cpp", "read.cpp", "asking.cpp"):
    s = open(A + f, encoding="utf-8").read()
    s = re.sub(r'(?m)(^|\s)//.*$', '', s)
    for n in ("TR", "popup", "lab", "ask", "ask_title", "button", "work", "label", "add"):
        for a in args(s, n):
            for x in lits(a): want.add(x.lstrip("!") if n == "popup" else x)
    for a in re.findall(r'(?:USES|DN|KINDS|TIPS)\[[^\]]*\] = \{(.*?)\};', s, re.S): want |= set(lits(a))
    for a in re.findall(r'KINDS\[[^\]]*\] = \{(.*?)\};', s, re.S): want |= set(lits(a))
    for a in re.findall(r'struct \{ const char \*t; .*?\} [BR]\[\] = \{(.*?)\};', s, re.S): want |= set(lits(a))
    for a in re.findall(r'\} N\[\] = \{(.*?)\};', s, re.S): want |= set(lits(a)[1::2])
    for a in re.findall(r'S\[\]\[2\] = \{(.*?)\};', s, re.S): want |= set(lits(a))
    for m in re.findall(r'MENUS\[\] =(.*?);\n', s, re.S):
        for l in "".join(lits(m)).split("\n"):
            if l[:1] in "M" and l != "M*": want.add(l[1:])
            elif l[:1] == "I": want.add(l.split("\t")[1])
want |= set(x for f in ("novel.cpp", "import.cpp", "repo.cpp") for x in lits("\n".join(re.findall(r'(?:return|bad =) (?:"[^\n]*");', open(A + f, encoding="utf-8").read()))) if " " in x and x.endswith("."))
want |= {"Titre", "Partie", "Chapitre", "Scène", "Laissé", "Note", "Tome"}
c = open(R + "/src/lib/copilot/claude.cpp", encoding="utf-8").read()
for a in args(c, r"m_host\.tr"): want |= set(lits(a))
want.discard("/manuscript")
have = {}
p = A + "data/lang-en.txt"
if os.path.exists(p):
    for l in open(p, encoding="utf-8"):
        if l.startswith("#") or " = " not in l: continue
        k, v = l.rstrip("\n").split(" = ", 1); have[k.replace("\\n", "\n")] = v
want = {w for w in want if re.search(r"[A-Za-zÀ-ÿ]{2}", w) and w != "Manuscrit"}
miss = sorted(want - set(have)); old = sorted(set(have) - want)
for m in miss: print(m.replace("\n", "\\n"))
for o in old: print("ne sert plus :", o)
for k, v in have.items():
    if re.findall(r"%[sd]", k) != re.findall(r"%[sd]", v): print("format :", k); miss.append(k)
sys.exit(bool(miss))
