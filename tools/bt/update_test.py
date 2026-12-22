"""Rejeu sous QEMU (Korin PC) de la mise à jour qui sort le Bluetooth de pc : un système « installé » en pc ANCIEN
et musegadget ANCIEN (leurs archives publiées, leur base /var/pkg/db), un dépôt local (dossier /repo) avec les
nouveaux paquets tels que pub.py les fait (pc, bluetooth, musegadget, signés), puis, en uid 0 au démarrage (un
service d'init2) : pkg update -a, pkg commit (ce que fait le redémarrage), et l'état des fichiers.

  python -I tools/bt/update_test.py --old-pc PC.opk --old-mg MG.opk --pkgman PKGMAN.opk --repo CLONE [--keep]

PKGMAN.opk : le paquet publié qui porte bin/pkg (pkgman), installé lui aussi.

CLONE : un clone de korin-package où pub.py --no-push a écrit les nouveaux paquets (KORIN_PKG_REPO_DIR) ; son
index-pc.txt et ses archives pc/ des paquets nouveaux sont copiés dans /repo. Python et Vibe : ceux de l'arbre
construit (pctest), notés installés à la version de l'index.
"""
import argparse
import configparser
import hashlib
import io
import os
import shutil
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
W = os.path.join(ROOT, "build", "pc", "btupd")
PCTEST = os.path.join(ROOT, "tools", "python", "pctest.py")
NEW = ("pc", "bluetooth", "musegadget")

SCRIPT = r"""#!/bin/bash
# 1er démarrage : pkg update -a (pc étagé, bluetooth et musegadget installés), puis redémarrage ; au démarrage
# suivant, init2 commite pc (pkg commit) avant tout le reste, et ce script montre l'état (FIN)
export PATH=/bin:/sbin:$PATH
D=/home/btupd
exec 2>&1	# (la sortie d'un service va au journal du noyau : build/pc/btupd/boot<N>.log)
show() {
	ls -la /sys/svc/btd /bin/btdev /bin/btperiph /sys/svc/hwmanager /etc/drivers.d /lib/firmware/intel 2>&1
	echo "e0/01 dans drivers.txt : $(grep -c e0/01 /etc/drivers.txt)"
	for p in pc bluetooth musegadget; do echo "$p : $(grep '^version' /var/pkg/db/$p.ini 2>&1)"; done
}
if [ -f $D/fin ]; then exit 0; fi
if [ -f $D/etape1 ]; then
	echo "== après le redémarrage (commit par init2)"; show
	ls /var/pkg/stage 2>&1; cat /var/pkg/commit.log 2>&1
	cat /etc/drivers.d/bluetooth.txt
	echo "== btdev status"; btdev status
	touch $D/fin; echo FIN; exit 0
fi
echo "== avant"; show
echo "== pkg update -a"; pkg update -a; echo "update=$?"
echo "== étagé"; ls /var/pkg/stage 2>&1
echo "== entre les deux"; show
touch $D/etape1
echo "== redémarrage"; reboot
"""


def db_ini(z, name):
    """/var/pkg/db/<nom>.ini d'un paquet installé depuis son archive (comme pkg l'écrit : le manifeste, mode,
    les fichiers et leur SHA-256)."""
    man = z.read("PKG/manifest.ini").decode("utf-8")
    cfg = configparser.ConfigParser(interpolation=None)
    cfg.optionxform = str
    cfg.read_string("[m]\n" + man)
    m = cfg["m"]
    lines = ["[package]"] + ["%s = %s" % (k, m.get(k, "")) for k in
                             ("name", "title", "version", "category", "author", "summary")]
    lines += ["mode = manual", "required = " + m.get("required", "0"), "restart = " + m.get("restart", "0"),
              "needs = " + m.get("needs", ""), "config = " + m.get("config", "")]
    if m.get("boot"):
        lines.append("boot = " + m.get("boot"))
    lines += ["", "[files]"]
    for n in z.namelist():
        if n == "PKG/manifest.ini" or n.endswith("/"):
            continue
        lines.append("%s = %s" % (n, hashlib.sha256(z.read(n)).hexdigest()))
    return "\n".join(lines) + "\n"


def bare_db(name, version):
    return "[package]\nname = %s\nversion = %s\nmode = manual\nrequired = 0\nrestart = 0\nneeds = \nconfig = \n\n[files]\n" % (
        name, version)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--old-pc", required=True)
    ap.add_argument("--old-mg", required=True)
    ap.add_argument("--repo", required=True)
    ap.add_argument("--pkgman", required=True)
    ap.add_argument("--keep", action="store_true")
    a = ap.parse_args()
    shutil.rmtree(W, ignore_errors=True)
    ov = os.path.join(W, "overlay")
    zpc, zmg, zpk = zipfile.ZipFile(a.old_pc), zipfile.ZipFile(a.old_mg), zipfile.ZipFile(a.pkgman)
    # musegadget ancien et pkgman : leurs fichiers ; la base : pc, musegadget, pkgman, python et vibe (ces deux à la
    # version de l'index, leurs fichiers ceux de l'arbre construit)
    db = os.path.join(ov, "var", "pkg", "db")
    os.makedirs(db)
    for z, name in ((zmg, "musegadget"), (zpk, "pkgman")):
        for n in z.namelist():
            if n != "PKG/manifest.ini" and not n.endswith("/"):
                d = os.path.join(ov, n)
                os.makedirs(os.path.dirname(d), exist_ok=True)
                open(d, "wb").write(z.read(n))
        open(os.path.join(db, name + ".ini"), "w", encoding="utf-8", newline="\n").write(db_ini(z, name))
    open(os.path.join(db, "pc.ini"), "w", encoding="utf-8", newline="\n").write(db_ini(zpc, "pc"))
    idx = configparser.ConfigParser(interpolation=None)
    idx.optionxform = str
    idx.read(os.path.join(a.repo, "index-pc.txt"), encoding="utf-8")
    for n in ("python", "vibe"):
        open(os.path.join(db, n + ".ini"), "w", encoding="utf-8", newline="\n").write(bare_db(n, idx[n]["version"]))
    # le dépôt local : l'index, sa signature, les archives nouvelles
    repo = os.path.join(ov, "repo")
    os.makedirs(os.path.join(repo, "pc"))
    for f in ("index-pc.txt", "index-pc.sig"):
        shutil.copy(os.path.join(a.repo, f), os.path.join(repo, f))
    for n in NEW:
        f = idx[n]["file"]
        shutil.copy(os.path.join(a.repo, f), os.path.join(repo, f))
    os.makedirs(os.path.join(ov, "etc", "pkg"))
    open(os.path.join(ov, "etc", "pkg", "pkg.ini"), "w", encoding="ascii", newline="\n").write(
        "repo  = /repo\nindex = index-pc.txt\nkey   = /etc/pkg/onyx.pub\ncheck = never\n")
    open(os.path.join(ov, "etc", "pkg", "onyx.pub"), "wb").write(zpc.read("etc/pkg/onyx.pub"))
    os.makedirs(os.path.join(ov, "home", "btupd"))
    open(os.path.join(ov, "home", "btupd", "upd.sh"), "w", encoding="utf-8", newline="\n").write(SCRIPT)
    # le système : l'ancien pc publié (noyau, initrd, fichiers), sans ce que l'arbre construit a de plus
    base = os.path.join(W, "base")
    for n in zpc.namelist():
        if n.endswith("/") or n.startswith("PKG/"):
            continue
        if n == "EFI/Korin/korin.efi":
            d = os.path.join(base, "esp", "EFI", "BOOT", "BOOTX64.EFI")
        elif n.startswith("korin/"):
            d = os.path.join(base, "esp", n)
        else:
            d = os.path.join(base, "root", n)
        os.makedirs(os.path.dirname(d), exist_ok=True)
        open(d, "wb").write(zpc.read(n))
    rc = subprocess.call([sys.executable, "-I", PCTEST, "prep", "--no-tests", "--base", os.path.join(base, "root"),
                          "--esp", os.path.join(base, "esp"), "--overlay", ov,
                          "--remove", "bin/btdev", "--remove", "etc/drivers.d", "--remove", "lib/firmware/intel",
                          "--service", "/bin/bash /home/btupd/upd.sh"])
    if rc:
        return rc
    try:
        os.remove(os.path.join(ROOT, "build", "pc", "pytest", "ovmf_vars.fd"))
    except OSError:
        pass
    # trois démarrages sur le disque écrit (--persist ; QEMU s'arrête à chaque redémarrage : -no-reboot) : le 1er
    # finit par le redémarrage du script (la connexion telnet tombe), au 2e init2 commite pc et redémarre aussitôt
    # (pas de telnet), le 3e montre l'état
    wait = "@600 for i in {1..280}; do [ -f /home/btupd/%s ] && break; sleep 2; done; ls -la /home/btupd"
    for k, run in enumerate((["--persist", "--boot", "120", "run", wait % "etape1", "@120 sleep 100"],
                             ["--persist", "--boot", "60", "run", "true"],
                             ["--persist", "--boot", "120", "run", wait % "fin"])):
        print("=== démarrage %d" % (k + 1), flush=True)
        if os.name == "nt" and not os.path.isfile(r"C:\Program Files\qemu\qemu-system-x86_64.exe"):
            sh = ('for f in /home/*/korin-cloud/env.sh; do [ -f "$f" ] && . "$f"; done; '
                  'exec python3 -I tools/python/pctest.py "$@"')
            rc = subprocess.call(["wsl", "-u", "root", "--cd", ROOT, "--exec", "sh", "-c", sh, "sh",
                                  "--qemu=-accel kvm"] + run)
        else:
            rc = subprocess.call([sys.executable, "-I", PCTEST] + run)
        dl = os.path.join(ROOT, "build", "pc", "pytest", "debug.log")
        if os.path.isfile(dl):
            shutil.copy(dl, os.path.join(W, "boot%d.log" % (k + 1)))
    if not a.keep:
        for f in ("disk.img",):
            try:
                os.remove(os.path.join(ROOT, "build", "pc", "pytest", f))
            except OSError:
                pass
        shutil.rmtree(os.path.join(ROOT, "build", "pc", "pytest", "root"), ignore_errors=True)
        shutil.rmtree(W, ignore_errors=True)
    return rc


if __name__ == "__main__":
    sys.exit(main())
