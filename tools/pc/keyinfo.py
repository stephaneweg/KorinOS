"""keyinfo.py : la fiche signée de la clé d'installation du PC, que lit l'installateur de Windows (KorinInstaller,
src/windows/piinstaller/src/pckey.rs) pour la télécharger et l'écrire sur une clé USB.

    python -I tools/pc/keyinfo.py ZIP --url URL [--key CLE.pem] [--out packages/pc]

ZIP : le zip publié dans la Release « packages » (KorinInstallKey-pc-<version>.zip : <dossier>/installkey.img,
installkey.ps1, LISEZMOI.txt) ; URL : son adresse. Écrit OUT/installkey.txt (version, adresse, taille et SHA-256 du
zip, puis le nom, la taille et le SHA-256 de l'image qu'il contient) et OUT/installkey.sig (ECDSA P-256 sur SHA-256,
la clé des paquets, comme index.sig ; clé : --key, ONYX_PKG_KEY_FILE, sinon OnyxPkgKey ou ONYX_PKG_KEY en PEM).
"""
import argparse
import hashlib
import os
import re
import sys
import tempfile
import textwrap
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tools", "pkg"))
import mkrepo  # noqa: E402


def sha_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def key_file(given):
    """la clé privée : un fichier, ou la variable d'environnement remise en PEM dans un fichier temporaire (600)"""
    if given:
        return given, None
    if os.environ.get("ONYX_PKG_KEY_FILE") and os.path.isfile(os.environ["ONYX_PKG_KEY_FILE"]):
        return os.environ["ONYX_PKG_KEY_FILE"], None
    v = os.environ.get("OnyxPkgKey") or os.environ.get("ONYX_PKG_KEY") or ""
    m = re.search(r"-+BEGIN ([A-Z ]+?)-+\s*(.*?)\s*-+END", v, re.S)
    if not m:
        sys.exit("keyinfo : pas de clé (--key, ONYX_PKG_KEY_FILE, OnyxPkgKey ou ONYX_PKG_KEY)")
    fd, path = tempfile.mkstemp()
    os.chmod(path, 0o600)
    b = re.sub(r"\s", "", m.group(2))
    with os.fdopen(fd, "w") as f:
        f.write("-----BEGIN %s-----\n%s\n-----END %s-----\n" % (m.group(1), "\n".join(textwrap.wrap(b, 64)), m.group(1)))
    return path, path


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("zip")
    ap.add_argument("--url", required=True)
    ap.add_argument("--key")
    ap.add_argument("--out", default=os.path.join(ROOT, "packages", "pc"))
    a = ap.parse_args()
    m = re.match(r"KorinInstallKey-pc-(.+)\.zip$", os.path.basename(a.zip))
    if not m:
        sys.exit("keyinfo : le zip s'appelle KorinInstallKey-pc-<version>.zip")
    z = zipfile.ZipFile(a.zip)
    imgs = [i for i in z.infolist() if i.filename.endswith("/installkey.img") or i.filename == "installkey.img"]
    if len(imgs) != 1:
        sys.exit("keyinfo : il faut une seule installkey.img dans le zip")
    img = imgs[0]
    h = hashlib.sha256()
    with z.open(img) as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    text = ("# la clé d'installation du PC (tools/pc/keyinfo.py) : lue et vérifiée par KorinInstaller\n"
            "[installkey]\nversion = %s\nfile = %s\nsize = %d\nsha256 = %s\nimage = %s\nimage_size = %d\nimage_sha256 = %s\n"
            % (m.group(1), a.url, os.path.getsize(a.zip), sha_file(a.zip), img.filename, img.file_size, h.hexdigest()))
    data = text.encode("utf-8")
    kf, tmp = key_file(a.key)
    try:
        sig = mkrepo.sign(data, kf)
    finally:
        if tmp:
            os.remove(tmp)
    os.makedirs(a.out, exist_ok=True)
    with open(os.path.join(a.out, "installkey.txt"), "wb") as f:
        f.write(data)
    with open(os.path.join(a.out, "installkey.sig"), "w", newline="\n") as f:
        f.write(sig + "\n")
    print("keyinfo : %s (image %s, %d octets) -> %s" % (os.path.basename(a.zip), img.filename, img.file_size, a.out))


if __name__ == "__main__":
    main()
