"""pctest : l'app Cortex sur Korin PC sous QEMU q35 (étape 6 de docs/etude/SECOND-CERVEAU.md §14), avec la mémoire
de démonstration (tools/cortex/demo.py). Le montage et la boucle sont ceux de tools/craft/pctest.py.

  python3 -I tools/cortex/pctest.py prep [--mb 900] [--quick]
      build/pc/cortextest/root : une COPIE de build/pc/sysroot (sans /devtools), cortex.app
      (build/pc/apps/sdroot/apps, ARCH=x86_64 bash tools/cortex/build.sh), la commande cortex dans /bin, la mémoire de
      démonstration dans HOME:/ (memory : « perso », un dépôt git ; equipe : en lecture seule ; cortex/config.toml),
      telnetd ; puis le disque build/pc/cortextest/disk.img. THEME=onyx : le bureau en Onyx Noir (etc/theme.txt)
  python3 -I tools/cortex/pctest.py run [--port 2399] ... "commande" | spawn:CMD | shot:NOM | sleep:S | click:X,Y | key:K | type:T
      comme tools/craft/pctest.py run (captures : build/pc/cortextest/NOM.png). Clics : --qemu "-device usb-tablet,bus=xhci.0"
      (écran de 1280×800). Exemple :
      python3 -I tools/cortex/pctest.py run --qemu "-device usb-tablet,bus=xhci.0" "spawn:/apps/cortex.app/main" sleep:40 shot:accueil
  python3 -I tools/cortex/pctest.py compare QEMU.png HOTE.png [DIFF.png]
      une capture de QEMU contre celle de l'hôte (cortex-app --shot HOTE.png --size 1264x754 --desktop givre|onyx
      --frame system : la taille du contenu de la fenêtre sous Korin, à (12, 42) de l'écran de 1280×800) : la part
      des pixels identiques à 8 près, et l'image des différences. Ce qui diffère toujours : les 112 px libres de la
      bande (et les boutons d'Elegant), le pointeur, la barre de défilement qu'egui montre au survol.
Effacer build/pc/cortextest après l'essai (l'image fait près d'un Go).
"""
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PC = os.path.join(ROOT, "build", "pc")
W = os.path.join(PC, "cortextest")


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def compare(qemu, host, diff=None):
    from PIL import Image, ImageChops
    b = Image.open(host).convert("RGB")
    a = Image.open(qemu).convert("RGB").crop((12, 42, 12 + b.width, 42 + b.height))
    d = ImageChops.difference(a, b).convert("L")
    hist = d.histogram()
    same = sum(hist[:9]) / (b.width * b.height)
    print("%s : %.2f %% des pixels identiques (à 8 près)" % (os.path.basename(qemu), 100 * same))
    if diff:
        d.point(lambda v: min(255, v * 4)).save(diff)
    return 0


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "compare":
        return compare(*sys.argv[2:5])
    craft = load("craftpctest", os.path.join(ROOT, "tools", "craft", "pctest.py"))
    craft.W, craft.TROOT, craft.IMG = W, os.path.join(W, "root"), os.path.join(W, "disk.img")
    # (les apps de craft.overlay : celles de build/pc/cortextest/stage/apps, seulement cortex.app)
    stage = os.path.join(W, "stage")
    craft.CRAFT = stage
    overlay = craft.overlay

    def cortex_overlay(a):
        app = os.path.join(PC, "apps", "sdroot", "apps", "cortex.app")
        if not os.path.isfile(os.path.join(app, "main")):
            raise SystemExit("absent : build/pc/apps/sdroot/apps/cortex.app (ARCH=x86_64 bash tools/cortex/build.sh)")
        if os.path.isdir(stage):
            shutil.rmtree(stage)
        os.makedirs(os.path.join(stage, "apps"))
        shutil.copytree(app, os.path.join(stage, "apps", "cortex.app"))
        troot = craft.TROOT
        cli = os.path.join(PC, "rust", "tests", "cortex")
        if os.path.isfile(cli):
            shutil.copy(cli, os.path.join(troot, "bin", "cortex"))
        # la mémoire de démonstration, faite sur cette machine puis mise dans HOME:/ (les chemins du réglage
        # deviennent ceux de Korin ; l'index se fait au premier lancement)
        home = os.path.join(troot, "home")
        with tempfile.TemporaryDirectory() as t:
            subprocess.check_call([sys.executable, "-I", os.path.join(ROOT, "tools", "cortex", "demo.py"), t])
            for src, dst in (("memory", "memory"), ("equipe", "equipe")):
                d = os.path.join(home, dst)
                if os.path.isdir(d):
                    shutil.rmtree(d)
                shutil.copytree(os.path.join(t, src), d)
            cfg = open(os.path.join(t, "home", "config.toml"), encoding="utf-8").read()
            cfg = cfg.replace(f'"{os.path.join(t, "memory")}"', '"HOME:/memory"').replace(f'"{os.path.join(t, "equipe")}"', '"HOME:/equipe"')
            assert "HOME:/memory" in cfg and "HOME:/equipe" in cfg, cfg
            d = os.path.join(home, "cortex")
            if os.path.isdir(d):
                shutil.rmtree(d)
            os.makedirs(d)
            open(os.path.join(d, "config.toml"), "w", encoding="utf-8", newline="\n").write(cfg)
        th = os.path.join(troot, "etc", "theme.txt")
        txt = open(th, encoding="utf-8").read()
        lines = [l for l in txt.splitlines() if not l.startswith("theme ")]
        lines.append("theme    = " + ("Onyx Noir" if os.environ.get("THEME") == "onyx" else "Givre"))
        open(th, "w", encoding="utf-8", newline="\n").write("\n".join(lines) + "\n")
        overlay(a)

    craft.overlay = cortex_overlay
    sys.argv[0] = "cortex/pctest.py"
    return craft.main()


if __name__ == "__main__":
    sys.exit(main())
