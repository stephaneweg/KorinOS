#!/usr/bin/env python3
"""claudetest.py -- l'essai de Cortex avec le vrai Claude Code (docs/etude/SECOND-CERVEAU.md §14.4) : une séance
qui reçoit le briefing par le crochet, cherche dans la mémoire, propose une note. Aucun vrai fournisseur ni aucune
vraie clé : le modèle est tools/cortex/fakeclaude.py ; les mandataires pointent vers un port mort (rien ne sort).

    python3 -I tools/cortex/claudetest.py --cortex CHEMIN [--claude CHEMIN]          ici (Linux, Windows)
    python3 -I tools/cortex/claudetest.py --pc --claude CHEMIN [--cortex CHEMIN]     sous QEMU PC

Ici : une mémoire, des réglages de Cortex et un ~/.claude d'essai dans un dossier temporaire ; `cortex setup
claude-code` (le crochet, `claude mcp add`), puis `claude -p`. --claude : la commande claude (défaut : celle du PATH).

--pc : le disque d'essai de l'hôte Linux (tools/linux/exectest/run.sh : build/pc/sysroot, linuxhost, bash) avec
/bin/cortex (défaut build/pc/rust/tests/cortex : ARCH=x86_64 bash tools/cortex/build.sh), /bin/claude de
src/sys/linuxhost, /etc/cortex/mcp.json, et --claude en /devtools/claude-code/claude : le binaire de Linux
épinglé par le paquet claude-code (packages-pc.ini, fetch ; 2.1.330 : une autre version peut demander des fonctions
que linuxhost n'a pas). Avant : sh tools/linux/build.sh, ARCH=x86_64 sh tools/bash/build.sh.

Vérifié : le briefing (« Mémoire de l'utilisateur (Cortex) » et le résumé du projet) dans chaque requête au modèle,
les outils memory_* offerts (chargés par ToolSearch), le résultat de memory_search, la proposition dans « À relire »
signée claude-code. Sortie : « claudetest : RÉUSSI » ou les échecs.
"""
import argparse
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PROMPT = "cortex-essai : cherche dans ma mémoire"
TOOLS = "mcp__cortex__memory_search,mcp__cortex__memory_propose"
SUMMARY = "Le projet de l'essai de Claude Code."


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def put(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def memory(root, mem_path, proj_path):
    """La mémoire d'essai : une note de domaine, le résumé du projet (son dossier : proj_path)."""
    put(os.path.join(root, "mem", "domains", "wifi", "broadcom.md"),
        "---\ntitle: Puce Broadcom\ntags: [pi]\n---\nLe RTO perd les accusés.\n")
    put(os.path.join(root, "mem", "projects", "essai", "_summary.md"),
        f"---\ntype: summary\ntitle: Projet essai\npaths: [{json.dumps(proj_path)}]\n---\n{SUMMARY}\n")
    put(os.path.join(root, "home", "config.toml"),
        f"[[folder]]\nname = \"perso\"\npath = {json.dumps(mem_path)}\ninbox = true\n")


def start_fake(port, log, host="127.0.0.1", key=""):
    p = subprocess.Popen([sys.executable, "-I", os.path.join(ROOT, "tools", "cortex", "fakeclaude.py"), "--port", str(port),
                          "--host", host, "--log", log, "--find", SUMMARY] + (["--key", key] if key else []),
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(50):
        try:
            socket.create_connection(("127.0.0.1", port), 0.2).close()
            return p
        except OSError:
            time.sleep(0.1)
    p.kill()
    sys.exit("claudetest : fakeclaude ne démarre pas")


def check(log, review):
    """Les vérifications communes : le journal du faux modèle, « À relire »."""
    fails = []
    reqs = []
    if os.path.exists(log):
        with open(log, encoding="utf-8") as f:
            reqs = [json.loads(l) for l in f if l.strip()]
    session = [r for r in reqs if r.get("path") == "/v1/messages" and r.get("brief")]
    if not session:
        fails.append("aucune requête au modèle n'a le briefing (le crochet SessionStart)")
    elif not all(SUMMARY in r.get("found", []) for r in session):
        fails.append("le résumé du projet manque au briefing (le projet de la séance par son dossier)")
    answers = [r.get("answer") for r in reqs if r.get("path") == "/v1/messages"]
    for step in ("mcp__cortex__memory_search", "mcp__cortex__memory_propose"):
        if step not in answers:
            fails.append(f"le faux modèle n'a pas pu appeler {step} (outils offerts : {sorted({t for r in reqs for t in r.get('memory_tools', [])})})")
    found = [x for r in reqs for x in r.get("results", []) if "broadcom" in x]
    if not found:
        fails.append("memory_search n'a pas rendu la note perso:domains/wifi/broadcom.md")
    if "« Essai de Cortex » (claude-code)" not in review:
        fails.append(f"la proposition n'est pas dans « À relire » : {review.strip()!r}")
    return fails, reqs


def isolated_env(base, port, extra):
    """Un environnement sans rien de la machine : ~/.claude d'essai, le faux modèle, aucun mandataire vivant."""
    dead = "http://127.0.0.1:9"
    env = {
        "CLAUDE_CONFIG_DIR": os.path.join(base, "claude"), "CORTEX_HOME": os.path.join(base, "home"),
        "ANTHROPIC_BASE_URL": f"http://127.0.0.1:{port}", "ANTHROPIC_API_KEY": "sk-essai-factice",
        "CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC": "1", "DISABLE_AUTOUPDATER": "1",
        "HTTPS_PROXY": dead, "HTTP_PROXY": dead, "https_proxy": dead, "http_proxy": dead,
        "NO_PROXY": "127.0.0.1,localhost", "no_proxy": "127.0.0.1,localhost",
    }
    for k in ("PATH", "SYSTEMROOT", "SystemRoot", "TEMP", "TMP", "COMSPEC", "PATHEXT", "WINDIR", "APPDATA", "LOCALAPPDATA",
              "USERNAME", "ProgramFiles", "PROGRAMFILES", "CLAUDE_CODE_GIT_BASH_PATH"):
        if k in os.environ:
            env[k] = os.environ[k]
    env["HOME"] = base
    env["USERPROFILE"] = base
    env.update(extra)
    return env


def run_here(a):
    claude = a.claude or shutil.which("claude")
    if not claude:
        sys.exit("claudetest : claude introuvable (--claude)")
    base = tempfile.mkdtemp(prefix="cortex-claude-")
    proj = os.path.join(base, "proj")
    os.makedirs(proj)
    memory(base, os.path.join(base, "mem"), proj)
    port = free_port()
    log = os.path.join(base, "fake.log")
    fake = start_fake(port, log)
    # la commande claude d'abord dans le PATH (cortex setup lance « claude mcp add »)
    path = os.path.dirname(os.path.abspath(claude)) + os.pathsep + os.environ.get("PATH", "")
    env = isolated_env(base, port, {"PATH": path})
    try:
        r = subprocess.run([a.cortex, "setup", "claude-code"], cwd=proj, env=env, capture_output=True, text=True, timeout=120)
        print(r.stdout.strip(), r.stderr.strip())
        r = subprocess.run([claude, "-p", PROMPT, "--allowedTools", TOOLS], cwd=proj, env=env, stdin=subprocess.DEVNULL,
                           capture_output=True, text=True, timeout=300)
        print(f"claude -p : code {r.returncode} : {r.stdout.strip()[:300]} {r.stderr.strip()[:300]}")
        review = subprocess.run([a.cortex, "review", "--user"], env=env, capture_output=True, text=True, timeout=60).stdout
    finally:
        fake.kill()
    fails, reqs = check(log, review)
    print(f"{len(reqs)} requêtes au faux modèle ; À relire : {review.strip()}")
    if not a.keep:
        shutil.rmtree(base, ignore_errors=True)
    else:
        print(f"gardé : {base}")
    return fails


def run_pc(a):
    if not a.claude:
        sys.exit("claudetest --pc : --claude CHEMIN (le Claude Code de Linux épinglé par le paquet claude-code)")
    cortex = a.cortex or os.path.join(ROOT, "build", "pc", "rust", "tests", "cortex")
    for f, how in ((cortex, "ARCH=x86_64 bash tools/cortex/build.sh"), (os.path.join(ROOT, "build", "pc", "linux", "linuxhost"), "sh tools/linux/build.sh"),
                   (os.path.join(ROOT, "build", "pc", "bash", "bash"), "ARCH=x86_64 sh tools/bash/build.sh")):
        if not os.path.exists(f):
            sys.exit(f"claudetest --pc : {f} manque ({how})")
    work = os.path.join(ROOT, "build", "pc", "cortex", "claudetest")
    shutil.rmtree(work, ignore_errors=True)
    tree = os.path.join(work, "tree")
    memory(os.path.join(tree, "home", "cc"), "/home/cc/mem", "/home/cc/proj")
    os.makedirs(os.path.join(tree, "home", "cc", "proj"))
    os.makedirs(os.path.join(tree, "home", "cc", "claude"))
    os.makedirs(os.path.join(tree, "etc", "cortex"))
    shutil.copy(os.path.join(ROOT, "src", "apps", "cortex", "mcp.json"), os.path.join(tree, "etc", "cortex", "mcp.json"))
    os.makedirs(os.path.join(tree, "devtools", "claude-code"))
    dst = os.path.join(tree, "devtools", "claude-code", "claude")
    shutil.copy(a.claude, dst)
    os.chmod(dst, 0o755)
    port = free_port()
    log = os.path.join(work, "fake.log")
    fake = start_fake(port, log)
    env_line = ("export HOME=/home/cc CLAUDE_CONFIG_DIR=/home/cc/claude CORTEX_HOME=/home/cc/home "
                f"ANTHROPIC_BASE_URL=http://10.0.2.2:{port} ANTHROPIC_API_KEY=sk-essai-factice CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC=1")
    only = "|".join([
        "sleep:10", env_line, "cd /home/cc/proj",
        "@60 cortex setup claude-code",
        "@200 claude --version",
        f"@900 claude -p '{PROMPT}' --allowedTools {TOOLS} < /dev/null",
        "@60 cortex review --user",
    ])
    env = dict(os.environ, MEM="4G", EXTRA_MB="200", TREE=tree, ONLY=only,
               EXTRA_BIN=f"{cortex} src/sys/linuxhost/claude build/pc/bash/bash")
    try:
        subprocess.run(["sh", "tools/linux/exectest/run.sh"], cwd=ROOT, env=env, timeout=3000, capture_output=True)
    finally:
        fake.kill()
    with open(os.path.join(ROOT, "build", "pc", "linux", "exectest", "run", "run.txt"), encoding="utf-8", errors="replace") as f:
        out = f.read()
    shown = out[out.find("$ cortex setup"):] if "$ cortex setup" in out else out[-3000:]
    print("\n".join(l for l in shown.splitlines() if not l.startswith("korin:") and "Traceback" not in l)[:3000])
    review = out[out.rfind("$ cortex review"):] if "$ cortex review" in out else ""
    fails, reqs = check(log, review)
    print(f"{len(reqs)} requêtes au faux modèle")
    return fails


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--cortex", help="la commande cortex (ici : obligatoire)")
    p.add_argument("--claude", help="la commande claude")
    p.add_argument("--pc", action="store_true", help="sous QEMU PC")
    p.add_argument("--keep", action="store_true", help="garder le dossier d'essai (ici)")
    a = p.parse_args()
    a.cortex = os.path.abspath(a.cortex) if a.cortex else None
    a.claude = os.path.abspath(a.claude) if a.claude else None
    if not a.pc and not a.cortex:
        sys.exit("claudetest : --cortex CHEMIN")
    fails = run_pc(a) if a.pc else run_here(a)
    for f in fails:
        print("ÉCHEC :", f)
    print("claudetest :", "RÉUSSI" if not fails else f"{len(fails)} échec(s)")
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
