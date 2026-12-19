"""Comparaison de deux cartes du Pi sous QEMU raspi4b (docs/etude/NOYAU-PI-C.md) : les essais des commandes de /bin
(les test.txt de src/bin, tools/bin/mkfixtures.py) tournent au démarrage sur chacune ; leurs sorties sont comparées.
Écrite pour comparer le noyau asm (retiré le 19/12/2026) et le noyau commun en C ; elle sert maintenant à comparer
l'asm et le C d'un service (--svc-c, --overlay, --mods) sur le même noyau, ou deux noyaux C (--ref : un noyau de
référence, gardé d'une construction précédente ; le noyau de --c sinon). Côté « asm » : la carte de build/sdroot
sur le noyau de --ref ; côté « c » : la carte avec --svc-c, --overlay, --mods, sur le noyau de --c.

Usage : python3 -I tools/pi/kernel_compare.py [--ref noyau] [--c build/pi/kernel8.img]
        [--timeout 1500] [--bin dossier] [--script run.sh] [--serial] [--svc-c "sound usbd"] [--usb-full]
        [--overlay dossier] [--mods dossier] [--c-only] [commande...]
--script : ce fichier sert de /bt/run.sh à la place des test.txt (des mesures : tools/pi/bench.sh).
--svc-c : la seconde carte prend ces services en C (build/svc/aarch64, tools/svc/build_c.sh) à la place de ceux de
build/sdroot : l'asm et le C d'un service sur le même noyau.
--usb-full : en plus du clavier, de la tablette et de usb-net, une clé USB (build/pi/cmp/key.img, 8 Mo, FAT32 :
README.TXT et gros.bin de usbtest) et une carte son USB (le son joué : build/pi/cmp/out_asm.wav, out_c.wav).
--overlay : ce dossier est copié sur la seconde carte, par-dessus (des services, des programmes de /sys, des
fichiers de /etc : ceux du PC sur le Pi). --mods : les modules de démarrage de la seconde carte (*.mod, ceux de
build/modules sinon). --c-only : seulement le côté « c », sans comparaison. --session : les essais sous le compte de la session
(startup.txt, uid 1000 : sudo, refus d'écriture) et non en root (services.txt, après l'ouverture de la session).
--serial : un noyau après l'autre (pour les mesures : deux QEMU de 4 cœurs ensemble se prennent le temps de la
machine, des cœurs inactifs ou non selon le noyau faussent les durées).
Avant : la carte de pwsh build.ps1 (build/sdroot, build/modules, boot/config.txt) et le noyau C
(sh tools/pi/kernel.sh). Écrit build/pi/cmp/ : la carte (root, sd.img), uart_asm.log, uart_c.log, out_asm.txt,
out_c.txt, diff.txt. Les deux QEMU tournent ensemble (une carte chacun : snapshot). Durée de chaque noyau :
du lancement de QEMU à la fin des essais (@@BT_FIN). Code de sortie : 0 si les sorties sont les mêmes.
"""
import difflib
import os
import re
import shutil
import subprocess
import sys
import threading
import time

QEMU = os.environ.get("ARMPI_QEMU", "qemu-system-aarch64")


def arg(name, default):
    if name in sys.argv:
        i = sys.argv.index(name)
        v = sys.argv[i + 1]
        del sys.argv[i:i + 2]
        return v
    return default


# lignes des noyaux mêlées à la sortie (process finis, images chargées, journal des droits) : retirées
KERNEL_LINE = re.compile(r"^(\[pid \d+ [^]]*\] |\[process \d+ \(.*\) fini, code |image /|capacités : |droits : )")


def run(kernel, card, modules, uart, timeout, result, extra=()):
    cmd = [QEMU, "-M", "raspi4b", "-kernel", kernel, "-dtb", "firmware/bcm2711-rpi-4-b.dtb",
           "-serial", "file:" + uart, "-display", "none", "-monitor", "none",
           "-drive", "file=%s,if=sd,format=raw,snapshot=on" % card,
           "-device", "usb-kbd", "-device", "usb-tablet",
           "-device", "usb-net,netdev=n0", "-netdev", "user,id=n0",
           "-device", "loader,file=%s,addr=0x02000000,force-raw=on" % modules] + list(extra)
    if os.path.exists(uart):
        os.remove(uart)
    start = time.time()
    p = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    text = ""
    try:
        while time.time() - start < timeout:
            time.sleep(2)
            if p.poll() is not None:
                break
            if os.path.exists(uart):
                text = open(uart, "rb").read().decode("utf-8", errors="replace")
                if "\n@@BT_FIN" in text:
                    break
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
    result["time"] = time.time() - start
    result["done"] = "\n@@BT_FIN" in text
    text = text.replace("\r", "")
    m = re.search(r"\n@@BT_DEBUT\n(.*)\n@@BT_FIN", text, re.S)
    lines = (m.group(1).split("\n") if m else [])
    result["out"] = [l for l in lines if not KERNEL_LINE.match(l)]


def main():
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    os.chdir(root)
    k_c = arg("--c", "build/pi/kernel8.img")
    k_asm = arg("--ref", "") or arg("--asm", "") or k_c
    timeout = float(arg("--timeout", "1500"))
    extra = arg("--bin", "")
    script = arg("--script", "")
    svc_c = arg("--svc-c", "").split()
    overlay = arg("--overlay", "")
    mods_c_dir = arg("--mods", "build/modules")
    c_only = "--c-only" in sys.argv
    if c_only:
        sys.argv.remove("--c-only")
    usb_full = "--usb-full" in sys.argv
    if usb_full:
        sys.argv.remove("--usb-full")
    session = "--session" in sys.argv
    if session:
        sys.argv.remove("--session")
    serial = "--serial" in sys.argv
    if serial:
        sys.argv.remove("--serial")
    names = sys.argv[1:]
    out = "build/pi/cmp"
    card = os.path.join(out, "root")
    shutil.rmtree(card, ignore_errors=True)
    os.makedirs(out, exist_ok=True)
    shutil.copytree("build/sdroot", card)
    # --bin DOSSIER : des programmes de plus pour /bin de la carte d'essai (un bash, un posixtest reconstruits)
    for f in os.listdir(extra) if extra else []:
        if os.path.isfile(os.path.join(extra, f)):
            shutil.copy(os.path.join(extra, f), os.path.join(card, "bin", f))
    subprocess.check_call([sys.executable, "-I", "tools/bin/mkfixtures.py", card] + names)
    if script:
        shutil.copy(script, os.path.join(card, "bt", "run.sh"))
    # les essais en root (system, uid 0) : startup.txt tourne sous le compte de la session (uid 1000 depuis les
    # comptes sur la carte, 08/12/2026), qui n'écrit plus /etc ni la racine ; services.txt tourne en root, mais
    # avant la session : root.sh l'attend (/tmp/session.ini, écrit par /sys/login ; 60 s au plus)
    open(os.path.join(card, "bt", "root.sh"), "w", encoding="utf-8", newline="\n").write(
        "i=0\nwhile [ ! -f /tmp/session.ini ] && [ $i -lt 60 ]; do sleep 1; i=$((i+1)); done\n"
        "bash /bt/boot.sh\nexit 0\n")
    # --session : sous le compte de la session (startup.txt : les essais des comptes, sudo, refus)
    conf = "startup.txt" if session else "services.txt"
    lines = open(os.path.join("build/sdroot/etc", conf), encoding="utf-8").read()
    open(os.path.join(card, "etc", conf), "w", encoding="utf-8", newline="\n").write(
        lines.rstrip("\n") + "\n/bin/bash /bt/root.sh\n")
    def mkdisk(img, root_dir):
        mk = [sys.executable, "-I", "tools/mkdisk.py", img, "--fat32", root_dir]
        if os.path.isdir("build/exfat_root"):
            mk += ["--exfat", "build/exfat_root"]
        subprocess.check_call(mk, stdout=subprocess.DEVNULL)
    img = os.path.join(out, "sd.img")
    mkdisk(img, card)
    img_c = img
    if svc_c or overlay:  # la seconde carte : ces services en C, ce dossier par-dessus
        card_c = os.path.join(out, "root_c")
        shutil.rmtree(card_c, ignore_errors=True)
        shutil.copytree(card, card_c)
        for n in svc_c:
            shutil.copy(os.path.join("build", "svc", "aarch64", n), os.path.join(card_c, "sys", "svc", n))
        if overlay:
            shutil.copytree(overlay, card_c, dirs_exist_ok=True)
        img_c = os.path.join(out, "sd_c.img")
        mkdisk(img_c, card_c)
    # modules de démarrage : la ligne initramfs de boot/config.txt
    def initramfs(path, d):
        for l in open("boot/config.txt", encoding="utf-8"):
            if l.startswith("initramfs "):
                with open(path, "wb") as f:
                    for n in l.split()[1].split(","):
                        f.write(open(os.path.join(d, n), "rb").read())
    mods = os.path.join(out, "initramfs.bin")
    initramfs(mods, os.path.join("build", "modules"))
    mods_c = os.path.join(out, "initramfs_c.bin")
    initramfs(mods_c, mods_c_dir)
    def usb_extra(n):
        if not usb_full:
            return []
        return ["-drive", "if=none,id=key,format=raw,snapshot=on,file=" + key,
                "-device", "usb-storage,drive=key",
                "-device", "usb-audio,audiodev=snd0",
                "-audiodev", "wav,id=snd0,out.frequency=48000,path=" + os.path.join(out, "out_%s.wav" % n)]
    if usb_full:  # la clé : README.TXT et gros.bin (300 000 octets, octet[i] = i*7), comme le test.txt de usbtest
        kd = os.path.join(out, "key")
        shutil.rmtree(kd, ignore_errors=True)
        os.makedirs(kd)
        shutil.copy(os.path.join(card, "bt", "a.txt") if os.path.exists(os.path.join(card, "bt", "a.txt"))
                    else "README.md", os.path.join(kd, "README.TXT"))
        open(os.path.join(kd, "gros.bin"), "wb").write(bytes(i * 7 & 255 for i in range(300000)))
        key = os.path.join(out, "key.img")
        subprocess.check_call([sys.executable, "-I", "tools/mkdisk.py", key, "--fat32", kd, "--taille", "8"],
                              stdout=subprocess.DEVNULL)
    res = {"asm": {}, "c": {}}
    th = [threading.Thread(target=run, args=(k, im, mods if n == "asm" else mods_c, os.path.join(out, "uart_%s.log" % n), timeout, res[n],
                                             usb_extra(n)))
          for n, k, im in (("asm", k_asm, img), ("c", k_c, img_c)) if not (c_only and n == "asm")]
    for t in th:
        t.start()
        if serial:
            t.join()
    for t in th:
        t.join()
    if c_only:
        r = res["c"]
        open(os.path.join(out, "out_c.txt"), "w", encoding="utf-8").write("\n".join(r["out"]) + "\n")
        print("c : %s en %.0f s (%s)" % ("fini" if r["done"] else "PAS FINI", r["time"], os.path.join(out, "out_c.txt")))
        return 0 if r["done"] else 1
    for n in ("asm", "c"):
        open(os.path.join(out, "out_%s.txt" % n), "w", encoding="utf-8").write("\n".join(res[n]["out"]) + "\n")
        print("%-3s : %s en %.0f s, %d essais" % (n, "fini" if res[n]["done"] else "PAS FINI", res[n]["time"],
                                              sum(1 for l in res[n]["out"] if l.startswith("$ "))))
    d = list(difflib.unified_diff(res["asm"]["out"], res["c"]["out"], "asm", "c", lineterm="", n=2))
    open(os.path.join(out, "diff.txt"), "w", encoding="utf-8").write("\n".join(d) + "\n")
    print("différences : %d lignes (%s)" % (sum(1 for l in d if l[:1] in "+-" and l[:3] not in ("+++", "---")),
                                            os.path.join(out, "diff.txt")))
    return 0 if not d and res["asm"]["done"] and res["c"]["done"] else 1


if __name__ == "__main__":
    sys.exit(main())
