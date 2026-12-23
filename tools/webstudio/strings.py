#!/usr/bin/env python3
# strings.py -- les textes de WebStudio qui manquent a data/lang-en.txt, et ceux qui n'y servent plus.
# python3 -I tools/webstudio/strings.py   (code de retour 1 s'il en manque)
# Toute chaine des ecrans qui a l'air d'une phrase est un texte ; ce qui n'en est pas un (cles, chemins) est dans NOT.
import re, os, sys, glob
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
A = R + "/src/apps/webstudio/"
STR = r'"((?:[^"\\]|\\.)*)"'
def un(x): return x.encode("utf-8").decode("latin1").encode("latin1").decode("unicode_escape").encode("latin1").decode("utf-8") if "\\" in x else x
def lits(t): return [un(x) for x in re.findall(STR, t)]
def args(src, name):
    for m in re.finditer(r'\b' + name + r'\s*\(', src):
        i, d, q = m.end(), 1, False
        while d and i < len(src):
            c = src[i]
            if c == '\\' and q: i += 1
            elif c == '"': q = not q
            elif not q: d += (c == '(') - (c == ')')
            i += 1
        yield src[m.end():i - 1]
want = set()
UI = "main draw home editor docs pane panel server siteview remote source dataview reportview".split()
for f in UI:
    s = open(A + f + ".cpp", encoding="utf-8").read()
    s = re.sub(r'(?m)(^|\s)//.*$', '', s)
    m = re.search(r'MENUS\[\] =(.*?);\n', s, re.S)
    if m:
        for l in "".join(lits(m.group(1))).split("\n"):
            if l[:1] == "M": want.add(l[1:])
            elif l[:1] == "I": want.add(l.split("\t")[1])
        s = s.replace(m.group(0), "")
    s = re.sub(r'#include.*', '', s)
    s = re.sub(r'"((?:[^"\\]|\\.)*)"\s*\n\s*"', r'"\1', s)
    for n in "TR tell sure ask form popup button right add row head item tab group menu large small icon qat file_command open_page data_menu".split():
        for a in args(s, n): want |= set(lits(a))
    for a in re.findall(r'(?:label|hint) = ([^;]*);', s): want |= set(lits(a))
    for a in re.findall(r'\[\]\s*=\s*\{(.*?)\};', s, re.S): want |= set(lits(a))
    for a in re.findall(r'const char \*t = (.*?);', s, re.S): want |= set(lits(a))
for l in re.findall(r'^\t\{ "\w+", CAT_.*$', open(A + "check.cpp", encoding="utf-8").read(), re.M): want |= set(lits(l)[1:])
want |= set(lits(re.search(r'cat_name.*?\}', open(A + "check.cpp", encoding="utf-8").read(), re.S).group(0)))
w = open(A + "words.h", encoding="utf-8").read()
want |= {x for x in lits("\n".join(re.findall(r'\{ "[^"]*", (?:"[^"]*", )?("[^"]*") \}', w))) if re.search(r"[A-ZÀ-Þ]", x[:1])}
for l in re.findall(r'(?:m\.add|words|attrs|snip) \(.*', open(A + "complete.cpp", encoding="utf-8").read()): want |= {x for x in lits(l) if re.match(r"[A-ZÀ-Þ][a-zà-ÿ' ]", x)}
for l in re.findall(r'\bbase \(.*', open(A + "starter.cpp", encoding="utf-8").read()): want |= set(lits(l)[1:])
T = os.path.dirname(glob.glob(R + "/**/chalkboard/template.ini", recursive=True)[0]) + "/.."
for f in glob.glob(T + "/*/template.ini"):
    for l in open(f, encoding="utf-8"):
        k, _, v = l.partition("=")
        if k.strip() in ("name", "description"): want.add(v.strip())
        elif k.strip() == "palette": want.add(v.split("|")[1].strip())
want = {w.lstrip("!") for w in want}
NOT = set("""WebStudio Aa HTML CSS JavaScript JSON Markdown SQL INI PHP C TEXT INTEGER REAL BLOB NULL index.html index.php index.htm public/index.html style.css script.js page.html""".split()) | {"ftp.exemple.fr", "CREATE TABLE ", "DROP VIEW ", "DROP TABLE ", "ALTER TABLE ", " RENAME TO ", " ADD COLUMN ", " DEFAULT ", " TEXT", "SELECT * FROM ", "TEXT|INTEGER|REAL|BLOB", "Li ", "HOME:/", "https://", "WebStudio 2.0\n\n"}
def text(w):
    if w in NOT or not re.search(r"[A-Za-zÀ-ÿ]{2}", w): return False
    if re.search(r"^(glyph-|/|HOME:|https?://|\.|\*\.|\+\+\+ |--- |rename |deleted |new file|index |diff |webstudio/|session|#)", w): return False
    if re.fullmatch(r"[a-z0-9_./*;=%:-]+", w): return w in {"automatique", "erreurs", "avertissements", "conseils"}
    return True
want = {w for w in want if text(w)}
have = {}
p = A + "data/lang-en.txt"
if os.path.exists(p):
    for l in open(p, encoding="utf-8"):
        if l.startswith("#") or " = " not in l: continue
        k, v = l.rstrip("\n").split(" = ", 1); have[k.replace("\\n", "\n")] = v
miss = sorted(want - set(have)); old = sorted(set(have) - want)
for m in miss: print(m.replace("\n", "\\n"))
if "--old" in sys.argv:
    for o in old: print("ne sert plus :", o)
for k, v in have.items():
    if re.findall(r"%[sd]", k) != re.findall(r"%[sd]", v): print("format :", k); miss.append(k)
sys.exit(bool(miss))
