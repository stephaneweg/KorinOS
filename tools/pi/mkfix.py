"""Réparation d'un Pi sans réseau (docs/RESEAU.md, 20/12/2026) : des modules de démarrage qui font recopier par
init des fichiers de / (ext4, que Windows n'écrit pas) depuis /boot (FAT32).

Usage : python3 -I tools/pi/mkfix.py SORTIE /chemin=fichier [/chemin=fichier...]

Écrit dans SORTIE : fix.txt.mod (la liste lue par init : « module /chemin ») et un module par fichier
(fixN.mod, nommé « fixN » dans l'initrd). À copier à la racine de /boot, avec un init.mod qui connaît fix.txt, et à
ajouter à la ligne « initramfs » de config.txt (16 modules au plus). init les applique une fois (/etc/bootfix.done).
"""
import os
import struct
import sys


def module(name, data):
    nb = name.encode("ascii")
    if len(nb) > 47:
        raise SystemExit("mkfix : nom trop long : " + name)
    head = b"ARMPIMOD" + struct.pack("<Q", 64 + len(data)) + nb + b"\0" * (48 - len(nb))
    return head + data


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    lines, mods = [], []
    for i, a in enumerate(sys.argv[2:]):
        path, _, src = a.partition("=")
        if not path.startswith("/") or not src:
            raise SystemExit("mkfix : /chemin=fichier attendu : " + a)
        name = "fix%d" % i
        with open(src, "rb") as f:
            data = f.read()
        with open(os.path.join(out, name + ".mod"), "wb") as f:
            f.write(module(name, data))
        lines.append("%s %s\n" % (name, path))
        mods.append(name + ".mod")
        print("mkfix : %s -> %s (%d octets)" % (src, path, len(data)))
    with open(os.path.join(out, "fix.txt.mod"), "wb") as f:
        f.write(module("fix.txt", "".join(lines).encode("ascii")))
    print("mkfix : à ajouter à la ligne initramfs de config.txt : ," + ",".join(["fix.txt.mod"] + mods))


main()
