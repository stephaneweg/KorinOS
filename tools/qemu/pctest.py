"""pctest : QEMU dans Korin PC, lui-même sous QEMU q35 (docs/QEMU.md « Essais »). Même montage que
tools/godot/pctest.py : une copie de build/pc/sysroot, QEMU posé par tools/qemu/stage.sh, le petit invité
tools/qemu/test/hello.asm (assemblé ici par fasm, dans HOME:/qemu/hello.elf), telnetd, puis le disque.

  python3 -I tools/qemu/pctest.py prep [--mb 400] [--hv] [--quick]
      build/pc/qemutest/root, puis build/pc/qemutest/disk.img ; --hv : « cmdline = hv » dans korin/boot.cfg
      (l'hyperviseur du noyau, pour -accel nvmm ; le QEMU extérieur a déjà -cpu max : AMD-V imbriqué)
  python3 -I tools/qemu/pctest.py run [--port 2399] ... "commande" | shot:NOM | sleep:S | click:X,Y | spawn:…
      comme tools/python/pctest.py run, dans build/pc/qemutest (journal du noyau : build/pc/qemutest/debug.log)

Exemples :
  python3 -I tools/qemu/pctest.py run "@120 /apps/qemu/bin/qemu-img create -f qcow2 /tmp/t.qcow2 64M"
  python3 -I tools/qemu/pctest.py run "@600 /apps/qemu/bin/qemu-system-x86_64 -accel tcg -m 64 -nographic \\
      -nic none -kernel /home/qemu/hello.elf -device isa-debug-exit,iobase=0xf4,iosize=4"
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
W = os.path.join(PC, "qemutest")
TROOT = os.path.join(W, "root")
IMG = os.path.join(W, "disk.img")
LOCK = os.path.join(ROOT, "build", "pc.lock")


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def prep(a):
    if not os.path.isdir(os.path.join(PC, "sysroot")):
        raise SystemExit("absent : build/pc/sysroot (sh tools/pc/build.sh puis sh tools/pc/sysroot.sh)")
    if not (a.quick and os.path.isdir(TROOT)):
        if os.path.isdir(TROOT):
            shutil.rmtree(TROOT)		# (notre copie, dans build/pc/qemutest)
        os.makedirs(W, exist_ok=True)
        for _ in range(600):
            try:
                os.mkdir(LOCK)
                break
            except FileExistsError:
                time.sleep(1)
        else:
            raise SystemExit("build/pc.lock pris depuis 10 min")
        try:
            src = os.path.join(PC, "sysroot")
            shutil.copytree(src, TROOT, ignore=lambda d, n: [x for x in n if os.path.samefile(d, src)
                                                             and x in ("python", "dotnet", "gcc", ".vibe")])
        finally:
            os.rmdir(LOCK)
    # QEMU (stage.sh dans l'arbre : apps/qemu, /apps/qemu/bin dans etc/exec.txt)
    os.makedirs(os.path.join(TROOT, "apps"), exist_ok=True)
    subprocess.check_call(["sh", os.path.join(ROOT, "tools", "qemu", "stage.sh"), TROOT])
    # les essais de libposix du moment (posixtest : groupe signal, ucontext)
    px = os.path.join(PC, "posixtest")
    if os.path.isdir(px):
        for f in os.listdir(px):
            if os.path.isfile(os.path.join(px, f)):
                shutil.copy(os.path.join(px, f), os.path.join(TROOT, "bin", f))
    # le petit invité
    home = os.path.join(TROOT, "home", "qemu")
    os.makedirs(home, exist_ok=True)
    fasm = os.environ.get("KORIN_FASM") or shutil.which("fasm")
    if not fasm:
        raise SystemExit("fasm : KORIN_FASM (tools/cloud/setup.sh base)")
    subprocess.check_call([fasm, os.path.join(ROOT, "tools", "qemu", "test", "hello.asm"),
                           os.path.join(home, "hello.elf")])
    # usr2 (SIGUSR2 à QEMU : -display korin,show=off) dans /bin (exécutable sans chmod)
    tc = os.path.join(os.environ.get("KORIN_TOOLCHAINS", "/opt/toolchains"), "x86_64-onyx-elf-14.2", "bin",
                      "x86_64-onyx-elf-gcc")
    subprocess.check_call([tc, "-specs=" + os.path.join(PC, "posix", "lib", "posix.specs"), "-O2", "-s",
                           os.path.join(ROOT, "tools", "qemu", "test", "usr2.c"),
                           "-o", os.path.join(TROOT, "bin", "usr2")])
    for f in ("disp.sh", "vm.sh", "dns.sh", "dns.ipxe"):		# (des lignes de plus de 255 caractères : trop longues pour telnet)
        shutil.copy(os.path.join(ROOT, "tools", "qemu", "test", f), os.path.join(home, f))
    # l'OVMF de Linux ne lance pas le shell UEFI (startup.nsh) : le chargeur au chemin de secours
    boot = os.path.join(TROOT, "EFI", "BOOT")
    os.makedirs(boot, exist_ok=True)
    shutil.copy(os.path.join(PC, "esp", "EFI", "BOOT", "BOOTX64.EFI"), os.path.join(boot, "BOOTX64.EFI"))
    etc = os.path.join(TROOT, "etc")
    open(os.path.join(etc, "remote.txt"), "w", encoding="ascii").write("password = essai\n")
    sv = os.path.join(etc, "services.txt")
    s = open(sv, encoding="utf-8").read()
    if "/sys/svc/telnetd" not in s:
        s += "# essais de tools/qemu/pctest.py : telnet\n/sys/svc/telnetd\n"
        open(sv, "w", encoding="utf-8", newline="\n").write(s)
    cmd = a.cmdline or ("hv" if a.hv else "")
    cfg = "default = korin\ntimeout = 0" + ("\ncmdline = " + cmd if cmd else "")
    subprocess.check_call([sys.executable, "-I", os.path.join(ROOT, "tools", "pc", "mkkorindisk.py"), IMG,
                           "--layout", "zbook", "--korin-mb", str(a.mb), "--sysroot", TROOT, "--no-windows",
                           "--cfg", cfg])
    print(IMG, os.path.getsize(IMG), "(hv)" if a.hv else "")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mode", choices=["prep", "run"])
    ap.add_argument("cmd", nargs="*")
    ap.add_argument("--mb", type=int, default=400)
    ap.add_argument("--hv", action="store_true", help="prep : l'option hv du noyau (hyperviseur, -accel nvmm)")
    ap.add_argument("--cmdline", help="prep : la ligne d'options du noyau entière (ex. « hv hvdebug »)")
    ap.add_argument("--quick", action="store_true", help="prep : garder la copie de l'arbre, refaire le reste")
    ap.add_argument("--port", type=int, default=2399)
    ap.add_argument("--hostfwd", action="append", default=[])
    ap.add_argument("--smp", type=int, default=4)
    ap.add_argument("--mem", default="3G")
    ap.add_argument("--boot", type=float, default=180)
    ap.add_argument("--shot", default="")
    ap.add_argument("--qemu", default="")
    a = ap.parse_args()
    if a.mode == "prep":
        prep(a)
        return 0
    pt = load("pctest", os.path.join(ROOT, "tools", "python", "pctest.py"))
    pt.W, pt.TROOT, pt.IMG = W, TROOT, IMG
    # une session telnet qui tombe n'arrête pas l'essai : les captures (QMP) continuent, les commandes suivantes
    # sont sautées
    real_load = pt.load

    def load_tolerant(name, path):
        m = real_load(name, path)
        if name == "armpi_remote":
            run0 = m.Telnet.run

            def run(self, c, limit):
                if getattr(self, "dead", False):
                    return "(telnet perdu : commande sautée)\n", 255
                try:
                    return run0(self, c, limit)
                except (EOFError, OSError, TimeoutError) as e:
                    self.dead = True
                    return "(telnet : %s)\n" % str(e)[:160], 255
            m.Telnet.run = run
            m.Telnet.close = lambda self: None if getattr(self, "dead", False) else self.s.close()
        return m
    pt.load = load_tolerant
    return pt.run(a)


if __name__ == "__main__":
    sys.exit(main())
