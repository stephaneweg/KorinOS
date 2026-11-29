"""mkz7 : les archives 7z (et un ZIP LZMA) d'essai d'artest (z7data.h), faites par l'outil 7z de l'hôte (7-Zip 23.01 ici).

    python3 -I src/kits/archivekit/test/mkz7.py     (depuis la racine du dépôt ; 7z dans le PATH)

Les fichiers viennent d'un générateur fixe (mêmes octets à chaque fois) et ont une date fixe ; z7data.h garde les
archives en tableaux et, pour chaque fichier, son nom, sa taille et sa somme FNV-1a, que artest compare à ce que
le kit relit. Une autre version de 7z peut donner d'autres octets d'archive, pas d'autres fichiers."""
import os
import random
import shutil
import subprocess
import sys
import tempfile

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "z7data.h")
STAMP = "202611281200.00"


def fnv(b):
    h = 2166136261
    for c in b:
        h = ((h ^ c) * 16777619) & 0xFFFFFFFF
    return h


def files():
    r = random.Random(7)
    words = ["archive", "bloc", "solide", "dictionnaire", "été", "naïve", "Ελληνικά", "日本語", "korin", "lzma"]
    text = " ".join(r.choice(words) for _ in range(500)).encode()
    code = bytearray()
    while len(code) < 2500:  # du faux code x86 : des CALL (E8) et des JMP (E9) relatifs, pour BCJ et BCJ2
        k = r.random()
        if k < 0.25:
            code += bytes([0xE8]) + r.randrange(-4000, 4000).to_bytes(4, "little", signed=True)
        elif k < 0.3:
            code += bytes([0xE9]) + r.randrange(-4000, 4000).to_bytes(4, "little", signed=True)
        else:
            code += bytes(r.choice([0x48, 0x89, 0xC3, 0x8B, 0x45, 0xF8, 0x90]) for _ in range(r.randrange(1, 6)))
    pcm = bytes((i * 7 + (i >> 3)) & 0xFF for i in range(1500))  # pour Delta
    return [("a.txt", text), ("sub/b.bin", bytes(code)), ("sub/pcm.raw", pcm), ("sub/vide.txt", b""),
            ("é — ü.txt", "Bonjour, ünïcødé 日本\n".encode())]


ARCHIVES = [
    ("lzma2_bcj", ["-m0=BCJ", "-m1=LZMA2", "-ms=on"]),
    ("lzma", ["-m0=LZMA", "-ms=off"]),
    ("ppmd", ["-m0=PPMd"]),
    ("bcj2", ["-m0=BCJ2", "-m1=LZMA", "-m2=LZMA", "-m3=LZMA", "-mb0:1", "-mb0s1:2", "-mb0s2:3"]),
    ("delta", ["-m0=Delta:4", "-m1=LZMA2"]),
    ("arm64", ["-m0=ARM64", "-m1=LZMA2"]),
    ("copy", ["-m0=Copy", "-mhc=off"]),
    ("zip_lzma", ["-tzip", "-mm=LZMA"]),  # (un ZIP, méthode 14 : lu par ar_7z.c lui aussi)
    ("zip_bzip2", ["-tzip", "-mm=BZip2"]),  # (ZIP 12, ar_more.c)
    ("zip_deflate64", ["-tzip", "-mm=Deflate64"]),  # (ZIP 9, ar_more.c)
    ("bzip2", ["-m0=BZip2"]),  # (7z 0x40202, avec BCJ sur b.bin)
]


def main():
    fl = files()
    tmp = tempfile.mkdtemp()
    try:
        src = os.path.join(tmp, "src")
        for n, d in fl:
            p = os.path.join(src, n)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, "wb").write(d)
        os.makedirs(os.path.join(src, "d"))
        for root, dirs, fs in os.walk(src):
            for x in dirs + fs:
                subprocess.run(["touch", "-h", "-t", STAMP, os.path.join(root, x)], check=True)
        out = ["/* z7data.h -- généré par mkz7.py (archives 7z d'essai d'artest) : ne pas modifier. */"]
        names = []
        for name, opts in ARCHIVES:
            arc = os.path.join(tmp, name + (".zip" if "-tzip" in opts else ".7z"))
            subprocess.run(["7z", "a", "-bd", "-y"] + ([] if "-tzip" in opts else ["-mtc=off", "-mta=off"]) + opts + [arc, "a.txt", "sub", "d",
                            "é — ü.txt"], cwd=src, check=True, stdout=subprocess.DEVNULL)
            d = open(arc, "rb").read()
            out.append("static const unsigned char z7_%s[%d] = {" % (name, len(d)))
            for i in range(0, len(d), 32):
                out.append(",".join("%d" % c for c in d[i:i + 32]) + ",")
            out.append("};")
            names.append(name)
        out.append("static const struct { const char *name; const unsigned char *d; long n; } z7_arcs[] = {")
        for n in names:
            out.append('\t{"%s", z7_%s, sizeof z7_%s},' % (n, n, n))
        out.append("};")
        out.append("static const struct { const char *name; long size; unsigned fnv; } z7_files[] = {")
        for n, d in fl:
            out.append('\t{"%s", %d, 0x%08Xu},' % (n.replace('"', '\\"'), len(d), fnv(d)))
        out.append("};")
        open(OUT, "w", encoding="utf-8").write("\n".join(out) + "\n")
        print(OUT, ", ".join(names))
    finally:
        shutil.rmtree(tmp)


if __name__ == "__main__":
    sys.exit(main())
