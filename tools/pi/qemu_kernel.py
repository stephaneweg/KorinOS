"""Essai du noyau commun en C du Pi sous QEMU raspi4b (docs/etude/NOYAU-PI-C.md).

Usage : python3 -I tools/pi/qemu_kernel.py [--kernel build/pi/kernel8.img] [--wait 6]
        [--type "commande"]... [--after 3] [--modules a.mod,b.mod] [--sd image (avec clavier, tablette et réseau USB)]
        [--shot build/pi/screen.png] [--log build/pi/uart.log] [--until texte] [--timeout 60]
La console série (UART PL011) est lue et affichée ; chaque --type est tapé au moniteur du
noyau (build d'essai : KORIN_TEST=1 sh tools/pi/kernel.sh), --wait secondes après le
démarrage, puis --after secondes entre deux commandes. --until : s'arrête dès que le texte
paraît sur l'UART (sinon au bout de --timeout). Les modules sont mis bout à bout à
0x02000000, comme la ligne « initramfs » de config.txt (build/pi/initrd.mod : les programmes
d'essai, « run ktest », « urun ptest »…). QEMU raspi4b a toujours 4 cœurs. Code de sortie : 0, ou 1 si
--until n'est pas venu ou si une exception du noyau paraît.
"""
import codecs
import json
import os
import socket
import subprocess
import sys
import threading
import time

QEMU = os.environ.get("ARMPI_QEMU", "qemu-system-aarch64")


def args_all(name):
    out = []
    for i, a in enumerate(sys.argv):
        if a == name and i + 1 < len(sys.argv):
            out.append(sys.argv[i + 1])
    return out


def arg(name, default):
    v = args_all(name)
    return v[-1] if v else default


def main():
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    os.chdir(root)
    kernel = arg("--kernel", "build/pi/kernel8.img")
    wait = float(arg("--wait", "6"))
    after = float(arg("--after", "3"))
    shot = arg("--shot", "")
    log = arg("--log", "build/pi/uart.log")
    until = arg("--until", "")
    timeout = float(arg("--timeout", "60"))
    port = 47000 + os.getpid() % 1000
    cmd = [QEMU, "-M", "raspi4b", "-kernel", kernel, "-dtb", "firmware/bcm2711-rpi-4-b.dtb",
           "-serial", "stdio", "-display", "none", "-monitor", "none",
           "-qmp", "tcp:127.0.0.1:%d,server=on,wait=off" % port]
    mods = arg("--modules", "")
    if mods:
        blob = b"".join(open(m, "rb").read() for m in mods.split(","))
        ini = os.path.join(os.path.dirname(log) or ".", "initramfs.bin")
        open(ini, "wb").write(blob)
        cmd += ["-device", "loader,file=%s,addr=0x02000000,force-raw=on" % ini]
    sd = arg("--sd", "")
    if sd: # (le vrai système : les périphériques USB de tools/ci/boot_test.py)
        cmd += ["-drive", "file=%s,if=sd,format=raw,snapshot=on" % sd,
                "-device", "usb-kbd", "-device", "usb-tablet",
                "-device", "usb-net,netdev=n0", "-netdev", "user,id=n0"]
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    text = bytearray()

    def reader():
        dec = codecs.getincrementaldecoder("utf-8")(errors="replace")
        while True:
            b = p.stdout.read1(4096) if hasattr(p.stdout, "read1") else p.stdout.read(1)
            if not b:
                return
            text.extend(b)
            sys.stdout.write(dec.decode(b))
            sys.stdout.flush()

    threading.Thread(target=reader, daemon=True).start()
    start = time.time()
    ok = True
    try:
        time.sleep(wait)
        for c in args_all("--type"):
            for ch in c + "\r":
                p.stdin.write(ch.encode("latin-1"))
                p.stdin.flush()
                time.sleep(0.02)
            time.sleep(after)
        if until:
            while until.encode() not in text and time.time() - start < timeout:
                time.sleep(0.5)
            ok = until.encode() in text
        if shot:
            s = socket.create_connection(("127.0.0.1", port))
            f = s.makefile("rw")
            f.readline()
            for c in ({"execute": "qmp_capabilities"},
                      {"execute": "screendump", "arguments": {"filename": os.path.abspath(shot), "format": "png"}}):
                f.write(json.dumps(c) + "\n")
                f.flush()
                f.readline()
            time.sleep(0.5)
    finally:
        p.kill()
        p.wait()
    os.makedirs(os.path.dirname(log) or ".", exist_ok=True)
    open(log, "wb").write(bytes(text))
    t = bytes(text).decode("utf-8", errors="replace")
    if "Exception du noyau" in t or "Exception inattendue" in t:
        ok = False
    print("\n---- %s (%.1f s)" % ("correct" if ok else "ECHEC", time.time() - start))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
