"""Essai de bout en bout de MuseGadget sous QEMU (Korin PC), sans radio : btd avec son contrôleur simulé,
« musegadget pair » du SDK porté, et un téléphone simulé (tools/musegadget/phone_sim.py) qui joue le début de
l'installation de l'app Muse (annonce, GATT, get_device_info, déconnexion).

  wsl sh tools/pc/build.sh ; wsl sh tools/pc/sysroot.sh          (le système, btd et btdev compris)
  wsl sh -c "MUSE_SDK=/mnt/c/.../muse-gadget-sdk sh tools/musegadget/build.sh"
  python -I tools/musegadget/qemu_test.py [--no-prep]

--base-opk ARCHIVE : démarrer sur le système publié (pc-*.opk de korin-package : son noyau, son initrd, ses
fichiers), avec par-dessus seulement les arbres --add (les fichiers que l'on va publier : le paquet bluetooth...) ;
--skip FICHIER : un fichier de l'archive laissé de côté (retiré par la nouvelle version : bin/btperiph) ;
--qemu "ARGS" : des arguments de plus pour QEMU (-device usb-kbd,bus=xhci.0 : l'essai de etc/drivers.d).

Le réseau du SDK est coupé par un mandataire HTTPS fermé (127.0.0.1:9) : l'essai ne parle à aucun serveur.
L'image de disque (build/pc/pytest) est effacée à la fin, sauf --keep.
"""
import argparse
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MG = os.path.join(ROOT, "build", "pc", "musegadget")
OVERLAY = os.path.join(MG, "overlay")
BASE = os.path.join(MG, "base")
PCTEST = os.path.join(ROOT, "tools", "python", "pctest.py")

CMDS = [
    "ls -la /sys/svc/btd /bin/btdev /bin/musegadget /lib/musegadget/ble_server_korin.py",
    "btdev status",
    "ls -la /bin/btperiph 2>&1 ; ls -la /etc/drivers.d ; cat /etc/drivers.d/*.txt ; grep -c e0/01 /etc/drivers.txt ; true",
    "python3 -c 'import sys; print(sys.path); import cryptography, websockets; print(cryptography.__version__)'",
    "(HOME=/home https_proxy=http://127.0.0.1:9 HTTPS_PROXY=http://127.0.0.1:9 musegadget -v pair --timeout 120"
    " > /tmp/pair.log 2>&1 &) ; sleep 1 ; echo lancé",
    "@180 python3 /home/mgtest/phone_sim.py",
    "sleep 4 ; echo === pair ; cat /tmp/pair.log",
    "btdev status",
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--no-prep", action="store_true")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--base-opk", default="", help="le système publié (une archive pc-*.opk)")
    ap.add_argument("--add", action="append", default=[], help="(avec --base-opk) un arbre copié par-dessus")
    ap.add_argument("--skip", action="append", default=[], help="(avec --base-opk) un fichier de l'archive à laisser")
    ap.add_argument("--qemu", default="", help="des arguments de plus pour QEMU")
    ap.add_argument("--cmd", action="append", default=[],
                    help="une commande à lancer à la place de l'essai (répétable ; tools/musegadget/*.py sont dans "
                         "/home/mgtest : --cmd \"@120 python3 /home/mgtest/net_probe.py\")")
    a = ap.parse_args()
    base = []
    if a.base_opk and not a.no_prep:
        import zipfile
        shutil.rmtree(BASE, ignore_errors=True)
        z = zipfile.ZipFile(a.base_opk)
        for n in z.namelist():
            if n.endswith("/") or n.startswith("PKG/") or n in a.skip:
                continue
            if n == "EFI/Korin/korin.efi":
                d = os.path.join(BASE, "esp", "EFI", "BOOT", "BOOTX64.EFI")
            elif n.startswith("korin/"):
                d = os.path.join(BASE, "esp", n)
            else:
                d = os.path.join(BASE, "root", n)
            os.makedirs(os.path.dirname(d), exist_ok=True)
            open(d, "wb").write(z.read(n))
        base = ["--base", os.path.join(BASE, "root"), "--esp", os.path.join(BASE, "esp")]
        for t in a.add:
            base += ["--overlay", t]
    if not a.no_prep:
        if not os.path.isdir(os.path.join(MG, "root")):
            raise SystemExit("absent : build/pc/musegadget/root (tools/musegadget/build.sh)")
        shutil.rmtree(OVERLAY, ignore_errors=True)
        shutil.copytree(os.path.join(MG, "root"), OVERLAY)
        os.makedirs(os.path.join(OVERLAY, "home", "mgtest"), exist_ok=True)
        for f in ("phone_sim.py", "net_probe.py", "fake_bridge.py"):
            shutil.copy(os.path.join(ROOT, "tools", "musegadget", f), os.path.join(OVERLAY, "home", "mgtest", f))
        # cryptography, cffi, websockets (et pycparser) : le site-packages construit (build/pc/python, paquet vibe)
        sp = os.path.join(ROOT, "build", "pc", "python", "site-packages")
        dst = os.path.join(OVERLAY, "devtools", "python", "lib", "python3.14", "site-packages")
        os.makedirs(dst, exist_ok=True)
        for f in os.listdir(sp):
            if f.split("-")[0].split(".")[0] in ("cryptography", "cffi", "_cffi_backend", "websockets", "pycparser"):
                (shutil.copytree if os.path.isdir(os.path.join(sp, f)) else shutil.copy)(os.path.join(sp, f),
                                                                                         os.path.join(dst, f))
        subprocess.check_call([sys.executable, "-I", PCTEST, "prep", "--no-tests"] + base + ["--overlay", OVERLAY,
                               "--service", "/sys/svc/btd sim"])  # (btd : lancé par init2, sa sortie au journal)
    # QEMU : celui de Windows (C:\Program Files\qemu) s'il est là, sinon celui de WSL (pctest.py sous Linux, en root
    # pour KVM, avec l'edk2 de ~/korin-cloud/env.sh, tools/cloud/setup.sh : l'OVMF d'Ubuntu n'a pas de shell)
    try:
        os.remove(os.path.join(ROOT, "build", "pc", "pytest", "ovmf_vars.fd"))  # (peut-être celui d'un autre edk2)
    except OSError:
        pass
    run = ["--boot", "180", "run"] + (a.cmd or CMDS)
    if os.name == "nt" and not os.path.isfile(r"C:\Program Files\qemu\qemu-system-x86_64.exe"):
        sh = ('for f in /home/*/korin-cloud/env.sh; do [ -f "$f" ] && . "$f"; done; '
              'exec python3 -u -I tools/python/pctest.py "$@"')
        rc = subprocess.call(["wsl", "-u", "root", "--cd", ROOT, "--exec", "sh", "-c", sh, "sh",
                              "--qemu=-accel kvm " + a.qemu] + run)
    else:
        rc = subprocess.call([sys.executable, "-I", PCTEST] + (["--qemu=" + a.qemu] if a.qemu else []) + run)
    log = os.path.join(ROOT, "build", "pc", "pytest", "debug.log")
    if os.path.isfile(log):
        print("=== journal du noyau : btd")
        for ln in open(log, encoding="utf-8", errors="replace"):
            if "btd" in ln or "bthost" in ln or "hwmanager" in ln or "usbkeyboard" in ln:
                print(ln.rstrip())
    if not a.keep:
        w = os.path.join(ROOT, "build", "pc", "pytest")
        for f in ("disk.img",):
            try:
                os.remove(os.path.join(w, f))
            except OSError:
                pass
        shutil.rmtree(os.path.join(w, "root"), ignore_errors=True)
        shutil.rmtree(OVERLAY, ignore_errors=True)
        shutil.rmtree(BASE, ignore_errors=True)
    return rc


if __name__ == "__main__":
    sys.exit(main())
