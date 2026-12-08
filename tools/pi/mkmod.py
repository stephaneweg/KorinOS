"""Fait un module de démarrage du Pi (src/svc/inc/module.inc, lu par src/kernel/modules.asm et par le noyau en
C, arch/pi/pi_main.c) : en-tête « ARMPIMOD », taille en-tête compris, nom sur 48 octets, puis le contenu.

Usage : python3 -I tools/pi/mkmod.py nom contenu sortie
Un nom en « .tar » est pris par le noyau en C pour l'initrd (une archive ustar).
"""
import struct
import sys


def main():
    if len(sys.argv) != 4:
        print(__doc__)
        return 2
    name, src, out = sys.argv[1:]
    data = open(src, "rb").read()
    raw = name.encode("utf-8")
    if len(raw) > 47:
        print("nom trop long : %s" % name)
        return 1
    hdr = b"ARMPIMOD" + struct.pack("<Q", 64 + len(data)) + raw.ljust(48, b"\0")
    open(out, "wb").write(hdr + data)
    return 0


if __name__ == "__main__":
    sys.exit(main())
