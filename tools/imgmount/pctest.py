"""pctest : Images disque (src/apps/imgmount), la commande imgmount et fatfs FAT12/16 sur Korin PC sous QEMU q35
(29/11/2026), comme tools/vmmanager/pctest.py.

  python3 -I tools/imgmount/pctest.py prep [--mb 500] [--quick]
      build/pc/imgtest/root : une COPIE de build/pc/sysroot, telnetd (mot de passe
      d'essai « essai », aussi celui du compte user : sudo, carte d'élévation), les icônes, et les images de tools/imgmount/mkimages.py dans HOME:/img (une copie de la
      disquette au nom à espaces : « disquette de DOS.img ») ; puis le disque build/pc/imgtest/disk.img
  python3 -I tools/imgmount/pctest.py run [--port 2402] --qemu "-device usb-tablet,bus=xhci.0" "commande" | shot:NOM
      | click:X,Y | ... : comme tools/python/pctest.py run, dans build/pc/imgtest (captures : build/pc/imgtest/NOM.png)
  python3 -I tools/imgmount/pctest.py run --persist ... puis extract /home/img/dos.img ...
      le run sur une copie écrite du disque (build/pc/imgtest/disk-rw.img), puis les fichiers de Korin tirés de sa
      partition « KORIN OS » vers build/pc/imgtest/out (fsck.fat et mtools sur l'hôte)
prep et run prennent le verrou build/pc.lock (attendu s'il est pris). Le disque d'essai est en snapshot (jamais écrit) : les écritures se relisent dans Korin même, pendant le run.
"""
import argparse
import hashlib
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PC = os.path.join(ROOT, "build", "pc")
W = os.path.join(PC, "imgtest")
TROOT = os.path.join(W, "root")
IMG = os.path.join(W, "disk.img")
RWIMG = os.path.join(W, "disk-rw.img")
LOCK = os.path.join(ROOT, "build", "pc.lock")


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def locked(fn):
    for _ in range(900):
        try:
            os.mkdir(LOCK)
            break
        except FileExistsError:
            time.sleep(1)
    else:
        raise SystemExit("build/pc.lock pris depuis 15 min")
    try:
        return fn()
    finally:
        os.rmdir(LOCK)


def quick():
    """--quick : seulement ce que cet essai change (imgmount, eject, mount, df ; fatfs, imgblk ; les apps imgmount,
    files et disks) recopié dans l'arbre d'essai déjà fait (vfs est dans l'initrd : tools/pc/build.sh)"""
    for n in ("imgmount", "eject", "mount", "df"):
        shutil.copy(os.path.join(ROOT, "build", "bin", "x86_64", n), os.path.join(TROOT, "bin", n))
    for n in ("fatfs", "imgblk", "vfs", "isofs"):
        shutil.copy(os.path.join(ROOT, "build", "svc", "x86_64", n), os.path.join(TROOT, "sys", "svc", n))
    for app in ("imgmount", "files", "disks"):
        s = os.path.join(PC, "apps", "sdroot", "apps", app + ".app")
        d = os.path.join(TROOT, "apps", app + ".app")
        if os.path.isdir(s):
            shutil.copytree(s, d, dirs_exist_ok=True)
            f = os.path.join(ROOT, "tools", "icons", "rendered", app + ".rgba")
            if os.path.isfile(f):
                shutil.copy(f, os.path.join(d, "icon.rgba"))


def prep(a):
    src = os.path.join(PC, "sysroot")
    if not os.path.isdir(src):
        raise SystemExit("absent : build/pc/sysroot (sh tools/pc/sysroot.sh puis sysroot_apps.sh)")
    if a.quick and os.path.isdir(TROOT):
        quick()
        return disk(a)

    def copy():
        if os.path.isdir(TROOT):
            shutil.rmtree(TROOT)  # (notre copie, dans build/pc/imgtest)
        os.makedirs(W, exist_ok=True)
        shutil.copytree(src, TROOT, ignore=lambda d, n: [x for x in n if os.path.samefile(d, src)
                                                         and x in ("python", "dotnet", "gcc", ".vibe")])
    copy()
    for app in ("imgmount", "files", "disks"):
        f = os.path.join(ROOT, "tools", "icons", "rendered", app + ".rgba")
        d = os.path.join(TROOT, "apps", app + ".app")
        if os.path.isdir(d) and os.path.isfile(f):
            shutil.copy(f, os.path.join(d, "icon.rgba"))
    home = os.path.join(TROOT, "home", "img")
    os.makedirs(home, exist_ok=True)
    mk = load("mkimages", os.path.join(ROOT, "tools", "imgmount", "mkimages.py"))
    tmp = tempfile.mkdtemp()
    try:
        sys.argv = ["mkimages", tmp]
        mk.main()
        for f in os.listdir(tmp):
            shutil.copy(os.path.join(tmp, f), os.path.join(home, f))
    finally:
        shutil.rmtree(tmp)
    shutil.copy(os.path.join(home, "floppy144.img"), os.path.join(home, "disquette de DOS.img"))
    etc = os.path.join(TROOT, "etc")
    open(os.path.join(etc, "remote.txt"), "w", encoding="ascii").write("password = essai\n")
    # le compte user a le mot de passe d'essai « essai » (sudo en exige un ; la carte d'élévation le demande) :
    # l'empreinte d'authd, pbkdf2-sha256 à 600 000 tours (src/svc/authd/pwhash.h)
    salt = os.urandom(16)
    h = hashlib.pbkdf2_hmac("sha256", b"essai", salt, 600000)
    open(os.path.join(etc, "shadow.ini"), "w", encoding="ascii").write(
        "[shadow]\nuser = pbkdf2-sha256$600000$%s$%s\n" % (salt.hex(), h.hex()))
    # (avec un mot de passe, l'écran de connexion attendrait : la session de user s'ouvre seule)
    si = os.path.join(etc, "system.ini")
    t = open(si, encoding="utf-8").read() if os.path.isfile(si) else ""
    if not any(l.strip().startswith("autologin") for l in t.splitlines()):
        open(si, "w", encoding="utf-8", newline="\n").write(t.rstrip("\n") + "\nautologin = user\n")
    sv = os.path.join(etc, "services.txt")
    s = open(sv, encoding="utf-8").read()
    if "/sys/svc/telnetd" not in s:
        s += "# essais de tools/imgmount/pctest.py : telnet\n/sys/svc/telnetd\n"
        open(sv, "w", encoding="utf-8", newline="\n").write(s)
    quick()  # (les binaires de l'essai les plus récents, même si build/pc/sysroot est plus ancien)
    disk(a)


def disk(a):
    subprocess.check_call([sys.executable, "-I", os.path.join(ROOT, "tools", "pc", "mkkorindisk.py"), IMG,
                           "--layout", "zbook", "--korin-mb", str(a.mb), "--sysroot", TROOT, "--no-windows",
                           "--cfg", "default = korin\ntimeout = 0"])
    print(IMG, os.path.getsize(IMG))


def extract(a):
    """les fichiers nommés (chemins de Korin, /home/img/x.img) tirés de la partition « KORIN OS » de disk-rw.img
    (après un run --persist) vers build/pc/imgtest/out, par mtools"""
    import struct
    with open(RWIMG, "rb") as f:
        f.seek(512)
        h = f.read(512)
        lba, count, esz = struct.unpack_from("<QII", h, 72)
        f.seek(lba * 512)
        ents = f.read(count * esz)
        off = None
        for i in range(count):
            first = struct.unpack_from("<Q", ents, i * esz + 32)[0]
            if not first:
                continue
            f.seek(first * 512)
            b = f.read(512)
            if b[71:82] == b"KORIN OS   " or b[43:54] == b"KORIN OS   ":
                off = first * 512
    if off is None:
        raise SystemExit("pas de partition « KORIN OS » dans " + RWIMG)
    out = os.path.join(W, "out")
    os.makedirs(out, exist_ok=True)
    env = dict(os.environ, MTOOLS_SKIP_CHECK="1", LC_ALL="C.UTF-8")
    for p in a.cmd:
        subprocess.check_call(["mcopy", "-o", "-i", "%s@@%d" % (RWIMG, off), "::" + p, os.path.join(out, os.path.basename(p))], env=env)
        print(os.path.join(out, os.path.basename(p)))
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mode", choices=["prep", "run", "extract"])
    ap.add_argument("--persist", action="store_true", help="run : sur une copie du disque, écrite (disk-rw.img)")
    ap.add_argument("cmd", nargs="*")
    ap.add_argument("--mb", type=int, default=500)
    ap.add_argument("--quick", action="store_true", help="prep : l'arbre d'essai gardé, seuls les binaires de l'essai recopiés")
    ap.add_argument("--port", type=int, default=2402)
    ap.add_argument("--hostfwd", action="append", default=[])
    ap.add_argument("--smp", type=int, default=4)
    ap.add_argument("--mem", default="4G")
    ap.add_argument("--boot", type=float, default=180)
    ap.add_argument("--shot", default="")
    ap.add_argument("--qemu", default="")
    a = ap.parse_args()
    # (build/pc.lock pendant tout prep et tout run : ils écrivent dans build/pc)
    if a.mode == "prep":
        locked(lambda: prep(a))
        return 0
    if a.mode == "extract":
        return extract(a)
    pt = load("pctest", os.path.join(ROOT, "tools", "python", "pctest.py"))
    pt.W, pt.TROOT, pt.IMG = W, TROOT, IMG
    if a.persist:  # une copie du disque, écrite pour de vrai (sans snapshot) : extract la relit ensuite
        def popen_rw(args, *k, **kw):
            return subprocess.Popen([x.replace("snapshot=on,", "") for x in args], *k, **kw)

        def run_rw():
            shutil.copy(IMG, RWIMG)
            pt.IMG = RWIMG
            pt.subprocess = type("sp", (), {"Popen": staticmethod(popen_rw), "TimeoutExpired": subprocess.TimeoutExpired})
            return pt.run(a)
    # le compte user a un mot de passe : telnetd est en mode comptes (« Compte : » avant « Mot de passe : ») ;
    # le Telnet de tools/armpi_remote.py répond « user » pour le run de tools/python/pctest.py
    base_load = pt.load

    def load_acc(name, path):
        m = base_load(name, path)
        if name == "armpi_remote":
            T = m.Telnet

            class Acc(T):
                def read_until(self, marker, timeout=30):
                    d = T.read_until(self, marker, timeout)
                    if marker == b" : " and b"Compte" in d:
                        self.s.sendall(b"user\r\n")
                        d = T.read_until(self, marker, timeout)
                    return d
            m.Telnet = Acc
        return m
    pt.load = load_acc
    return locked(run_rw if a.persist else lambda: pt.run(a))


if __name__ == "__main__":
    sys.exit(main())
