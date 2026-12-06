#!/usr/bin/env python3
"""pkgtest.py -- l'installation propre du paquet cortex sous QEMU PC (docs/etude/SECOND-CERVEAU.md §14, étape 9).

    python3 -I tools/cortex/pkgtest.py [--keep]

Il faut : ARCH=x86_64 bash tools/cortex/build.sh (le paquet dans build/pc/apps/sdroot), ARCH=x86_64 sh
tools/pkg/build.sh (bin/pkg), . ~/korin-cloud/env.sh (le disque d'essai), rien d'autre qui construise pendant l'essai.

Le paquet est fait comme pour la publication (mkrepo.py, la section [cortex] de packages-pc.ini, versions.ini), dans
un dépôt d'essai (un dossier) signé par une clé jetable, jamais celle des cartes : le disque d'essai la prend pour
/etc/pkg/onyx.pub. Le disque est le système du PC sans Cortex, avec sa base des paquets (mkrepo.py --db-only : le
paquet pc y est, à sa version). Sous QEMU : pkg add cortex (le besoin pc >= … satisfait), les fichiers posés, la
commande (dossiers, une proposition, À relire), l'app (elle se lance), /etc/cortex/mcp.json, puis pkg delete cortex :
les fichiers retirés, la mémoire de l'utilisateur gardée.
Sortie : « pkgtest : RÉUSSI » ou les échecs.
"""
import argparse
import configparser
import hashlib
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SD = os.path.join(ROOT, "build", "pc", "apps", "sdroot")
FILES = ("apps/cortex.app/main", "apps/cortex.app/app.txt", "apps/cortex.app/SKILL.md", "apps/cortex.app/icon.rgba",
         "bin/cortex", "etc/cortex/mcp.json")


def section(ini, name):
    """La section [name] du ini des paquets, seule, dans un ini d'essai."""
    cfg = configparser.ConfigParser(interpolation=None, comment_prefixes=("#", ";"), inline_comment_prefixes=(";",))
    cfg.optionxform = str
    cfg.read(ini, encoding="utf-8")
    # (sans needs : le dépôt d'essai n'a que ce paquet ; mkrepo.py saute un paquet dont le besoin n'y est pas. Le
    # besoin pc >= … se vérifie à la publication, contre l'index publié : pub.py, checkrepo.py)
    return f"[{name}]\n" + "".join(f"{k} = {v}\n" for k, v in cfg[name].items() if k != "needs")


def keypair(work):
    from cryptography.hazmat.primitives import serialization
    from cryptography.hazmat.primitives.asymmetric import ec
    key = ec.generate_private_key(ec.SECP256R1())
    pem = os.path.join(work, "essai.pem")
    with open(pem, "wb") as f:
        f.write(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    pub = key.public_key().public_bytes(serialization.Encoding.PEM, serialization.PublicFormat.SubjectPublicKeyInfo)
    return pem, pub.decode()


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--keep", action="store_true")
    a = p.parse_args()
    for f in FILES:
        if not os.path.exists(os.path.join(SD, f)):
            sys.exit(f"pkgtest : {f} manque dans build/pc/apps/sdroot (ARCH=x86_64 bash tools/cortex/build.sh)")
    if not os.path.exists(os.path.join(SD, "bin", "pkg")):
        sys.exit("pkgtest : bin/pkg manque (ARCH=x86_64 sh tools/pkg/build.sh)")
    work = os.path.join(ROOT, "build", "pc", "cortex", "pkgtest")
    shutil.rmtree(work, ignore_errors=True)
    # la carte du paquet : ses fichiers seuls
    sd = os.path.join(work, "sd")
    for f in FILES:
        os.makedirs(os.path.dirname(os.path.join(sd, f)), exist_ok=True)
        shutil.copy(os.path.join(SD, f), os.path.join(sd, f))
    ini = os.path.join(work, "packages.ini")
    with open(ini, "w", encoding="utf-8") as f:
        f.write(section(os.path.join(ROOT, "tools", "pkg", "packages-pc.ini"), "cortex"))
    pem, pub = keypair(work)
    repo = os.path.join(work, "tree", "repo")
    env = dict(os.environ, ARCH="x86_64")
    mk = os.path.join(ROOT, "tools", "pkg", "mkrepo.py")
    r = subprocess.run([sys.executable, "-I", mk, "--out", repo, "--key", pem, "--sd", sd, "--ini", ini,
                        "--release-dir", os.path.join(work, "release")], env=env, capture_output=True, text=True)
    print(r.stdout.strip(), r.stderr.strip())
    if r.returncode != 0 or not os.path.exists(os.path.join(repo, "index.txt")):
        sys.exit("pkgtest : mkrepo.py a échoué")
    index = open(os.path.join(repo, "index.txt"), encoding="utf-8").read()
    print(index[index.find("[cortex]"):][:900])
    # la base du système (le paquet pc et les autres de l'arbre, sans Cortex)
    r = subprocess.run([sys.executable, "-I", mk, "--db-only"], env=env, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit("pkgtest : mkrepo.py --db-only : " + r.stderr[-800:])
    tree = os.path.join(work, "tree")
    os.makedirs(os.path.join(tree, "etc", "pkg"))
    with open(os.path.join(tree, "etc", "pkg", "onyx.pub"), "w") as f:
        f.write(pub)
    with open(os.path.join(tree, "etc", "pkg", "pkg.ini"), "w") as f:
        f.write("repo  = /repo\nkey   = /etc/pkg/onyx.pub\ncheck = never\n")
    # le compte user a le mot de passe d'essai « essai » (sudo en exige un ; comme tools/imgmount/pctest.py), et la
    # session s'ouvre seule
    salt = os.urandom(16)
    h = hashlib.pbkdf2_hmac("sha256", b"essai", salt, 600000)
    with open(os.path.join(tree, "etc", "shadow.ini"), "w", encoding="ascii") as f:
        f.write("[shadow]\nuser = pbkdf2-sha256$600000$%s$%s\n" % (salt.hex(), h.hex()))
    si = open(os.path.join(ROOT, "build", "pc", "sysroot", "etc", "system.ini"), encoding="utf-8").read()
    if not any(l.strip().startswith("autologin") for l in si.splitlines()):
        si = si.rstrip("\n") + "\nautologin = user\n"
    with open(os.path.join(tree, "etc", "system.ini"), "w", encoding="utf-8", newline="\n") as f:
        f.write(si)
    # (le mot de passe, puis « ne pas retenir » : l'entrée de sudo ; ONLY sépare ses commandes par « | »)
    with open(os.path.join(tree, "essai-sudo.txt"), "w") as f:
        f.write("essai\nn\n")
    with open(os.path.join(tree, "essai-note.txt"), "w") as f:
        f.write("Le paquet de Cortex marche.\n")
    sudo = "sudo"
    pw = " < /essai-sudo.txt"
    only = [
        "sleep:10",
        "@60 pkg list cortex; echo rc=$?",
        f"@600 {sudo} pkg add cortex{pw}; echo add=$?",
        "@60 pkg list cortex",
        "@60 ls /apps/cortex.app; ls /bin/cortex; cat /etc/cortex/mcp.json",
        "@120 cortex folders; echo folders=$?",
        "@120 cortex propose --title 'Essai du paquet' --tag essai --user < /essai-note.txt; echo propose=$?",
        "@120 cortex review; echo review=$?",
        # l'app se lance (ses bibliothèques, ses fichiers) : --drive sans agent connu répond et s'arrête (son interface
        # est essayée par tools/cortex/pctest.py)
        "@300 /apps/cortex.app/main --drive inconnu /tmp; echo drive=$?",
        f"@300 {sudo} pkg delete cortex{pw}; echo delete=$?",
        "@60 ls /apps/cortex.app /bin/cortex /etc/cortex 2>&1; echo after=$?; ls /home/memory/inbox",
    ]
    env = dict(os.environ, MEM="3G", EXTRA_MB="200", TREE=tree, ONLY="|".join(only), TELNET_USER="user",
               EXTRA_BIN=os.path.join(SD, "bin", "pkg") + " build/pc/bash/bash")
    r = subprocess.run(["sh", "tools/linux/exectest/run.sh"], cwd=ROOT, env=env, timeout=5400, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"pkgtest : le disque d'essai (code {r.returncode}) : {r.stderr[-1500:]}")
    with open(os.path.join(ROOT, "build", "pc", "linux", "exectest", "run", "run.txt"), encoding="utf-8", errors="replace") as f:
        out = f.read()
    print("\n".join(l for l in out.splitlines() if not l.startswith("korin:"))[-6000:])
    fails = []
    for what, s in (("installé", "add=0"), ("la commande", "folders=0"), ("proposition", "propose=0"),
                    ("À relire", "Essai du paquet"), ("l'app se lance", "agent inconnu"), ("l'app s'arrête", "drive=1"), ("mcp.json", '"command": "/bin/cortex"'),
                    ("retiré", "delete=0")):
        if s not in out:
            fails.append(f"{what} : {s!r} absent")
    tail = out[out.find("$ ls /apps/cortex.app /bin/cortex /etc/cortex"):]
    if "after=0" in tail:
        fails.append("des fichiers du paquet restent après pkg delete")
    if ".md" not in tail:
        fails.append("la mémoire de l'utilisateur n'est plus là après pkg delete")
    if not a.keep:
        shutil.rmtree(os.path.join(work, "sd"), ignore_errors=True)
    if fails:
        print("pkgtest : ÉCHEC\n  - " + "\n  - ".join(fails))
        sys.exit(1)
    print("pkgtest : RÉUSSI")


if __name__ == "__main__":
    main()
