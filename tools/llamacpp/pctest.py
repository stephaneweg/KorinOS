"""pctest : llama.cpp et VkKit (anv, NVK) sur Korin PC x86-64 sous QEMU q35 (tools/llamacpp/README.md, « Vulkan »).
Reprend tools/blender/pctest.py (disque d'essai, telnet, le lancement de tools/python/pctest.py), dans
~/korin-llamacpp/pctest.

  python3 -I tools/llamacpp/pctest.py prep [--mb 1200] [--model FICHIER.gguf]
      l'arbre d'essai ~/korin-llamacpp/pctest/root : une COPIE de build/pc/sysroot (jamais modifiée) sans /devtools,
      avec dans /bin : llama-server, llama-cli, llama-bench, test-backend-ops (build/pc/llamacpp/tree), vktest (lié
      au kit), vktestanv et nvktest (anv et NVK liés en statique, avec symboles), nvgpufake (le faux service
      nvgpu) ; dans /lib : vkkit.so et vkkitnv.so de build/pc/mesa ; le modèle dans /home/llama ; telnetd et le mot
      de passe d'essai « essai » ; puis le disque ~/korin-llamacpp/pctest/disk.img. --godot : l'éditeur de Godot ;
      --app DOSSIER.app : une app de plus dans /apps (Jet construit, par exemple) ; --home DOSSIER : /home/<nom>
  python3 -I tools/llamacpp/pctest.py run [--smp 4] [--mem 6G] "vktest --all --dry" "llama-cli --list-devices" ...
      démarre QEMU (l'image en snapshot), lance les commandes par telnet, affiche leur sortie et leur code

À lancer dans WSL (fasm pour Linux, OVMF avec le shell UEFI : docs/agents/CLOUD.md) ; QEMU n'a pas de GPU : anv et
NVK à blanc (KORIN_VK_DRY=1, NVK_KORIN_DRY=1) ou NVK par le faux service (nvgpufake /bin/PROGRAMME), qui exécute
les copies mais pas les shaders.
"""
import argparse
import importlib.util
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PC = os.path.join(ROOT, "build", "pc")
W = os.path.join(os.environ.get("KORIN_LLAMA", os.path.expanduser("~/korin-llamacpp")), "pctest")
TROOT = os.path.join(W, "root")
IMG = os.path.join(W, "disk.img")
MESA = os.path.expanduser("~/armpi-mesa/out-x86_64")


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def put(src, dst, mode=0o755):
    if not os.path.isfile(src):
        print("absent (passé) :", src)
        return
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copy(src, dst)
    os.chmod(dst, mode)


def prep(a):
    if not os.path.isdir(os.path.join(PC, "sysroot")):
        raise SystemExit("absent : build/pc/sysroot (sh tools/pc/build.sh puis sh tools/pc/sysroot.sh)")
    shutil.rmtree(TROOT, ignore_errors=True)
    os.makedirs(W, exist_ok=True)
    sysroot = os.path.join(PC, "sysroot")
    shutil.copytree(sysroot, TROOT,
                    ignore=lambda d, names: ["devtools"] if os.path.samefile(d, sysroot) else [])
    b = os.path.join(TROOT, "bin")
    tree = os.path.join(PC, "llamacpp", "tree", "bin")
    for p in ("llama-run", "llama-server", "llama-cli", "llama-bench", "test-backend-ops"):
        put(os.path.join(tree, p), os.path.join(b, p))
    sd = os.path.join(PC, "mesa", "sdroot")
    put(os.path.join(sd, "lib", "vkkit.so"), os.path.join(TROOT, "lib", "vkkit.so"), 0o644)
    put(os.path.join(sd, "lib", "vkkitnv.so"), os.path.join(TROOT, "lib", "vkkitnv.so"), 0o644)
    put(os.path.join(sd, "bin", "vktest"), os.path.join(b, "vktest"))
    put(os.path.join(MESA, "anv", "vktest"), os.path.join(b, "vktestanv"))
    put(os.path.join(MESA, "nvk", "vktest"), os.path.join(b, "nvktest"))
    put(os.path.join(MESA, "nvk", "nvgpufake"), os.path.join(b, "nvgpufake"))
    if a.godot:  # (l'editeur de Godot, build/pc/godot/sdroot : Forward+ sur la NVIDIA du faux service)
        g = os.path.join(PC, "godot", "sdroot", "apps", "godot.app")
        shutil.copytree(g, os.path.join(TROOT, "apps", "godot.app"), dirs_exist_ok=True)
    for d in a.app:  # (prep --app DOSSIER.app : une app de plus dans /apps ; Jet, par exemple)
        shutil.copytree(d, os.path.join(TROOT, "apps", os.path.basename(d.rstrip("/"))), dirs_exist_ok=True)
    for d in a.home:  # (prep --home DOSSIER : des fichiers d'essai dans /home/<nom>)
        shutil.copytree(d, os.path.join(TROOT, "home", os.path.basename(d.rstrip("/"))), dirs_exist_ok=True)
    if a.model:
        put(os.path.expanduser(a.model), os.path.join(TROOT, "home", "llama", os.path.basename(a.model)), 0o644)
    etc = os.path.join(TROOT, "etc")
    open(os.path.join(etc, "remote.txt"), "w", encoding="ascii").write("password = essai\n")
    sv = os.path.join(etc, "services.txt")
    s = open(sv, encoding="utf-8").read()
    if "/sys/svc/telnetd" not in s:
        s += "# essais de tools/llamacpp/pctest.py : telnet\n/sys/svc/telnetd\n"
        open(sv, "w", encoding="utf-8", newline="\n").write(s)
    subprocess.check_call([sys.executable, "-I", os.path.join(ROOT, "tools", "pc", "mkkorindisk.py"), IMG,
                           "--layout", "zbook", "--korin-mb", str(a.mb), "--sysroot", TROOT,
                           "--cfg", "default = korin\ntimeout = 0"])
    print(IMG, os.path.getsize(IMG))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mode", choices=["prep", "run"])
    ap.add_argument("cmd", nargs="*")
    ap.add_argument("--mb", type=int, default=1200)
    ap.add_argument("--model", default="")
    ap.add_argument("--godot", action="store_true", help="l'editeur de Godot dans /apps/godot.app")
    ap.add_argument("--app", action="append", default=[], help="une app de plus dans /apps (dossier .app)")
    ap.add_argument("--home", action="append", default=[], help="un dossier d'essai de plus dans /home")
    ap.add_argument("--port", type=int, default=2397)
    ap.add_argument("--hostfwd", action="append", default=[])
    ap.add_argument("--smp", type=int, default=4)
    ap.add_argument("--mem", default="6G")
    ap.add_argument("--boot", type=float, default=90)
    ap.add_argument("--shot", default="")
    ap.add_argument("--qemu", default="")
    a = ap.parse_args()
    if a.mode == "prep":
        prep(a)
        return
    pt = load("pctest", os.path.join(ROOT, "tools", "python", "pctest.py"))
    pt.W, pt.TROOT, pt.IMG = W, TROOT, IMG
    sys.exit(pt.run(a))


if __name__ == "__main__":
    main()
