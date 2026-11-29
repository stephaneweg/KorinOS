"""pctest : Machines virtuelles (src/apps/vmmanager) sur Korin PC sous QEMU q35, comme tools/godot/pctest.py.

  python3 -I tools/vmmanager/pctest.py prep [--mb 400] [--qemu-dir DOSSIER] [--fresh] [--floppies]
      build/pc/vmtest/root : une COPIE de build/pc/sysroot (sans python, dotnet, gcc ; refaite par
      tools/pc/sysroot.sh et sysroot_apps.sh si elle manque, sous le verrou build/pc.lock), puis l'app
      (build/pc/apps/sdroot/apps/vmmanager.app, sh tools/pc/apps.sh vmmanager) et son icône, telnetd (mot de passe
      d'essai « essai »), une image de DVD factice (HOME:/iso/essai.iso) ; --qemu-dir : un /apps/qemu construit
      (le port de QEMU), copié dans l'arbre ; puis le disque build/pc/vmtest/disk.img
  python3 -I tools/vmmanager/pctest.py run [--port 2398] --qemu "-device usb-tablet,bus=xhci.0" "commande" | shot:NOM
      | click:X,Y | ... : comme tools/python/pctest.py run, dans build/pc/vmtest (captures : build/pc/vmtest/NOM.png)
"""
import argparse
import importlib.util
import os
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PC = os.path.join(ROOT, "build", "pc")
W = os.path.join(PC, "vmtest")
TROOT = os.path.join(W, "root")
IMG = os.path.join(W, "disk.img")
LOCK = os.path.join(ROOT, "build", "pc.lock")


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def locked(fn):
    if os.environ.get("VMTEST_HAVE_LOCK") == "1":	# (l'appelant tient déjà build/pc.lock)
        return fn()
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


def prep(a):
    src = os.path.join(PC, "sysroot")

    def copy():
        if a.fresh or not os.path.isdir(src):
            subprocess.check_call(["sh", "tools/pc/sysroot.sh"], cwd=ROOT)
            subprocess.check_call(["sh", "tools/pc/sysroot_apps.sh"], cwd=ROOT)
        if os.path.isdir(TROOT):
            shutil.rmtree(TROOT)		# (notre copie, dans build/pc/vmtest)
        os.makedirs(W, exist_ok=True)
        shutil.copytree(src, TROOT, ignore=lambda d, n: [x for x in n if os.path.samefile(d, src)
                                                         and x in ("python", "dotnet", "gcc", ".vibe")])
    locked(copy)
    app = os.path.join(TROOT, "apps", "vmmanager.app")
    if os.path.isdir(app):
        shutil.rmtree(app)
    shutil.copytree(os.path.join(PC, "apps", "sdroot", "apps", "vmmanager.app"), app)
    shutil.copy(os.path.join(ROOT, "tools", "icons", "rendered", "vmmanager.rgba"), os.path.join(app, "icon.rgba"))
    if a.qemu_dir:
        q = os.path.join(TROOT, "apps", "qemu")
        if os.path.isdir(q):
            shutil.rmtree(q)
        shutil.copytree(a.qemu_dir, q)
    if a.floppies:		# (deux disquettes d'essai : tools/vmmanager/mkfloppies.sh, dans HOME:/disquettes)
        subprocess.check_call(["sh", os.path.join(ROOT, "tools", "vmmanager", "mkfloppies.sh"),
                               os.path.join(TROOT, "home", "disquettes")])
    iso = os.path.join(TROOT, "home", "iso")
    os.makedirs(iso, exist_ok=True)
    with open(os.path.join(iso, "essai.iso"), "wb") as f:
        f.write(b"\0" * 65536)
    boot = os.path.join(TROOT, "EFI", "BOOT")
    os.makedirs(boot, exist_ok=True)
    shutil.copy(os.path.join(PC, "esp", "EFI", "BOOT", "BOOTX64.EFI"), os.path.join(boot, "BOOTX64.EFI"))
    etc = os.path.join(TROOT, "etc")
    open(os.path.join(etc, "remote.txt"), "w", encoding="ascii").write("password = essai\n")
    sv = os.path.join(etc, "services.txt")
    s = open(sv, encoding="utf-8").read()
    if "/sys/svc/telnetd" not in s:
        s += "# essais de tools/vmmanager/pctest.py : telnet\n/sys/svc/telnetd\n"
        open(sv, "w", encoding="utf-8", newline="\n").write(s)
    subprocess.check_call([sys.executable, "-I", os.path.join(ROOT, "tools", "pc", "mkkorindisk.py"), IMG,
                           "--layout", "zbook", "--korin-mb", str(a.mb), "--sysroot", TROOT, "--no-windows",
                           "--cfg", "default = korin\ntimeout = 0"])
    print(IMG, os.path.getsize(IMG))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mode", choices=["prep", "run"])
    ap.add_argument("cmd", nargs="*")
    ap.add_argument("--mb", type=int, default=400)
    ap.add_argument("--qemu-dir", default="")
    ap.add_argument("--floppies", action="store_true", help="prep : deux disquettes d'essai dans HOME:/disquettes")
    ap.add_argument("--fresh", action="store_true", help="prep : refaire build/pc/sysroot (sysroot.sh, sysroot_apps.sh)")
    ap.add_argument("--port", type=int, default=2398)
    ap.add_argument("--hostfwd", action="append", default=[])
    ap.add_argument("--smp", type=int, default=4)
    ap.add_argument("--mem", default="4G")
    ap.add_argument("--boot", type=float, default=180)
    ap.add_argument("--shot", default="")
    ap.add_argument("--qemu", default="")
    a = ap.parse_args()
    if a.mode == "prep":
        prep(a)
        return 0
    pt = load("pctest", os.path.join(ROOT, "tools", "python", "pctest.py"))
    pt.W, pt.TROOT, pt.IMG = W, TROOT, IMG
    return pt.run(a)


if __name__ == "__main__":
    sys.exit(main())
