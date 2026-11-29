"""hosttest : fatfs (FAT12, FAT16, FAT32, exFAT) essayé sous Linux par fathost.c, contre les outils de l'hôte (29/11/2026).

  python3 -I src/svc/fatfs/test/hosttest.py [--work DOSSIER] [--keep] [--no-san]

1. construit fathost (fathost.c inclut fatfs.c ; fat32.c, exfat.c, dirindex.c, fsowner.c à part ; AddressSanitizer et
   UBSan sauf --no-san), avec une copie de src/kits/common/korin_kit.h dont les appels système sont une fonction
   (korin_sys6 de fathost.c) ;
2. fabrique les images de tools/imgmount/mkimages.py (mkfs.fat, mtools, tools/mkdisk.py) ;
3. pour chaque système de fichiers : relit ce que mtools y a posé (noms longs, accents, sous-dossiers, gros fichier),
   puis écrit (petits et gros fichiers, ajout, dossiers aux noms longs, renommage, déplacement, effacement), remplit la
   racine (taille fixe en FAT12/16) et le disque (E_NOSPC), et vérifie après chaque série : fsck.fat -n sans erreur,
   mtools relit les fichiers écrits octet pour octet, les clusters libres de FS_INFO valent ceux de fsck.
Dépendances : gcc, dosfstools (mkfs.fat, fsck.fat), mtools. Sortie : une ligne par vérification, le bilan à la fin.
"""
import argparse
import hashlib
import importlib.util
import json
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(HERE))))
ENV = dict(os.environ, MTOOLS_SKIP_CHECK="1", LC_ALL="C.UTF-8")
E_NOSPC = -28
oks = fails = 0


def check(cond, what, detail=""):
    global oks, fails
    if cond:
        oks += 1
        print("ok    ", what)
    else:
        fails += 1
        print("ECHEC ", what, detail)


def build(work, san):
    st = os.path.join(work, "stub")
    os.makedirs(st, exist_ok=True)
    src = open(os.path.join(ROOT, "src", "kits", "common", "korin_kit.h"), encoding="utf-8").read()
    i = src.index("#if defined(__aarch64__)")
    j = src.index("#endif", i) + len("#endif")
    with open(os.path.join(st, "korin_kit.h"), "w", encoding="utf-8") as f:
        src = src[:i] + "long korin_sys6(long n, long a, long b, long c, long d, long e, long f);" + src[j:]
        f.write(src.replace('#define KIT_HIDDEN __attribute__((visibility("hidden")))', "#define KIT_HIDDEN"))
    with open(os.path.join(st, "korin_sys_nr.h"), "w", encoding="utf-8") as f:
        f.write("#ifndef KORIN_SYS_NR_H\n#define KORIN_SYS_NR_H\n")
        for line in open(os.path.join(ROOT, "src", "inc", "syscalls.inc"), encoding="latin-1"):
            m = re.match(r"^(SYS_[A-Z0-9_]*)\s*=\s*(0x[0-9A-Fa-f]+)", line)
            if m:
                f.write("#define %s %s\n" % m.groups())
        f.write("#endif\n")
    fat = os.path.join(ROOT, "src", "svc", "fatfs")
    flags = ["-std=gnu11", "-g", "-O1", "-fno-strict-aliasing", "-fwrapv", "-w", "-pthread", "-I" + st,
             "-I" + os.path.join(ROOT, "src", "lib", "korinrt"), "-I" + os.path.join(ROOT, "src", "svc", "common"),
             "-I" + fat, "-DBUF_VA_BASE=({ extern unsigned long fathost_bufs; fathost_bufs; })"]
    if san:
        flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-fno-sanitize=alignment"]
    objs = []
    for s in ("fat32.c", "exfat.c", "dirindex.c", os.path.join("..", "common", "fsowner.c")):
        o = os.path.join(work, os.path.basename(s) + ".o")
        subprocess.check_call(["gcc"] + flags + ["-c", os.path.join(fat, s), "-o", o])
        objs.append(o)
    exe = os.path.join(work, "fathost")
    subprocess.check_call(["gcc"] + flags + [os.path.join(HERE, "fathost.c")] + objs + ["-o", exe])
    return exe


class Disk:
    def __init__(self, exe, img, first, count):
        self.exe, self.img, self.first, self.count = exe, img, first, count

    def fh(self, *cmd, ro=False):
        args = [self.exe, self.img]
        if self.first or self.count:
            args += ["-o", str(self.first), "-n", str(self.count)]
        if ro:
            args.append("-r")
        p = subprocess.run(args + list(cmd), capture_output=True, env=ENV)
        return p.returncode, p.stdout, p.stderr.decode("utf-8", "replace")

    def spec(self):
        return "%s@@%d" % (self.img, self.first * 512)

    def mread(self, path):
        p = subprocess.run(["mtype", "-i", self.spec(), "::" + path], capture_output=True, env=ENV)
        return p.stdout if p.returncode == 0 else None

    def mnames(self, d):
        p = subprocess.run(["mdir", "-a", "-i", self.spec(), "::" + d], capture_output=True, env=ENV)
        return p.stdout.decode("utf-8", "replace")

    def fsck(self):
        if self.first or self.count:  # (fsck.fat ne prend pas de décalage : la partition extraite)
            part = self.img + ".part"
            with open(self.img, "rb") as f, open(part, "wb") as o:
                f.seek(self.first * 512)
                o.write(f.read(self.count * 512))
        else:
            part = self.img
        p = subprocess.run(["fsck.fat", "-n", "-v", part], capture_output=True, env=ENV)
        out = p.stdout.decode("utf-8", "replace") + p.stderr.decode("utf-8", "replace")
        if part != self.img:
            os.remove(part)
        rc = p.returncode
        # (fsck.fat 4.2 lit une étiquette en +43 même sans BPB étendu : une disquette de DOS 3.x, dos3.img, a toujours
        # ce message, l'image d'origine aussi ; c'est le seul toléré)
        benign = ("Label '' stored in boot sector is not valid.", "Auto-removing label from boot sector.")
        if rc == 1 and not p.stderr.strip():
            probs = [l.strip() for l in out.splitlines() if l.startswith(("Label", "  Auto"))]
            if probs and all(l in benign for l in probs) and "Fixing" not in out and "Free cluster summary" not in out:
                rc = 0
        return rc, out


def fat_free_from_fsck(out):
    m = re.search(r"(\d+)/(\d+) clusters", out)
    return (int(m.group(2)) - int(m.group(1))) if m else None


def suite(exe, work, name, part, fs):
    img = os.path.join(work, name)
    d = Disk(exe, img, part["first"] if part["num"] else 0, part["count"] if part["num"] else 0)
    tag = "%s p%d %s" % (name, part["num"], fs)
    is_fat = fs != "exFAT"
    # 1. ce qu'a posé mtools (ou mkdisk.py)
    rc, out, err = d.fh("info")
    check(rc == 0 and ("type %s " % fs).encode() in out, tag + " : info (type %s)" % fs, out + err.encode())
    print("      ", out.decode().strip())
    rc, out, err = d.fh("ls", "/", "ls", "/Documents anciens")
    names = out.decode("utf-8", "replace")
    check(rc == 0 and "Lisez-moi.txt" in names and "Un nom de fichier assez long.txt" in names and "Été 1994.txt" in names,
          tag + " : ls (noms longs, accents)", names + err)
    for path, h in part["files"].items():
        rc, out, err = d.fh("cat", path)
        check(rc == 0 and hashlib.sha256(out).hexdigest() == h, tag + " : lu " + path, err)
    # 2. écritures
    rnd = random.Random(name + fs)
    data = {
        "Nouveau fichier au nom long.txt": b"bonjour depuis Korin\n",
        "Dossier créé par Korin/Rapport annuel 2026.txt": bytes(rnd.getrandbits(8) for _ in range(5000)),
        "Dossier créé par Korin/grand fichier.bin": bytes(rnd.getrandbits(8) for _ in range(150 * 1024 + 77)),
        "petit.dat": bytes(range(256)) * 3,
    }
    src = {}
    for k, v in data.items():
        p = os.path.join(work, "src_%d" % len(src))
        with open(p, "wb") as f:
            f.write(v)
        src[k] = p
    rc, out, err = d.fh("mkdir", "/Dossier créé par Korin", "put", src["Nouveau fichier au nom long.txt"],
                        "/Nouveau fichier au nom long.txt", "putsmall", src["Dossier créé par Korin/Rapport annuel 2026.txt"],
                        "/Dossier créé par Korin/Rapport annuel 2026.txt", "put", src["Dossier créé par Korin/grand fichier.bin"],
                        "/Dossier créé par Korin/grand fichier.bin", "put", src["petit.dat"], "/petit.dat",
                        "append", src["petit.dat"], "/petit.dat")
    check(rc == 0, tag + " : mkdir, put, putsmall, append", err)
    data["petit.dat"] = data["petit.dat"] * 2
    # renommer (la casse seule, puis un autre nom), déplacer dans un dossier, effacer
    rc, out, err = d.fh("mv", "/AUTOEXEC.BAT", "/autoexec.bat", "mv", "/Lisez-moi.txt", "/Lisez-moi d'abord.txt",
                        "mv", "/Documents anciens/Sous-dossier", "/Dossier créé par Korin/Déplacé ici",
                        "rm", "/gros.bin", "mkdir", "/vide", "rm", "/vide")
    check(rc == 0, tag + " : mv (casse, nom long, dossier déplacé), rm", err)
    rc, out, err = d.fh("ls", "/", "ls", "/Dossier créé par Korin", "cat", "/Dossier créé par Korin/Déplacé ici/profond.txt")
    lst = out.decode("utf-8", "replace")
    check(rc == 0 and "autoexec.bat" in lst and "Lisez-moi d'abord.txt" in lst and "gros.bin" not in lst
          and "Déplacé ici" in lst and lst.endswith("tout au fond\n"), tag + " : relu par fatfs après les écritures", lst + err)
    if is_fat:
        rc, out = d.fsck()
        check(rc == 0, tag + " : fsck.fat -n propre", out)
        for path, v in data.items():
            got = d.mread(path)
            check(got == v, tag + " : mtools relit " + path, "" if got is None else "%d octets" % len(got))
        got = d.mread("Dossier créé par Korin/Déplacé ici/profond.txt")
        check(got == b"tout au fond\n", tag + " : mtools relit le dossier déplacé (« .. » réécrit)")
        listing = d.mnames("")
        # (« autoexec.bat » : un nom 8.3 en minuscules, sans entrée LFN ; mdir l'écrit d'après les drapeaux de casse)
        check("autoexec bat" in listing and "Lisez-moi d'abord.txt" in listing and "AUTOEX~" not in listing,
              tag + " : mdir voit les noms (8.3 en minuscules sans nom long, noms longs)", listing)
        rc, out2, err = d.fh("info")
        m = re.search(rb"libre (-?\d+) cluster (\d+)", out2)
        free = int(m.group(1)) // int(m.group(2)) if m else None
        check(free == fat_free_from_fsck(out), tag + " : clusters libres de FS_INFO = ceux de fsck (%s)" % free,
              "fsck : %s" % fat_free_from_fsck(out))
        rc, out3, err = d.fh("put", src["petit.dat"], "/README.TXT", "put", src["petit.dat"], "/readme2.txt",
                             "put", src["petit.dat"], "/Mixte.txt")
        listing = d.mnames("")
        check(rc == 0 and "README   TXT" in listing and "readme2  txt" in listing and "MIXTE~1  TXT" in listing
              and "Mixte.txt" in listing, tag + " : 8.3 tel quel (README.TXT, readme2.txt), casse mêlée en nom long", listing)
        got = d.mread("README.TXT")
        check(got == data["petit.dat"][:768], tag + " : mtools relit README.TXT")
        rc, out = d.fsck()
        check(rc == 0, tag + " : fsck.fat -n propre (noms 8.3)", out)
    else:
        for path, v in data.items():
            rc, got, err = d.fh("cat", path)
            check(rc == 0 and got == v, tag + " : relu " + path, err)
    # 3. lecture seule : écrire est refusé
    rc, out, err = d.fh("mkdir", "/interdit", ro=True)
    check(rc == 1 and "erreur -1" in err, tag + " : lecture seule (E_PERM)", err)
    # 4. racine pleine (FAT12/16 : taille fixe), puis dossier plein ailleurs
    if fs in ("FAT12", "FAT16"):
        rc, out, err = d.fh("fill", "3000", "")
        m = re.search(rb"fill : (\d+) cr", out)
        made = int(m.group(1)) if m else -1
        check(rc == 1 and "erreur %d" % E_NOSPC in err and made > 0, tag + " : racine fixe pleine -> E_NOSPC après %d fichiers" % made, out + err.encode())
        rc, out = d.fsck()
        check(rc == 0, tag + " : fsck.fat -n propre (racine pleine)", out)
        rc, out, err = d.fh("rm", "/f0.txt", "rm", "/f1.txt", "rm", "/f2.txt", "rm", "/f3.txt",
                            "put", src["petit.dat"], "/après.dat")
        check(rc == 0, tag + " : la place rendue sert de nouveau", err)
    # 5. disque plein
    big = os.path.join(work, "big")
    with open(big, "wb") as f:
        f.write(b"\xa5" * (part["count"] * 512))
    rc, out, err = d.fh("mkdir", "/plein", "put", big, "/plein/trop gros.bin")
    check(rc == 1 and "erreur %d" % E_NOSPC in err, tag + " : disque plein -> E_NOSPC", err)
    rc, out, err = d.fh("stat", "/plein/trop gros.bin", "rm", "/plein/trop gros.bin", "rm", "/plein")
    check(rc == 0, tag + " : le fichier coupé s'efface", out.decode() + err)
    if is_fat:
        rc, out = d.fsck()
        check(rc == 0, tag + " : fsck.fat -n propre (après disque plein)", out)
        rc, out2, err = d.fh("info")
        m = re.search(rb"libre (-?\d+) cluster (\d+)", out2)
        free = int(m.group(1)) // int(m.group(2)) if m else None
        check(free == fat_free_from_fsck(out), tag + " : libres = fsck après disque plein (%s)" % free)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--work", default="")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--no-san", action="store_true")
    ap.add_argument("--only", default="", help="seulement ces images (noms séparés par des virgules)")
    a = ap.parse_args()
    work = a.work or tempfile.mkdtemp(prefix="fathost.")
    os.makedirs(work, exist_ok=True)
    exe = build(work, not a.no_san)
    imgdir = os.path.join(work, "orig")
    spec = importlib.util.spec_from_file_location("mkimages", os.path.join(ROOT, "tools", "imgmount", "mkimages.py"))
    mk = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mk)
    sys.argv = ["mkimages", imgdir]
    mk.main()
    man = json.load(open(os.path.join(imgdir, "manifest.json"), encoding="utf-8"))
    only = set(x for x in a.only.split(",") if x)
    for name, info in man.items():
        if only and name not in only:
            continue
        for part in info["parts"]:
            if part["fs"] not in ("FAT12", "FAT16", "FAT32", "exFAT"):
                continue
            shutil.copy(os.path.join(imgdir, name), os.path.join(work, name))
            print("====", name, "partition", part["num"], part["fs"])
            suite(exe, work, name, part, part["fs"])
    # src/lib/diskprobe (l'app et la commande imgmount) : mêmes partitions et mêmes systèmes que le manifeste
    probe = os.path.join(work, "probehost")
    subprocess.check_call(["gcc", "-std=gnu11", "-g", "-O1", "-Wall", "-Wextra", "-Werror",
                           os.path.join(ROOT, "src", "lib", "diskprobe", "test", "probehost.c"), "-o", probe])
    for name, info in man.items():
        out = subprocess.run([probe, os.path.join(imgdir, name)], capture_output=True).stdout.decode("utf-8")
        got = [l.split()[:4] for l in out.splitlines() if not l.startswith("table")]
        want = [[str(p["num"]), str(p["first"]), str(p["count"]), p["fs"].split()[0]] for p in info["parts"]] \
            or [["0", "0", str(info["size"] // 512), "vide"]]
        check(got == want, "diskprobe : " + name + " -> " + "; ".join(l for l in out.splitlines()), "attendu %s" % want)
    # une image sans système de fichiers : refusée au montage
    p = subprocess.run([exe, os.path.join(imgdir, "raw.bin"), "info"], capture_output=True)
    check(p.returncode == 2, "raw.bin : pas de système de fichiers reconnu (refusé)", p.stderr)
    print("bilan : %d ok, %d échecs" % (oks, fails))
    if not a.keep and not a.work:
        shutil.rmtree(work)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
