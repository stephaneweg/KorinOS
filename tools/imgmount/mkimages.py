"""mkimages : les images disque d'essai de fatfs (FAT12, FAT16, FAT32, exFAT) et de l'app imgmount (29/11/2026).

  python3 -I tools/imgmount/mkimages.py DOSSIER

Fabrique dans DOSSIER, par mkfs.fat et mtools (paquets dosfstools et mtools de l'hôte) et tools/mkdisk.py (exFAT) :
  floppy144.img   disquette 1,44 Mo, FAT12 sans table, étiquette DISQUETTE, fichiers et dossiers aux noms longs
  floppy720.ima   disquette 720 Ko, FAT12
  floppy288.vfd   disquette 2,88 Mo, FAT12
  fat16.img       32 Mo, FAT16 sans table
  dos.img         40 Mo, table MBR : p1 FAT12 de 4 Mo (type 0x01), p2 FAT16 de 32 Mo (type 0x06)
  gpt.img         80 Mo, table GPT : p1 FAT32 de 70 Mo (« Données de base »)
  exfat.img       16 Mo, table MBR : p1 exFAT (tools/mkdisk.py)
  hybride.iso     8 Mo, comme une ISO hybride : MBR, p1 (0x17) de tout le disque avec un descripteur ISO 9660, p2 EFI (0xEF)
                  en FAT12
  dos3.img        la disquette de 1,44 Mo sans BPB étendu (DOS 3.x) ; sans55aa.img : sans la signature 55 AA
  raw.bin         1 Mo de zéros (aucun système de fichiers)
et manifest.json : pour chaque image, ses partitions (premier secteur, secteurs, type) et les fichiers posés (chemin,
somme SHA-256), que lisent src/svc/fatfs/test/hosttest.py et tools/imgmount/pctest.py.
"""
import hashlib
import json
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import uuid
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ENV = dict(os.environ, MTOOLS_SKIP_CHECK="1", MTOOLS_NO_VFAT="0", LC_ALL="C.UTF-8")

# les fichiers posés : (chemin, contenu) ; les noms longs, les accents et un fichier de plusieurs clusters
def files_for(seed, big=300 * 1024):
    rnd = random.Random(seed)
    return [
        ("Lisez-moi.txt", "Disque d'essai de Korin OS.\nFAT12, FAT16, FAT32.\n".encode()),
        ("AUTOEXEC.BAT", b"@ECHO OFF\r\nPROMPT $P$G\r\n"),
        ("Documents anciens/Un nom de fichier assez long.txt", ("ligne %d\n" * 50 % tuple(range(50))).encode()),
        ("Documents anciens/Été 1994.txt", "Accents : é è à ç ô\n".encode()),
        ("Documents anciens/Sous-dossier/profond.txt", b"tout au fond\n"),
        ("gros.bin", bytes(rnd.getrandbits(8) for _ in range(big))),
    ]


def run(args, **kw):
    subprocess.check_call(args, env=ENV, stdout=subprocess.DEVNULL, **kw)


def populate(img, offset, files):
    """les fichiers dans le FAT de img (au secteur offset) par mtools"""
    spec = "%s@@%d" % (img, offset * 512)
    tmp = tempfile.mkdtemp()
    try:
        made = set()
        for path, data in files:
            parts = path.split("/")
            for i in range(1, len(parts)):
                d = "/".join(parts[:i])
                if d not in made:
                    run(["mmd", "-i", spec, "::" + d])
                    made.add(d)
            src = os.path.join(tmp, "f")
            with open(src, "wb") as f:
                f.write(data)
            run(["mcopy", "-i", spec, src, "::" + path])
    finally:
        shutil.rmtree(tmp)


def mkfat(img, total_kb, bits, offset=0, label=None, extra=()):
    """un FAT de total_kb Ko dans img, au secteur offset (img existe déjà si offset)"""
    args = ["mkfs.fat", "-F", str(bits), "--invariant"]
    if label:
        args += ["-n", label]
    args += list(extra)
    if offset:
        args += ["--offset=%d" % offset, img, str(total_kb)]
    else:
        if os.path.exists(img):
            os.remove(img)
        args += ["-C", img, str(total_kb)]
    run(args)


def mbr(img, parts, size):
    """une table MBR : parts = [(premier, secteurs, type)]"""
    with open(img, "r+b" if os.path.exists(img) else "w+b") as f:
        f.truncate(size)
        f.seek(0)
        s = bytearray(f.read(512))
        for i in range(4):
            s[446 + 16 * i:462 + 16 * i] = bytes(16)
        for i, (first, count, typ) in enumerate(parts):
            e = struct.pack("<B3sB3sII", 0, b"\xfe\xff\xff", typ, b"\xfe\xff\xff", first, count)
            s[446 + 16 * i:462 + 16 * i] = e
        struct.pack_into("<I", s, 440, 0x4B6F7269)  # signature du disque
        s[510:512] = b"\x55\xaa"
        f.seek(0)
        f.write(s)


def gpt(img, parts, size):
    """une table GPT (MBR protecteur, en-tête et 128 entrées, copie à la fin) : parts = [(premier, dernier, nom)]"""
    n_sec = size // 512
    basic = uuid.UUID("EBD0A0A2-B9E5-4433-87C0-68B6B72699C7").bytes_le
    ents = bytearray(128 * 128)
    for i, (first, last, name) in enumerate(parts):
        nm = name.encode("utf-16-le")[:72].ljust(72, b"\0")
        ents[i * 128:(i + 1) * 128] = basic + uuid.uuid4().bytes_le + struct.pack("<QQQ", first, last, 0) + nm
    ecrc = zlib.crc32(ents) & 0xFFFFFFFF

    def header(cur, alt, entries_lba):
        h = bytearray(struct.pack("<8sIIIIQQQQ16sQIII", b"EFI PART", 0x10000, 92, 0, 0, cur, alt, 34, n_sec - 34,
                                  uuid.uuid4().bytes_le, entries_lba, 128, 128, ecrc))
        struct.pack_into("<I", h, 16, zlib.crc32(h) & 0xFFFFFFFF)
        return bytes(h).ljust(512, b"\0")

    with open(img, "r+b" if os.path.exists(img) else "w+b") as f:
        f.truncate(size)
        s = bytearray(512)
        s[446:462] = struct.pack("<B3sB3sII", 0, b"\0\x02\0", 0xEE, b"\xff\xff\xff", 1, min(n_sec - 1, 0xFFFFFFFF))
        s[510:512] = b"\x55\xaa"
        f.seek(0)
        f.write(s)
        f.seek(512)
        f.write(header(1, n_sec - 1, 2))
        f.write(ents)
        f.seek((n_sec - 33) * 512)
        f.write(ents)
        f.write(header(n_sec - 1, 1, n_sec - 33))


def sha(data):
    return hashlib.sha256(data).hexdigest()


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    man = {}

    def record(name, parts, files_by_part):
        man[name] = {"size": os.path.getsize(os.path.join(out, name)),
                     "parts": [{"num": p[0], "first": p[1], "count": p[2], "fs": p[3],
                                "files": {path: sha(d) for path, d in files_by_part.get(p[0], [])}} for p in parts]}

    # disquettes : FAT12 sans table (mkfs.fat choisit la géométrie d'une disquette pour ces tailles)
    for name, kb, label in (("floppy144.img", 1440, "DISQUETTE"), ("floppy720.ima", 720, "D720"),
                            ("floppy288.vfd", 2880, "D288")):
        img = os.path.join(out, name)
        mkfat(img, kb, 12, label=label)
        fl = files_for(kb, big=min(300 * 1024, kb * 1024 // 4))
        populate(img, 0, fl)
        record(name, [(0, 0, kb * 2, "FAT12")], {0: fl})

    img = os.path.join(out, "fat16.img")
    mkfat(img, 32768, 16, label="VIEUXDISQUE")
    fl = files_for(16, big=2 * 1024 * 1024)
    populate(img, 0, fl)
    record("fat16.img", [(0, 0, 65536, "FAT16")], {0: fl})

    # MBR : p1 FAT12 (type 0x01), p2 FAT16 (type 0x06)
    img = os.path.join(out, "dos.img")
    if os.path.exists(img):
        os.remove(img)
    size = 40 * 1024 * 1024
    p1, n1 = 2048, 4 * 2048
    p2, n2 = p1 + n1, 32 * 2048
    mbr(img, [(p1, n1, 0x01), (p2, n2, 0x06)], size)
    mkfat(img, n1 // 2, 12, offset=p1, label="DOS_C")
    mkfat(img, n2 // 2, 16, offset=p2, label="DOS_D")
    f1, f2 = files_for(101, big=200 * 1024), files_for(102, big=1024 * 1024)
    populate(img, p1, f1)
    populate(img, p2, f2)
    record("dos.img", [(1, p1, n1, "FAT12"), (2, p2, n2, "FAT16")], {1: f1, 2: f2})

    # GPT : p1 FAT32
    img = os.path.join(out, "gpt.img")
    if os.path.exists(img):
        os.remove(img)
    size = 80 * 1024 * 1024
    first, count = 2048, 70 * 2048
    gpt(img, [(first, first + count - 1, "Données")], size)
    mkfat(img, count // 2, 32, offset=first, label="GPTFAT32")
    fl = files_for(32, big=3 * 1024 * 1024)
    populate(img, first, fl)
    record("gpt.img", [(1, first, count, "FAT32")], {1: fl})

    # exFAT : tools/mkdisk.py (MBR, une partition exFAT 0x07 au secteur 2048)
    tmp = tempfile.mkdtemp()
    try:
        fl = files_for(64, big=1024 * 1024)
        for path, data in fl:
            p = os.path.join(tmp, *path.split("/"))
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, "wb") as f:
                f.write(data)
        img = os.path.join(out, "exfat.img")
        subprocess.check_call([sys.executable, "-I", os.path.join(ROOT, "tools", "mkdisk.py"), img, "--exfat", tmp,
                               "--taille", "16"], stdout=subprocess.DEVNULL)
        with open(img, "rb") as f:
            s = f.read(512)
        first, count = struct.unpack_from("<II", s, 446 + 8)
        record("exfat.img", [(1, first, count, "exFAT")], {1: fl})
    finally:
        shutil.rmtree(tmp)

    # une ISO hybride (comme isohybrid) : MBR, p1 (0x17) de tout le disque, le descripteur ISO 9660 au secteur 64 ;
    # p2 (0xEF) : la partition EFI, en FAT12
    img = os.path.join(out, "hybride.iso")
    if os.path.exists(img):
        os.remove(img)
    size = 8 * 1024 * 1024
    n_sec = size // 512
    mbr(img, [(0, n_sec, 0x17), (4096, 4096, 0xEF)], size)
    with open(img, "r+b") as f:
        f.seek(446)
        f.write(b"\x80")  # (p1 amorçable, comme isohybrid)
        pvd = bytearray(2048)
        pvd[0:6] = b"\x01CD001"[:6]
        pvd[6] = 1
        pvd[40:72] = b"KORIN_HYBRIDE".ljust(32)
        struct.pack_into("<I", pvd, 80, size // 2048)
        struct.pack_into("<H", pvd, 128, 2048)
        f.seek(64 * 512)
        f.write(pvd)
    mkfat(img, 2048, 12, offset=4096, label="EFIBOOT")
    fl = files_for(77, big=100 * 1024) + [("EFI/BOOT/BOOTX64.EFI", b"MZ" + bytes(1000))]
    populate(img, 4096, fl)
    record("hybride.iso", [(1, 0, n_sec, "ISO 9660"), (2, 4096, 4096, "FAT12")], {2: fl})

    # de vieilles disquettes : sans BPB étendu (DOS 3.x : ni étiquette ni « FAT12 » en 54), et sans 55 AA
    src = os.path.join(out, "floppy144.img")
    with open(src, "rb") as f:
        base = bytearray(f.read())
    old = bytearray(base)
    old[36:62] = bytes(26)
    old[43:54] = b"NO NAME    "  # (fsck.fat lit là une étiquette même sans BPB étendu : la valeur neutre)
    root = (1 + 2 * 9) * 512  # (la racine d'une disquette de 1,44 Mo : après le secteur 0 et deux FAT de 9 secteurs)
    for k in range(224):  # l'étiquette de la racine effacée aussi (fsck.fat veut les deux pareilles)
        e = root + 32 * k
        if old[e + 11] == 0x08 and old[e] not in (0, 0xE5):
            old[e] = 0xE5
    for name, b in (("dos3.img", old), ("sans55aa.img", None)):
        if b is None:
            b = bytearray(base)
            b[510:512] = b"\0\0"
        with open(os.path.join(out, name), "wb") as f:
            f.write(b)
        record(name, [(0, 0, 2880, "FAT12")], {0: files_for(1440, big=300 * 1024)})

    img = os.path.join(out, "raw.bin")
    with open(img, "wb") as f:
        f.truncate(1024 * 1024)
    record("raw.bin", [], {})

    with open(os.path.join(out, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump(man, f, indent=1, ensure_ascii=False)
    for k, v in man.items():
        print("%-14s %9d octets  %s" % (k, v["size"], ", ".join("p%d %s" % (p["num"], p["fs"]) for p in v["parts"])))


if __name__ == "__main__":
    main()
