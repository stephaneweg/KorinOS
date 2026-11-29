"""pctest_n3ds : n3dsemu sur Korin PC x86-64 sous QEMU q35 (docs/EMULATEURS.md, « Sur le PC »). Reprend tools/qt/pctest.py
(disque NVMe d'essai, telnet, les commandes de tools/python/pctest.py), dans build/pc/n3dstest.

  python3 -I tools/emu/pctest_n3ds.py prep [--mb 600] PROGRAMME.elf ...
      l'arbre d'essai build/pc/n3dstest/root : une COPIE de build/pc/sysroot (jamais modifié), n3dsemu.app et le banc
      run_n3ds (tools/pc/apps.sh n3dsemu : build/pc/apps), les programmes donnés (des .elf ou .3dsx, par ex. ceux de
      tools/emu/fuzz_n3ds.py ou les programmes d'essai d'Onyx) dans /home/n3ds, telnetd et le mot de passe d'essai
      « essai » ; puis le disque build/pc/n3dstest/disk.img. Jamais de ROM du commerce dans le dépôt ni dans le cloud.
  python3 -I tools/emu/pctest_n3ds.py run [--smp 4] [--mem 4G] "@300 N3DS_FONT=/apps/n3dsemu.app/sysfont.bcfnt
      /bin/run_n3ds --gl /home/n3ds/gpu.elf 120" "spawn:/apps/n3dsemu.app/main /home/n3ds/gpu.elf" "sleep:30" "shot:app"
      démarre QEMU (l'image en snapshot), lance les commandes par telnet, captures dans build/pc/n3dstest

Après `. ~/korin-cloud/env.sh` (docs/agents/CLOUD.md) ; `--qemu "-accel kvm -cpu host"` sur une machine qui a KVM.
"""
import argparse
import importlib.util
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PC = os.path.join(ROOT, "build", "pc")
W = os.path.join(PC, "n3dstest")
TROOT = os.path.join(W, "root")
IMG = os.path.join(W, "disk.img")


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def prep(a):
    if not os.path.isdir(os.path.join(PC, "sysroot")):
        raise SystemExit("absent : build/pc/sysroot (sh tools/pc/build.sh puis sh tools/pc/sysroot.sh)")
    app = os.path.join(PC, "apps", "sdroot", "apps", "n3dsemu.app")
    bench = os.path.join(PC, "apps", "run_n3ds")
    if not os.path.isfile(os.path.join(app, "main")) or not os.path.isfile(bench):
        raise SystemExit("absent : n3dsemu.app ou run_n3ds (sh tools/pc/apps.sh n3dsemu)")
    shutil.rmtree(TROOT, ignore_errors=True)
    os.makedirs(W, exist_ok=True)
    shutil.copytree(os.path.join(PC, "sysroot"), TROOT,
                    ignore=lambda d, names: ["devtools"] if os.path.samefile(d, os.path.join(PC, "sysroot")) else [])
    shutil.copytree(app, os.path.join(TROOT, "apps", "n3dsemu.app"), dirs_exist_ok=True)
    shutil.copy(bench, os.path.join(TROOT, "bin", "run_n3ds"))
    t = os.path.join(TROOT, "home", "n3ds")
    os.makedirs(t, exist_ok=True)
    for p in a.cmd:
        shutil.copy(p, os.path.join(t, os.path.basename(p)))
    etc = os.path.join(TROOT, "etc")
    open(os.path.join(etc, "remote.txt"), "w", encoding="ascii").write("password = essai\n")
    sv = os.path.join(etc, "services.txt")
    s = open(sv, encoding="utf-8").read()
    if "/sys/svc/telnetd" not in s:
        s += "# essais de tools/emu/pctest_n3ds.py : telnet\n/sys/svc/telnetd\n"
        open(sv, "w", encoding="utf-8", newline="\n").write(s)
    subprocess.check_call([sys.executable, "-I", os.path.join(ROOT, "tools", "pc", "mkkorindisk.py"), IMG,
                           "--layout", "zbook", "--korin-mb", str(a.mb), "--sysroot", TROOT,
                           "--cfg", "default = korin\ntimeout = 0"])
    print(IMG, os.path.getsize(IMG))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mode", choices=["prep", "run"])
    ap.add_argument("cmd", nargs="*")
    ap.add_argument("--mb", type=int, default=600)
    ap.add_argument("--port", type=int, default=2397)
    ap.add_argument("--hostfwd", action="append", default=[])
    ap.add_argument("--smp", type=int, default=4)
    ap.add_argument("--mem", default="4G")
    ap.add_argument("--boot", type=float, default=150)
    ap.add_argument("--shot", default="")
    ap.add_argument("--qemu", default="")
    a = ap.parse_args()
    if a.mode == "prep":
        prep(a)
        return
    pt = load("pctest", os.path.join(ROOT, "tools", "python", "pctest.py"))
    pt.W, pt.TROOT, pt.IMG = W, TROOT, IMG
    sys.exit(pt.run(a))


if __name__ == "__main__":
    main()
