"""hosttest : la lecture ISO 9660 / Joliet / Rock Ridge / UDF d'isofs (src/svc/isofs/isor.c) essayée sous Linux contre
genisoimage, xorriso, mkudffs et pycdlib (29/11/2026).

  python3 -I src/svc/isofs/test/hosttest.py [--work DOSSIER] [--big] [--pycdlib PYTHON]

1. construit isohost (isor.c, AddressSanitizer et UBSan) ;
2. fabrique un arbre d'essai (noms longs et accentués, arborescence de 12 niveaux, un dossier de 2 000 fichiers, fichier
   vide, fichiers de plusieurs Mo, dates fixées) et des images : ISO 9660 seul (noms 8.3), + Joliet, + Rock Ridge
   (genisoimage : dossiers profonds déplacés dans rr_moved), xorriso (Rock Ridge + Joliet), genisoimage -udf (pont
   UDF 1.02 + ISO 9660), pycdlib (son UDF, si --pycdlib donne un Python qui l'a), mkudffs (UDF 1.02, 1.50, 2.01, vides ;
   2.50 sur BD-R : partition virtuelle, refusée), un lien symbolique (Rock Ridge, UDF : non montré), une image hybride
   (MBR devant l'ISO) ; --big : un fichier de 4,5 Go en ISO 9660 niveau 3 (plusieurs extents) et en UDF (allocations
   d'1 Go au plus), creux sur l'hôte ;
3. chaque arbre est recopié par isohost (dump) et comparé à l'original ; le service isofs lui-même (isofshost : ses
   opérations FS_*) relit deux images sur un périphérique simulé à secteurs de 512 puis de 2048 octets ; puis : mêmes noms, mêmes tailles, mêmes octets, mêmes
   dates (à la seconde) ; l'étiquette et l'arbre choisi par défaut (UDF > Rock Ridge > Joliet > ISO 9660).
Dépendances : gcc, genisoimage, xorriso, udftools (mkudffs). Sortie : une ligne par vérification, le bilan à la fin.
"""
import argparse
import filecmp
import hashlib
import os
import random
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(HERE))))
oks = fails = 0
T0 = 1700000000  # (dates des fichiers d'essai : novembre 2023)


def check(cond, what, detail=""):
    global oks, fails
    if cond:
        oks += 1
        print("ok    ", what)
    else:
        fails += 1
        print("ECHEC ", what, str(detail)[:2000])


def build(work):
    exe = os.path.join(work, "isohost")
    subprocess.check_call(["gcc", "-std=gnu11", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                           "-fno-sanitize-recover=undefined", os.path.join(HERE, "isohost.c"), "-o", exe])
    return exe


def build_service(work):
    """isofshost : isofs.c inclus, fsowner.c et isor.c à part, korin_kit.h copié avec ses appels système en fonction"""
    import re
    st = os.path.join(work, "stub")
    os.makedirs(st, exist_ok=True)
    src = open(os.path.join(ROOT, "src", "kits", "common", "korin_kit.h"), encoding="utf-8").read()
    i = src.index("#if defined(__aarch64__)")
    j = src.index("#endif", i) + len("#endif")
    src = src[:i] + "long korin_sys6(long n, long a, long b, long c, long d, long e, long f);" + src[j:]
    open(os.path.join(st, "korin_kit.h"), "w", encoding="utf-8").write(
        src.replace('#define KIT_HIDDEN __attribute__((visibility("hidden")))', "#define KIT_HIDDEN"))
    with open(os.path.join(st, "korin_sys_nr.h"), "w", encoding="utf-8") as f:
        f.write("#ifndef KORIN_SYS_NR_H\n#define KORIN_SYS_NR_H\n")
        for line in open(os.path.join(ROOT, "src", "inc", "syscalls.inc"), encoding="latin-1"):
            m = re.match(r"^(SYS_[A-Z0-9_]*)\s*=\s*(0x[0-9A-Fa-f]+)", line)
            if m:
                f.write("#define %s %s\n" % m.groups())
        f.write("#endif\n")
    isodir = os.path.join(ROOT, "src", "svc", "isofs")
    flags = ["-std=gnu11", "-g", "-O1", "-w", "-I" + st, "-I" + os.path.join(ROOT, "src", "lib", "korinrt"),
             "-I" + os.path.join(ROOT, "src", "svc", "common"), "-I" + isodir,
             "-DBUF_VA_BASE=({ extern unsigned long fathost_bufs; fathost_bufs; })",
             "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-fno-sanitize=alignment"]
    objs = []
    for s in (os.path.join(isodir, "isor.c"), os.path.join(ROOT, "src", "svc", "common", "fsowner.c")):
        o = os.path.join(work, os.path.basename(s) + ".svc.o")
        subprocess.check_call(["gcc"] + flags + ["-c", s, "-o", o])
        objs.append(o)
    exe = os.path.join(work, "isofshost")
    subprocess.check_call(["gcc"] + flags + [os.path.join(HERE, "isofshost.c")] + objs + ["-o", exe])
    return exe


def write(path, data, t):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)
    os.utime(path, (t, t))


def tree_full(top):
    """noms longs (60 caractères au plus : Joliet en garde 64), accents, 12 niveaux, 2 000 fichiers"""
    rnd = random.Random(7)
    write(os.path.join(top, "Lisez-moi.txt"), "Disque optique d'essai de Korin OS.\n".encode(), T0)
    write(os.path.join(top, "vide.dat"), b"", T0 + 10)
    write(os.path.join(top, "Été à la plage — photos.txt"), "accents é è à ç ô ü ñ €\n".encode(), T0 + 20)
    write(os.path.join(top, "Documents anciens", "Un nom de fichier assez long pour Joliet.txt"), b"x" * 5000, T0 + 30)
    write(os.path.join(top, "gros", "trois mégaoctets.bin"), bytes(rnd.getrandbits(8) for _ in range(3 * 1024 * 1024 + 17)), T0 + 40)
    write(os.path.join(top, "gros", "un bloc.bin"), bytes(rnd.getrandbits(8) for _ in range(2048)), T0 + 41)
    deep = top
    for i in range(12):
        deep = os.path.join(deep, "niveau %02d" % i)
    write(os.path.join(deep, "tout au fond.txt"), b"profond\n", T0 + 50)
    for i in range(2000):
        write(os.path.join(top, "beaucoup", "fichier numéro %04d.txt" % i), ("%d\n" % i).encode(), T0 + 100 + i)
    for d, _, _ in os.walk(top):
        os.utime(d, (T0 + 5, T0 + 5))


def tree_83(top):
    """des noms 8.3 en minuscules (ISO 9660 sans extension les rend tels quels), 3 niveaux"""
    rnd = random.Random(8)
    write(os.path.join(top, "readme.txt"), b"ISO 9660 seul\n", T0)
    write(os.path.join(top, "docs", "notes.txt"), b"notes\n" * 100, T0 + 1)
    write(os.path.join(top, "docs", "sub", "data_01.bin"), bytes(rnd.getrandbits(8) for _ in range(100000)), T0 + 2)
    write(os.path.join(top, "empty.dat"), b"", T0 + 3)
    for d, _, _ in os.walk(top):
        os.utime(d, (T0 + 5, T0 + 5))


def run(args, **kw):
    subprocess.check_call(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **kw)


def compare(exe, img, src, out, tag, prefer=None, dates=True, extra=()):
    if os.path.isdir(out):
        shutil.rmtree(out)
    os.makedirs(out)
    args = [exe, img] + (["-p", prefer] if prefer else []) + list(extra) + ["dump", out]
    p = subprocess.run(args, capture_output=True)
    check(p.returncode == 0, tag + " : dump", p.stderr.decode(errors="replace"))
    lst = p.stdout.decode("utf-8", "replace").splitlines()
    diffs = []
    nfiles = 0
    for d, dirs, files in os.walk(src):
        rel = os.path.relpath(d, src)
        o = os.path.join(out, rel)
        if not os.path.isdir(o):
            diffs.append("dossier absent : " + rel)
            continue
        got = set(os.listdir(o))
        want = set(dirs) | set(files)
        if got != want:
            diffs.append("%s : en trop %s, absents %s" % (rel, sorted(got - want)[:5], sorted(want - got)[:5]))
        for f in files:
            nfiles += 1
            a, b = os.path.join(d, f), os.path.join(o, f)
            if not os.path.isfile(b) or not filecmp.cmp(a, b, shallow=False):
                diffs.append("contenu : " + os.path.join(rel, f))
            elif dates and int(os.stat(a).st_mtime) != int(os.stat(b).st_mtime):
                diffs.append("date : %s %d != %d" % (os.path.join(rel, f), os.stat(a).st_mtime, os.stat(b).st_mtime))
    check(not diffs, tag + " : %d fichiers, noms, octets%s identiques (%d entrées listées)"
          % (nfiles, ", dates" if dates else "", len(lst)), "\n".join(diffs[:20]))


def to_metadata(src, dst):
    """une image UDF 1.02 de genisoimage -> la même avec une partition de métadonnées (UDF 2.50) : une carte de type 2
    « *UDF Metadata Partition » ajoutée au volume logique, un fichier de métadonnées (File Entry, type 250) qui couvre
    toute la partition physique (un bloc de métadonnées = le même bloc physique), et toutes les références d'ICB (FSD,
    racine, File Identifier Descriptors) vers la carte 1. Les CRC des descripteurs ne sont pas refaits (isor ne les
    vérifie pas). Exerce la lecture par la partition de métadonnées, pas la conformité d'un autre fabricant."""
    import struct
    shutil.copy(src, dst)
    with open(dst, "r+b") as f:
        d = bytearray(f.read())
        B = 2048
        u16 = lambda o: struct.unpack_from("<H", d, o)[0]
        u32 = lambda o: struct.unpack_from("<I", d, o)[0]
        avdp = 256 * B
        vds, vlen = u32(avdp + 20), u32(avdp + 16) // B
        pstart = plen = lvd = None
        for i in range(vlen):
            o = (vds + i) * B
            t = u16(o)
            if t == 5:
                pstart, plen = u32(o + 188), u32(o + 192)
            if t == 6:
                lvd = o
        meta_lb = plen  # (le fichier de métadonnées : juste après la partition, dans un bloc ajouté)
        m = lvd + 440 + 6  # (la carte de type 1 fait 6 octets ; la carte 2 la suit)
        d[m:m + 64] = bytes(64)
        d[m] = 2
        d[m + 1] = 64
        d[m + 5:m + 28] = b"*UDF Metadata Partition"
        struct.pack_into("<H", d, m + 4 + 24, 0x0250)
        struct.pack_into("<HHIIIIH", d, m + 36, 1, u16(lvd + 440 + 4), meta_lb, meta_lb, 0xFFFFFFFF, 32, 1)
        struct.pack_into("<II", d, lvd + 264, 6 + 64, 2)
        struct.pack_into("<H", d, lvd + 216 + 24, 0x0250)
        fsd = (pstart + u32(lvd + 248 + 4)) * B
        struct.pack_into("<H", d, lvd + 248 + 8, 1)
        struct.pack_into("<H", d, fsd + 400 + 8, 1)
        # les FID de tous les dossiers : leur ICB dans la partition 1 ; les File Entry sont à la même place
        for o in range(pstart * B, (pstart + plen) * B, B):
            if u16(o) in (261, 266) and d[o + 16 + 11] == 4:  # un dossier : ses données (allocations courtes)
                hdr, ead, lad = (176, u32(o + 168), u32(o + 172)) if u16(o) == 261 else (216, u32(o + 208), u32(o + 212))
                for a in range(o + hdr + ead, o + hdr + ead + lad, 8):
                    ln, lb = u32(a) & 0x3FFFFFFF, u32(a + 4)
                    p = (pstart + lb) * B
                    q = 0
                    while q + 38 <= ln and u16(p + q) == 257:
                        struct.pack_into("<H", d, p + q + 28, 1)
                        q += (38 + u16(p + q + 36) + d[p + q + 19] + 3) & ~3
        fe = bytearray(B)  # le fichier des métadonnées : une File Entry (261), type 250, une allocation courte
        struct.pack_into("<HH", fe, 0, 261, 2)
        struct.pack_into("<I", fe, 12, meta_lb)
        fe[16 + 11] = 250
        struct.pack_into("<H", fe, 16 + 18, 0)
        struct.pack_into("<Q", fe, 56, plen * B)
        struct.pack_into("<II", fe, 168, 0, 8)
        struct.pack_into("<II", fe, 176, plen * B, 0)
        end = (pstart + meta_lb) * B
        if len(d) < end + B:
            d += bytes(end + B - len(d))
        d[end:end + B] = fe
        f.seek(0)
        f.write(d)


def info(exe, img, extra=()):
    p = subprocess.run([exe, img] + list(extra) + ["info"], capture_output=True)
    return p.returncode, p.stdout.decode("utf-8", "replace").strip()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--work", default="")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--big", action="store_true")
    ap.add_argument("--pycdlib", default="", help="un Python qui a pycdlib (UDF 2.60)")
    a = ap.parse_args()
    work = a.work or tempfile.mkdtemp(prefix="isohost.")
    os.makedirs(work, exist_ok=True)
    exe = build(work)
    full, t83 = os.path.join(work, "src_full"), os.path.join(work, "src_83")
    for d in (full, t83):
        if os.path.isdir(d):
            shutil.rmtree(d)
    tree_full(full)
    tree_83(t83)
    out = os.path.join(work, "out")
    img = lambda n: os.path.join(work, n)

    # 1. ISO 9660 seul (niveau 1, noms 8.3) : les noms en minuscules, sans « ;1 »
    run(["genisoimage", "-quiet", "-V", "ISO_SEUL", "-o", img("iso.iso"), t83])
    rc, s = info(exe, img("iso.iso"))
    check(rc == 0 and s.startswith("arbre iso ") and '"ISO_SEUL"' in s, "ISO 9660 seul : " + s)
    compare(exe, img("iso.iso"), t83, out, "ISO 9660 seul")

    # 2. + Joliet (noms longs UTF-16) ; -D : pas de déplacement des dossiers profonds
    run(["genisoimage", "-quiet", "-J", "-joliet-long", "-D", "-V", "JOLIET", "-o", img("joliet.iso"), full])
    rc, s = info(exe, img("joliet.iso"))
    check(rc == 0 and s.startswith("arbre joliet ") and "joliet 1" in s, "Joliet : " + s)
    compare(exe, img("joliet.iso"), full, out, "Joliet (genisoimage)")

    # 3. + Rock Ridge (genisoimage -R : les dossiers au-delà de 8 niveaux déplacés dans rr_moved, CL / RE)
    run(["genisoimage", "-quiet", "-R", "-J", "-joliet-long", "-V", "ROCKRIDGE", "-o", img("rr.iso"), full])
    rc, s = info(exe, img("rr.iso"))
    check(rc == 0 and s.startswith("arbre rr ") and "rr 1" in s and "joliet 1" in s, "Rock Ridge + Joliet : " + s)
    compare(exe, img("rr.iso"), full, out, "Rock Ridge (genisoimage, rr_moved)")
    compare(exe, img("rr.iso"), full, out, "Joliet du même disque (-p joliet)", prefer="joliet", dates=True)

    # 4. xorriso : Rock Ridge et Joliet, sans déplacement, noms de 200 caractères (Rock Ridge seul les garde)
    longd = os.path.join(work, "src_long")
    if os.path.isdir(longd):
        shutil.rmtree(longd)
    shutil.copytree(full, longd)
    write(os.path.join(longd, "N" * 200 + ".txt"), b"nom de 204 caracteres\n", T0 + 60)
    os.symlink("Lisez-moi.txt", os.path.join(longd, "lien vers lisez-moi"))
    os.utime(longd, (T0 + 5, T0 + 5))
    run(["xorriso", "-as", "mkisofs", "-quiet", "-R", "-J", "-joliet-long", "-V", "XORRISO", "-o", img("xorriso.iso"), longd])
    rc, s = info(exe, img("xorriso.iso"))
    check(rc == 0 and s.startswith("arbre rr ") and '"XORRISO"' in s, "xorriso : " + s)
    os.unlink(os.path.join(longd, "lien vers lisez-moi"))  # (un lien n'est pas montré : Korin n'en a pas)
    os.utime(longd, (T0 + 5, T0 + 5))
    compare(exe, img("xorriso.iso"), longd, out, "Rock Ridge (xorriso, nom de 204 caractères, lien sauté)")

    # 5. UDF 1.02 (genisoimage -udf : un pont UDF + ISO 9660 + Joliet + Rock Ridge) : UDF choisi
    run(["genisoimage", "-quiet", "-udf", "-R", "-J", "-joliet-long", "-D", "-V", "PONTUDF", "-o", img("udf102.iso"), full])
    rc, s = info(exe, img("udf102.iso"))
    check(rc == 0 and s.startswith("arbre udf ") and "rev 102" in s and '"PONTUDF"' in s, "UDF 1.02 (pont) : " + s)
    compare(exe, img("udf102.iso"), full, out, "UDF 1.02 (genisoimage -udf)")
    compare(exe, img("udf102.iso"), full, out, "la partie Rock Ridge du même pont (-p rr)", prefer="rr")

    # 5 bis. le même pont avec une partition de métadonnées (UDF 2.50), fabriquée ici (to_metadata)
    to_metadata(img("udf102.iso"), img("udfmeta.iso"))
    rc, s = info(exe, img("udfmeta.iso"))
    check(rc == 0 and s.startswith("arbre udf ") and "rev 250" in s, "UDF 2.50, partition de métadonnées (faite ici) : " + s)
    compare(exe, img("udfmeta.iso"), full, out, "UDF par la partition de métadonnées")

    # 6. UDF 2.60 par pycdlib (si là)
    if a.pycdlib:
        prog = r'''
import os, sys, pycdlib
src, dst = sys.argv[1], sys.argv[2]
iso = pycdlib.PyCdlib()
iso.new(interchange_level=3, joliet=3, udf="2.60", vol_ident="PYCDLIB")
n = 0
for d, dirs, files in sorted(os.walk(src)):
    rel = os.path.relpath(d, src)
    for x in sorted(dirs):
        p = "/" + (x if rel == "." else rel + "/" + x)
        n += 1
        iso.add_directory(iso_path="/D%07d" % n, udf_path=p)
    for x in sorted(files):
        p = "/" + (x if rel == "." else rel + "/" + x)
        n += 1
        iso.add_file(os.path.join(d, x), iso_path="/F%07d.;1" % n, udf_path=p)
iso.write(dst)
'''
        small = os.path.join(work, "src_udf")
        if os.path.isdir(small):
            shutil.rmtree(small)
        shutil.copytree(full, small, ignore=lambda d, n: ["beaucoup"] if d == full else [])
        r = subprocess.run([a.pycdlib, "-c", prog, small, img("udf260.iso")], capture_output=True)
        check(r.returncode == 0, "pycdlib : image UDF 2.60 faite", r.stderr.decode(errors="replace")[-800:])
        if r.returncode == 0:
            rc, s = info(exe, img("udf260.iso"))
            # (pycdlib 1.14 « udf='2.60' » écrit en fait NSR02 et un domaine 1.02 : un autre fabricant d'UDF, pas un 2.60)
            check(rc == 0 and s.startswith("arbre udf "), "UDF de pycdlib : " + s)
            compare(exe, img("udf260.iso"), small, out, "UDF de pycdlib", dates=False)

    # 7. mkudffs : volumes vides de chaque révision (2.50 et 2.60 : partition de métadonnées), étiquette, racine vide
    for rev in ("1.02", "1.50", "2.01"):
        f = img("mkudffs-%s.img" % rev)
        if os.path.exists(f):
            os.remove(f)
        with open(f, "wb") as h:
            h.truncate(64 * 1024 * 1024)
        run(["mkudffs", "--media-type=hd", "--udfrev=" + rev, "--blocksize=2048", "--label=UDF" + rev.replace(".", ""), f])
        rc, s = info(exe, f)
        check(rc == 0 and s.startswith("arbre udf ") and ('"UDF%s"' % rev.replace(".", "")) in s
              and ("rev %x" % int(rev.replace(".", ""), 16)) in s, "mkudffs %s : %s" % (rev, s))
        empty = os.path.join(work, "vide")
        os.makedirs(empty, exist_ok=True)
        compare(exe, f, empty, out, "mkudffs %s : racine vide" % rev, dates=False)
    # (2.50 et 2.60 : mkudffs ne les fait que pour les disques à écriture unique, avec une partition virtuelle (VAT),
    # qu'isor ne lit pas : refusé proprement)
    f = img("mkudffs-bdr.img")
    with open(f, "wb") as h:
        h.truncate(64 * 1024 * 1024)
    run(["mkudffs", "--media-type=bdr", "--udfrev=2.50", "--label=VAT", f])
    rc, s = info(exe, f)
    check(rc == 3, "mkudffs 2.50 BD-R (partition virtuelle, VAT) : refusé")
    f = img("mkudffs-512.img")  # (blocs de 512 octets : l'ancre au bloc 256 de 512)
    with open(f, "wb") as h:
        h.truncate(32 * 1024 * 1024)
    run(["mkudffs", "--media-type=hd", "--udfrev=2.01", "--blocksize=512", "--label=BLOC512", f])
    rc, s = info(exe, f)
    check(rc == 0 and "lbs 512" in s and '"BLOC512"' in s, "mkudffs blocs de 512 : " + s)

    # 8. une image hybride : 32 Ko devant (le système de l'ISO commence à 0 ; un MBR dans les 512 premiers octets)
    hyb = img("hybride.iso")
    shutil.copy(img("rr.iso"), hyb)
    with open(hyb, "r+b") as h:
        mbr = bytearray(512)
        mbr[446:462] = bytes([0x80, 0, 2, 0, 0x17, 0xFE, 0xFF, 0xFF]) + (0).to_bytes(4, "little") + (os.path.getsize(hyb) // 512).to_bytes(4, "little")
        mbr[510:512] = b"\x55\xaa"
        h.write(mbr)
    rc, s = info(exe, hyb)
    check(rc == 0 and s.startswith("arbre rr "), "hybride (MBR devant l'ISO) : " + s)

    # 8 bis. le SERVICE isofs (isofs.c : ses opérations, sa traduction des secteurs) sur un périphérique simulé à
    # secteurs de 512 octets (imgblk) et de 2048 (un futur lecteur de CD), comme src/svc/fatfs/test/fathost.c
    svc = build_service(work)
    for ss in ("512", "2048"):
        for name in ("rr.iso", "udf102.iso"):
            o = os.path.join(work, "svc_out")
            if os.path.isdir(o):
                shutil.rmtree(o)
            os.makedirs(o)
            p = subprocess.run([svc, img(name), ss, "dump", o], capture_output=True)
            diffs = []
            for d, dirs, files in os.walk(full):
                rel = os.path.relpath(d, full)
                for f in files:
                    b = os.path.join(o, rel, f)
                    if not os.path.isfile(b) or not filecmp.cmp(os.path.join(d, f), b, shallow=False):
                        diffs.append(os.path.join(rel, f))
            check(p.returncode == 0 and not diffs, "service isofs, secteurs de %s : %s relu en entier" % (ss, name),
                  p.stderr.decode(errors="replace") + " ".join(diffs[:10]))
        p = subprocess.run([svc, img("udf102.iso"), ss, "ro"], capture_output=True)
        check(p.returncode == 0, "service isofs, secteurs de %s : écritures refusées (E_ROFS) ; %s" % (ss, p.stdout.decode().strip()))

    # 9. ce qui n'en est pas un : refusé
    z = img("zeros.bin")
    with open(z, "wb") as h:
        h.truncate(4 * 1024 * 1024)
    rc, s = info(exe, z)
    check(rc == 3, "zéros : refusé")

    # 10. --big : 4,5 Go en ISO 9660 niveau 3 (plusieurs extents de moins de 4 Go)
    if a.big:
        bigd = os.path.join(work, "src_big")
        if os.path.isdir(bigd):
            shutil.rmtree(bigd)
        os.makedirs(bigd)
        bf = os.path.join(bigd, "plus de 4 Go.bin")
        with open(bf, "wb") as h:  # (des marques tous les 64 Mo, le reste creux)
            size = 4 * 1024 ** 3 + 512 * 1024 ** 2 + 12345
            h.truncate(size)
            for k in range(0, size, 64 * 1024 ** 2):
                h.seek(k)
                h.write(hashlib.sha256(str(k).encode()).digest() * 32)
        write(os.path.join(bigd, "petit.txt"), b"a cote du gros\n", T0)
        run(["xorriso", "-as", "mkisofs", "-quiet", "-iso-level", "3", "-R", "-J", "-V", "GROS", "-o", img("big.iso"), bigd])
        p = subprocess.run([exe, img("big.iso"), "stat", "/plus de 4 Go.bin"], capture_output=True)
        st = p.stdout.decode().split()
        check(p.returncode == 0 and int(st[1]) == size and int(st[4]) >= 2, "4,5 Go : taille %s, %s extents" % (st[1:2], st[4:5]))
        want = hashlib.sha256()
        with open(bf, "rb") as h:
            for blk in iter(lambda: h.read(1 << 24), b""):
                want.update(blk)
        got = hashlib.sha256()
        p = subprocess.Popen([exe, img("big.iso"), "cat", "/plus de 4 Go.bin"], stdout=subprocess.PIPE)
        for blk in iter(lambda: p.stdout.read(1 << 24), b""):
            got.update(blk)
        p.wait()
        check(got.hexdigest() == want.hexdigest(), "4,5 Go : relu octet pour octet (SHA-256 %s)" % got.hexdigest()[:16])
        os.remove(img("big.iso"))
        # le même en UDF (genisoimage -udf : des allocations d'1 Go au plus, comme install.wim d'une ISO de Windows)
        run(["genisoimage", "-quiet", "-udf", "-allow-limited-size", "-iso-level", "3", "-V", "GROSUDF", "-o",
             img("bigudf.iso"), bigd])
        rc, s = info(exe, img("bigudf.iso"))
        p = subprocess.run([exe, img("bigudf.iso"), "stat", "/plus de 4 Go.bin"], capture_output=True)
        st = p.stdout.decode().split()
        check(s.startswith("arbre udf ") and p.returncode == 0 and int(st[1]) == size,
              "UDF 4,5 Go : %s ; taille %s, %s extents" % (s, st[1:2], st[4:5]))
        got = hashlib.sha256()
        p = subprocess.Popen([exe, img("bigudf.iso"), "cat", "/plus de 4 Go.bin"], stdout=subprocess.PIPE)
        for blk in iter(lambda: p.stdout.read(1 << 24), b""):
            got.update(blk)
        p.wait()
        check(got.hexdigest() == want.hexdigest(), "UDF 4,5 Go : relu octet pour octet (SHA-256 %s)" % got.hexdigest()[:16])
        os.remove(img("bigudf.iso"))
        shutil.rmtree(bigd)

    print("bilan : %d ok, %d échecs" % (oks, fails))
    if not a.keep and not a.work:
        shutil.rmtree(work)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
