"""pi-package : ce qu'il faut pour essayer sur le Pi, dans build/mesa/pi/, avec les CRC a verifier (docs/MESA.md).
    python -I tools/mesa/pi-package.py          (depuis la racine du worktree)
"""
import os
import shutil
import zlib

o = "build/mesa/pi"
shutil.rmtree(o, ignore_errors=True)
# le noyau de la carte (800 x 600, le PocketTerm) : le noyau commun en C de build/pi/card (wsl sh tools/pi/kernel.sh)
for src, dst in (("build/pi/card/kernel8.img", "kernel8.img"), ("build/mesa/v3d.elf", "sys/svc/v3d"),
                 ("build/mesa/sdroot/bin/gltest", "bin/gltest"), ("build/mesa/sdroot/bin/gltri", "bin/gltri"),
                 ("build/mesa/sdroot/bin/skgltest", "bin/skgltest")):
    p = os.path.join(o, dst)
    os.makedirs(os.path.dirname(p) or o, exist_ok=True)
    shutil.copy(src, p)
    d = open(src, "rb").read()
    print("%08X %9d %s" % (zlib.crc32(d), len(d), dst))
