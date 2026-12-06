#!/usr/bin/env python3
"""sessiontest.py -- l'essai des séances de l'app de Cortex avec de vrais agents (docs/etude/SECOND-CERVEAU.md §14,
étape 7), sans aucun fournisseur ni aucune vraie clé : le faux modèle (tools/cortex/fakeclaude.py) répond à leur place.

    python3 -I tools/cortex/sessiontest.py --app CORTEX-APP --cortex CORTEX [--claude CLAUDE] [--acp-python PYTHON] [--no-openai] [--keep]
    python3 -I tools/cortex/sessiontest.py --pc --claude CLAUDE [--app MAIN] [--cortex CORTEX]     sous QEMU PC

Pour chaque agent donné, une séance par `cortex-app --drive` (la logique de l'interface : briefing, outils de la
mémoire, accords, « Clore ») dans un dossier temporaire : une mémoire d'essai (celle de claudetest.py), le projet dont
le dossier est celui de la séance, un ~/.claude et un HOME d'essai, aucun mandataire vivant.
  - Claude Code (--claude, sinon celui du PATH) : moteur stream-json ;
  - claude-acp (--acp-python : un Python où le SDK anthropic est installé ; tools/claude/claude_acp) : moteur ACP ;
  - l'agent intégré (étape 9 ; --no-openai pour s'en passer) : le faux modèle sur /v1/chat/completions, déclaré comme
    le fait « Nouvelle séance » (config.toml et .env du dossier agent des réglages de Cortex), une clé factice
    vérifiée par le faux modèle.
Le tour « cortex-essai » : memory_search (accordé sans demander), memory_propose, puis « Clore » : le faux modèle
propose deux notes (une sûre, une avec doute), la sûre va dans « À relire ». Vérifié : le briefing dans les requêtes
(prompt système), les outils de la mémoire, la note lue par la recherche, les propositions signées de l'agent, la
séance gardée (JSON) avec ses notes proposées.

--pc : la séance Claude Code sur Korin, sur le disque d'essai de l'hôte Linux (comme claudetest.py --pc) : l'app de
Korin (défaut build/pc/apps/sdroot/apps/cortex.app/main), /bin/cortex, /bin/claude de linuxhost, /etc/cortex/mcp.json
et --claude en /devtools/claude-code/claude (le binaire de Linux épinglé par le paquet claude-code). --tree DIR : un
arbre ajouté au disque ; s'il a bin/claude-acp (les paquets publiés python, vibe-data-1 et vibe-data-2 dépliés, puis
`ARCH=x86_64 DEST=DIR/devtools bash tools/claude/build.sh`, bin/claude-acp remonté dans DIR/bin), la séance de
claude-acp (moteur ACP) suit celle de Claude Code ; s'il a bin/vibe-acp, une séance de Vibe sur un point d'accès
compatible OpenAI (le faux fournisseur tools/vibe/fakellm.py, une clé factice) déclaré comme le fait « Nouvelle
séance » (config.toml et .env de ~/.local/vibe) et choisi par --model : la réponse du faux modèle, la clé reçue, le
briefing dans le prompt système.
Puis (Claude Code) une consolidation (`--drive claude-code DOSSIER --consolidate`, la consigne de « Consolider la
mémoire du projet… ») : la séance titrée « Consolidation de … », la recherche faite, la fusion proposée dans À relire.
Sortie : « sessiontest : RÉUSSI » ou les échecs.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools", "cortex"))
import claudetest as C  # noqa: E402

PROMPT = "cortex-essai : cherche dans la mémoire puis propose une note"


def run_session(app, agent, proj, env, fails):
    r = subprocess.run([app, "--drive", agent, proj, "--close", PROMPT], env=env, capture_output=True, text=True, timeout=600)
    out = r.stdout
    print(f"-- {agent} (code {r.returncode}) :\n{out.strip()}")
    if r.stderr.strip():
        print("   stderr : " + r.stderr.strip()[-1500:])
    check_out(agent, out, fails)
    if r.returncode != 0:
        fails.append(f"{agent} : code {r.returncode}")
    sid = next((l.split()[1] for l in out.splitlines() if l.startswith("séance ")), None)
    return sid, out


def check_out(agent, out, fails):
    need = [
        ("briefing", "briefing "),
        ("recherche faite", "memory_search [done] 1 résultat"),
        ("proposition faite", "memory_propose [done] dans À relire"),
        ("proposition de clôture (sûre)", "proposition : Essai de clôture de Cortex"),
        ("proposition de clôture (doute)", "Proposé avec doute."),
        ("une gardée", "gardées : 1"),
    ]
    for what, s in need:
        if s not in out:
            fails.append(f"{agent} : {what} absent ({s!r})")


def check_consolidate(out, fails):
    need = [
        ("consigne de consolidation", "> Range la mémoire du projet « Projet essai »"),
        ("recherche faite (consolidation)", "memory_search [done]"),
        ("fusion proposée", "memory_propose [done] dans À relire"),
        ("liste finale", "Proposé : 1 fusion"),
    ]
    for what, s in need:
        if s not in out:
            fails.append(f"consolidation : {what} absent ({s!r})")


def check_store(base, agent, sid, fails):
    path = os.path.join(base, "home", "sessions", f"{sid}.json")
    try:
        s = json.load(open(path, encoding="utf-8"))
    except (OSError, ValueError) as e:
        fails.append(f"{agent} : séance gardée illisible : {e}")
        return
    check_meta(agent, s["meta"], fails)
    # les propositions dans À relire, signées de l'agent
    inbox = os.path.join(base, "mem", "inbox")
    signed = []
    for f in sorted(os.listdir(inbox)) if os.path.isdir(inbox) else []:
        t = open(os.path.join(inbox, f), encoding="utf-8").read()
        if f"session: {sid}" in t or sid in t:
            signed.append((f, "author: " + agent in t or f"ai_author: {agent}" in t or agent in t))
    if len(signed) < 2:
        fails.append(f"{agent} : propositions de la séance dans inbox : {signed}")


def check_meta(agent, m, fails):
    titles = [p["title"] for p in m.get("proposed", [])]
    if "Essai de Cortex" not in titles or "Essai de clôture de Cortex" not in titles:
        fails.append(f"{agent} : notes proposées gardées : {titles}")
    if not m.get("closed"):
        fails.append(f"{agent} : séance non close")
    if not m.get("project", "").endswith("projects/essai/_summary.md"):
        fails.append(f"{agent} : projet {m.get('project')}")
    if not m.get("brief_parts"):
        fails.append(f"{agent} : parties du briefing absentes")


def check_log(agent, log, n0, fails):
    reqs = [json.loads(l) for l in open(log, encoding="utf-8")][n0:] if os.path.exists(log) else []
    msgs = [r for r in reqs if r.get("path") in ("/v1/messages", "/v1/chat/completions")]
    if agent == "openai" and (not msgs or not all(r.get("key_ok") for r in msgs)):
        fails.append(f"{agent} : la clé n'est pas arrivée au point d'accès ({[r.get('key_ok') for r in reqs]})")
    if not any(r.get("system_brief") for r in msgs):
        fails.append(f"{agent} : le briefing n'est dans aucune requête ({len(msgs)} requêtes)")
    if not any(r.get("memory_tools") for r in msgs):
        fails.append(f"{agent} : outils de la mémoire jamais offerts")
    print(f"   {len(msgs)} requêtes au faux modèle ; briefing dans le prompt système : "
          f"{sum(1 for r in msgs if r.get('system_brief'))}")


OPENAI_KEY = "cle-openai-factice"


def openai_endpoint(base, port):
    """Le point d'accès de l'agent intégré, comme l'écrit « Nouvelle séance » (cortex_agents::vibe::add_endpoint)."""
    home = os.path.join(base, "home", "agent")
    os.makedirs(home, exist_ok=True)
    with open(os.path.join(home, "config.toml"), "w", encoding="utf-8") as f:
        f.write(f"""[[providers]]
name = "local"
api_base = "http://127.0.0.1:{port}/v1"
api_key_env_var = "LOCAL_API_KEY"
api_style = "openai"
backend = "generic"

[[models]]
name = "essai-modele"
provider = "local"
alias = "essai-modele"
""")
    with open(os.path.join(home, ".env"), "w", encoding="utf-8") as f:
        f.write(f"LOCAL_API_KEY='{OPENAI_KEY}'\n")


VIBE_KEY = "cle-d-essai-factice"
VIBE_PROMPT = "bonjour Vibe"
# ce qu'écrit « Nouvelle séance » (cortex_agents::vibe::add_endpoint) ; l'alias préfixé (un autre fournisseur a déjà
# un modèle de ce nom)
VIBE_CONFIG = """[[providers]]
name = "essai"
api_base = "http://10.0.2.2:%d/v1"
api_key_env_var = "ESSAI_API_KEY"
api_style = "openai"
backend = "generic"

[[models]]
name = "fake-model"
provider = "essai"
alias = "essai/fake-model"
"""


def start_fakellm(port, log):
    p = subprocess.Popen([sys.executable, "-I", os.path.join(ROOT, "tools", "vibe", "fakellm.py"), "--port", str(port),
                          "--key", VIBE_KEY, "--models", "fake-model", "--log", log],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    import socket
    import time
    for _ in range(50):
        try:
            socket.create_connection(("127.0.0.1", port), 0.2).close()
            return p
        except OSError:
            time.sleep(0.1)
    p.kill()
    sys.exit("sessiontest : fakellm ne démarre pas")


def check_vibe(out, log, fails):
    cmd = "$ /apps/cortex.app/main --drive vibe "
    drive = out[out.find(cmd):] if cmd in out else ""
    drive = drive[:drive.find("\n$ ", 1)] if "\n$ " in drive else drive
    print("\n".join(l for l in drive.splitlines() if not l.startswith("korin:"))[:3000] or "-- vibe : rien")
    text = open(log, encoding="utf-8").read() if os.path.exists(log) else ""
    print("   fakellm :\n     " + "\n     ".join(l for l in text.splitlines() if "modèle" in l or "clé" in l)[:2000])
    if "Réponse du faux modèle fake-model" not in drive:
        fails.append("vibe : pas de réponse du faux modèle (point d'accès compatible OpenAI)")
    if "clé : bonne" not in text or "absente ou fausse" in text:
        fails.append("vibe : la clé n'est pas arrivée au point d'accès")
    if "briefing de Cortex" not in text:
        fails.append("vibe : le briefing n'est pas dans le prompt système")


def run_pc(a):
    """La séance Claude Code sur Korin (QEMU PC), comme claudetest.run_pc."""
    if not a.claude:
        sys.exit("sessiontest --pc : --claude CHEMIN (le Claude Code de Linux épinglé par le paquet claude-code)")
    app = a.app or os.path.join(ROOT, "build", "pc", "apps", "sdroot", "apps", "cortex.app", "main")
    cortex = a.cortex or os.path.join(ROOT, "build", "pc", "rust", "tests", "cortex")
    for f, how in ((app, "ARCH=x86_64 bash tools/cortex/build.sh"), (cortex, "ARCH=x86_64 bash tools/cortex/build.sh"),
                   (os.path.join(ROOT, "build", "pc", "linux", "linuxhost"), "sh tools/linux/build.sh"),
                   (os.path.join(ROOT, "build", "pc", "bash", "bash"), "ARCH=x86_64 sh tools/bash/build.sh")):
        if not os.path.exists(f):
            sys.exit(f"sessiontest --pc : {f} manque ({how})")
    work = os.path.join(ROOT, "build", "pc", "cortex", "sessiontest")
    shutil.rmtree(work, ignore_errors=True)
    tree = os.path.join(work, "tree")
    C.memory(os.path.join(tree, "home", "cc"), "/home/cc/mem", "/home/cc/proj")
    for d in ("proj", "claude"):
        os.makedirs(os.path.join(tree, "home", "cc", d))
    os.makedirs(os.path.join(tree, "etc", "cortex"))
    shutil.copy(os.path.join(ROOT, "src", "apps", "cortex", "mcp.json"), os.path.join(tree, "etc", "cortex", "mcp.json"))
    os.makedirs(os.path.join(tree, "devtools", "claude-code"))
    dst = os.path.join(tree, "devtools", "claude-code", "claude")
    shutil.copy(a.claude, dst)
    os.chmod(dst, 0o755)
    os.makedirs(os.path.join(tree, "apps", "cortex.app"))
    shutil.copy(app, os.path.join(tree, "apps", "cortex.app", "main"))
    for t in a.tree or []:
        shutil.copytree(t, tree, dirs_exist_ok=True)
    agents = ["claude-code"] + (["claude-acp"] if os.path.exists(os.path.join(tree, "bin", "claude-acp")) else [])
    vibe = os.path.exists(os.path.join(tree, "bin", "vibe-acp"))
    port = C.free_port()
    log = os.path.join(work, "fake.jsonl")
    fake = C.start_fake(port, log, key=OPENAI_KEY)
    llm = None
    llm_log = os.path.join(work, "fakellm.log")
    if vibe:
        lport = C.free_port()
        vh = os.path.join(tree, "home", "cc", ".local", "vibe")
        C.put(os.path.join(vh, "config.toml"), VIBE_CONFIG % lport)
        C.put(os.path.join(vh, ".env"), f"ESSAI_API_KEY='{VIBE_KEY}'\n")
        # le texte de base de Vibe sous Korin (tools/agents/home.py) : le briefing le suit dans le prompt système
        for f in ("base.md", "AGENTS.md"):
            C.put(os.path.join(tree, "res", "agents", "vibe", f), open(os.path.join(ROOT, "tools", "vibe", "home", f), encoding="utf-8").read())
        llm = start_fakellm(lport, llm_log)
    env_line = ("export HOME=/home/cc CLAUDE_CONFIG_DIR=/home/cc/claude CORTEX_HOME=/home/cc/home "
                f"ANTHROPIC_BASE_URL=http://10.0.2.2:{port} ANTHROPIC_API_KEY=sk-essai-factice CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC=1")
    only = ["sleep:10", env_line, "cd /home/cc/proj", "@200 claude --version"]
    for agent in agents:
        only.append(f"@1800 /apps/cortex.app/main --drive {agent} /home/cc/proj --close '{PROMPT}'")
    only.append("@1800 /apps/cortex.app/main --drive claude-code /home/cc/proj --consolidate")
    if vibe:
        only.append(f"@1800 /apps/cortex.app/main --drive vibe /home/cc/proj --model essai/fake-model '{VIBE_PROMPT}'")
    only += [
        "@300 bash -c 'for f in /home/cc/home/sessions/*.json; do echo STORE; cat $f; echo; echo ENDSTORE; done'",
        "@300 bash -c 'grep -l claude /home/cc/mem/inbox/*.md'",
    ]
    env = dict(os.environ, MEM="4G", EXTRA_MB="400", TREE=tree, ONLY="|".join(only),
               EXTRA_BIN=f"{cortex} src/sys/linuxhost/claude build/pc/bash/bash")
    try:
        r = subprocess.run(["sh", "tools/linux/exectest/run.sh"], cwd=ROOT, env=env, timeout=7200, capture_output=True, text=True)
    finally:
        fake.kill()
        if llm:
            llm.kill()
    if r.returncode != 0:
        sys.exit(f"sessiontest --pc : le disque d'essai (code {r.returncode}) : {r.stderr[-1500:]}")
    with open(os.path.join(ROOT, "build", "pc", "linux", "exectest", "run", "run.txt"), encoding="utf-8", errors="replace") as f:
        out = f.read()
    fails = []
    stores = {}
    for m in re.finditer(r"^STORE\s*$(.*?)^ENDSTORE", out, re.S | re.M):
        try:
            meta = json.loads(m.group(1).strip())["meta"]
            if not meta.get("title", "").startswith("Consolidation de "):
                stores[meta["agent"]] = meta
        except (ValueError, KeyError) as e:
            fails.append(f"séance gardée illisible : {e}")
    for agent in agents:
        cmd = f"$ /apps/cortex.app/main --drive {agent} "
        drive = out[out.find(cmd):] if cmd in out else ""
        drive = drive[:drive.find("\n$ ", 1)] if "\n$ " in drive else drive
        print("\n".join(l for l in drive.splitlines() if not l.startswith("korin:"))[:4000] or f"-- {agent} : rien")
        check_out(agent, drive, fails)
        if agent in stores:
            check_meta(agent, stores[agent], fails)
        else:
            fails.append(f"{agent} : pas de séance gardée")
    cmd = "$ /apps/cortex.app/main --drive claude-code /home/cc/proj --consolidate"
    drive = out[out.find(cmd):] if cmd in out else ""
    drive = drive[:drive.find("\n$ ", 1)] if "\n$ " in drive else drive
    print("\n".join(l for l in drive.splitlines() if not l.startswith("korin:"))[:3000] or "-- consolidation : rien")
    check_consolidate(drive, fails)
    if vibe:
        check_vibe(out, llm_log, fails)
    n = out.count("/home/cc/mem/inbox/2")
    if n < 2 * len(agents):
        fails.append(f"propositions signées dans /home/cc/mem/inbox : {n}")
    reqs = [json.loads(l) for l in open(log, encoding="utf-8")] if os.path.exists(log) else []
    msgs = [r for r in reqs if r.get("path") == "/v1/messages"]
    print(f"   {len(msgs)} requêtes au faux modèle ; briefing dans le prompt système : "
          f"{sum(1 for r in msgs if r.get('system_brief'))}")
    if sum(1 for r in msgs if r.get("system_brief")) < 2 * len(agents):
        fails.append("le briefing manque dans des requêtes")
    return fails


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--app", help="cortex-app (construit avec --features desktop ; --pc : l'app de Korin)")
    p.add_argument("--cortex", help="la commande cortex")
    p.add_argument("--pc", action="store_true", help="sous QEMU PC")
    p.add_argument("--tree", action="append", help="--pc : un arbre recopié à la racine du disque (les paquets de "
                   "Korin dépliés : python, vibe-data-1, vibe-data-2, et claude-acp par tools/claude/build.sh)")
    p.add_argument("--claude")
    p.add_argument("--acp-python")
    p.add_argument("--no-openai", action="store_true", help="sans l'agent intégré")
    p.add_argument("--keep", action="store_true")
    a = p.parse_args()
    if a.pc:
        fails = run_pc(a)
        if fails:
            print("sessiontest : ÉCHEC\n  - " + "\n  - ".join(fails))
            sys.exit(1)
        print("sessiontest : RÉUSSI")
        return
    if not a.app or not a.cortex:
        sys.exit("sessiontest : --app et --cortex")
    fails = []
    base = tempfile.mkdtemp(prefix="cortex-sessions-")
    proj = os.path.join(base, "proj")
    os.makedirs(proj)
    C.memory(base, os.path.join(base, "mem"), proj)
    port = C.free_port()
    log = os.path.join(base, "fake.jsonl")
    fake = C.start_fake(port, log, key=OPENAI_KEY)
    claude = a.claude or shutil.which("claude")
    extra = {"CORTEX_CLI": os.path.abspath(a.cortex)}
    if claude:
        extra["CORTEX_CLAUDE"] = claude
    if a.acp_python:
        wrapper = os.path.join(base, "bin", "claude-acp")
        os.makedirs(os.path.dirname(wrapper))
        with open(wrapper, "w") as f:
            f.write(f"#!/bin/sh\nexec {a.acp_python} -m claude_acp \"$@\"\n")
        os.chmod(wrapper, 0o755)
        extra["CORTEX_CLAUDE_ACP"] = wrapper
        extra["PYTHONPATH"] = os.path.join(ROOT, "tools", "claude")
    env = C.isolated_env(base, port, extra)
    try:
        agents = (["claude-code"] if claude else []) + (["claude-acp"] if a.acp_python else []) + ([] if a.no_openai else ["openai"])
        if not agents:
            sys.exit("sessiontest : ni claude (--claude), ni claude-acp (--acp-python), ni l'agent intégré")
        if "openai" in agents:
            openai_endpoint(base, port)
        for agent in agents:
            n0 = sum(1 for _ in open(log, encoding="utf-8")) if os.path.exists(log) else 0
            sid, _ = run_session(os.path.abspath(a.app), agent, proj, env, fails)
            check_log(agent, log, n0, fails)
            if sid:
                check_store(base, agent, sid, fails)
            else:
                fails.append(f"{agent} : pas de séance")
        if claude:
            r = subprocess.run([os.path.abspath(a.app), "--drive", "claude-code", proj, "--consolidate"], env=env,
                               capture_output=True, text=True, timeout=600)
            print(f"-- consolidation (code {r.returncode}) :\n{r.stdout.strip()}")
            check_consolidate(r.stdout, fails)
            sid = next((l.split()[1] for l in r.stdout.splitlines() if l.startswith("séance ")), None)
            meta = json.load(open(os.path.join(base, "home", "sessions", f"{sid}.json"), encoding="utf-8"))["meta"] if sid else {}
            if not meta.get("title", "").startswith("Consolidation de "):
                fails.append(f"consolidation : titre {meta.get('title')!r}")
    finally:
        fake.terminate()
        if not a.keep:
            shutil.rmtree(base, ignore_errors=True)
        else:
            print(f"gardé : {base}")
    if fails:
        print("sessiontest : ÉCHEC\n  - " + "\n  - ".join(fails))
        sys.exit(1)
    print("sessiontest : RÉUSSI")


if __name__ == "__main__":
    main()
