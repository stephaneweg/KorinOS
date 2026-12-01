"""pctest : Undervault (src/apps/undervault) dans Korin PC sous QEMU q35, comme tools/imgmount/pctest.py.

  python -I tools/undervault/pctest.py prep [--mb 400]
      build/pc/uvtest/root : une COPIE de build/pc/sysroot (sans python, dotnet, gcc), undervault.app de
      build/pc/apps/sdroot (wsl sh tools/pc/apps.sh undervault) et son icone, telnetd (mot de passe d'essai
      « essai ») ; puis le disque build/pc/uvtest/disk.img
  python -I tools/undervault/pctest.py run [--port 2406] "spawn:/apps/undervault.app/main" "sleep:8" "shot:titre"
      "key:ret" ... : comme tools/python/pctest.py run, dans build/pc/uvtest (captures : build/pc/uvtest/NOM.png)
  python -I tools/undervault/pctest.py clean
      efface build/pc/uvtest (l'arbre et le disque d'essai)
prep et run prennent le verrou build/pc.lock. Le disque est en snapshot : jamais ecrit.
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
W = os.path.join(PC, "uvtest")
TROOT = os.path.join(W, "root")
IMG = os.path.join(W, "disk.img")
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


def prep(a):
    src = os.path.join(PC, "sysroot")
    app = os.path.join(PC, "apps", "sdroot", "apps", "undervault.app")
    if not os.path.isdir(src):
        raise SystemExit("absent : build/pc/sysroot (sh tools/pc/sysroot.sh)")
    if not os.path.isdir(app):
        raise SystemExit("absent : " + app + " (wsl sh tools/pc/apps.sh undervault)")
    if os.path.isdir(TROOT):
        shutil.rmtree(TROOT)  # (notre copie, dans build/pc/uvtest)
    os.makedirs(W, exist_ok=True)
    shutil.copytree(src, TROOT, ignore=lambda d, n: [x for x in n if os.path.samefile(d, src)
                                                     and x in ("python", "dotnet", "gcc", ".vibe")])
    d = os.path.join(TROOT, "apps", "undervault.app")
    shutil.copytree(app, d, dirs_exist_ok=True)
    shutil.copy(os.path.join(ROOT, "tools", "icons", "rendered", "undervault.rgba"), os.path.join(d, "icon.rgba"))
    for f in ("help_fr.md", "help_en.md"):
        shutil.copy(os.path.join(ROOT, "src", "apps", "undervault", f), os.path.join(d, f))
    etc = os.path.join(TROOT, "etc")
    open(os.path.join(etc, "remote.txt"), "w", encoding="ascii").write("password = essai\n")
    sv = os.path.join(etc, "services.txt")
    s = open(sv, encoding="utf-8").read()
    if "/sys/svc/telnetd" not in s:
        s += "# essais de tools/undervault/pctest.py : telnet\n/sys/svc/telnetd\n"
        open(sv, "w", encoding="utf-8", newline="\n").write(s)
    subprocess.check_call([sys.executable, "-I", os.path.join(ROOT, "tools", "pc", "mkkorindisk.py"), IMG,
                           "--layout", "zbook", "--korin-mb", str(a.mb), "--sysroot", TROOT, "--no-windows",
                           "--cfg", "default = korin\ntimeout = 0"])
    print(IMG, os.path.getsize(IMG))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mode", choices=["prep", "run", "clean"])
    ap.add_argument("cmd", nargs="*")
    ap.add_argument("--mb", type=int, default=400)
    ap.add_argument("--port", type=int, default=2406)
    ap.add_argument("--hostfwd", action="append", default=[])
    ap.add_argument("--smp", type=int, default=4)
    ap.add_argument("--mem", default="4G")
    ap.add_argument("--boot", type=float, default=180)
    ap.add_argument("--shot", default="")
    ap.add_argument("--qemu", default="")
    a = ap.parse_intermixed_args()
    if a.mode == "clean":
        shutil.rmtree(W, ignore_errors=True)
        return 0
    if a.mode == "prep":
        locked(lambda: prep(a))
        return 0
    pt = load("pctest", os.path.join(ROOT, "tools", "python", "pctest.py"))
    pt.W, pt.TROOT, pt.IMG = W, TROOT, IMG
    return locked(lambda: pt.run(a))


if __name__ == "__main__":
    sys.exit(main())
