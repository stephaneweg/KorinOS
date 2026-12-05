#!/usr/bin/env python3
"""acptest.py -- l'essai de libacp avec Cortex, sur l'hôte Linux (docs/etude/SECOND-CERVEAU.md §14.4) : ce que Vibe
reçoit de libacp (src/lib/acp) à l'ouverture d'une séance, sans Vibe ni aucun fournisseur.

    python3 -I tools/cortex/acptest.py --cortex CHEMIN [--acp-python PYTHON] [--keep]

1. Une racine d'essai (ACP_SYS_ROOT) : RACINE/bin/cortex (--cortex, la commande de l'hôte), RACINE/res/agents/vibe/
   base.md et AGENTS.md ; une mémoire, ses réglages (CORTEX_HOME), un projet dont le dossier est celui de la séance.
2. acpdrive (tools/cortex/acpdrive.c, construit ici avec libacp par cc) : acp_home du profil Vibe, puis une séance
   ouverte avec le faux agent ACP ci-dessous (ce fichier, --agent) : sans « cortex setup vibe » (le serveur, pas de
   briefing), avec (les deux), avec KORIN_CORTEX=0 (rien).
3. Le faux agent, à la place de vibe-acp : à session/new, il lit les fichiers de KORIN_VIBE_BASE_PROMPT (le briefing
   doit y être, écrit par libacp avant la séance), prend le serveur « cortex » de mcpServers et le lance comme Vibe
   (stdio) : initialize, tools/list, memory_search, memory_propose. Il écrit ce qu'il a vu dans un rapport JSON.
4. Ici : le rapport vérifié, la proposition dans « À relire » signée vibe.
5. Avec --acp-python (un Python où le SDK anthropic est installé) : le vrai claude-acp (tools/claude/claude_acp), par
   acpdrive au profil claude, sur le faux modèle (fakeclaude.py, aucun fournisseur ni clé) : un tour « cortex-essai »
   (memory_search, puis memory_propose, accordé par acpdrive), sans puis avec « cortex setup claude-acp » (le
   briefing dans le prompt système, par CLAUDE_ACP_BRIEF), puis avec KORIN_CORTEX=0 (ni outils ni briefing).
Sortie : « acptest : RÉUSSI » ou les échecs.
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
SUMMARY = "Le projet de l'essai de Vibe."


def put(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)


# ---- le faux agent ACP (lancé par libacp : python3 acptest.py --agent RAPPORT) ----

def agent(report_path):
    report = {"env": {k: os.environ.get(k, "") for k in ("CORTEX_AGENT", "CORTEX_BRIEF_FILE", "KORIN_VIBE_BASE_PROMPT")}}

    def send(obj):
        sys.stdout.write(json.dumps(obj) + "\n")
        sys.stdout.flush()

    for line in sys.stdin:
        msg = json.loads(line)
        m, i, p = msg.get("method"), msg.get("id"), msg.get("params") or {}
        if m == "initialize":
            send({"jsonrpc": "2.0", "id": i, "result": {"protocolVersion": 1, "agentCapabilities": {"loadSession": True},
                                                         "agentInfo": {"name": "faux-vibe", "version": "0"}, "authMethods": []}})
        elif m == "session/new":
            report["cwd"] = p.get("cwd")
            report["mcpServers"] = p.get("mcpServers")
            # le prompt de base, comme le Vibe de Korin le lit (korin.patch, _korin_base_prompt)
            parts = []
            for f in os.environ.get("KORIN_VIBE_BASE_PROMPT", "").split(":"):
                try:
                    parts.append(open(f, encoding="utf-8").read())
                except OSError:
                    pass
            report["base_prompt"] = "\n\n".join(parts)
            report["mcp"] = run_mcp(next((s for s in p.get("mcpServers") or [] if s.get("name") == "cortex"), None), p.get("cwd"))
            with open(report_path, "w", encoding="utf-8") as f:
                json.dump(report, f, ensure_ascii=False, indent=1)
            send({"jsonrpc": "2.0", "id": i, "result": {"sessionId": "essai-1", "modes": {"currentModeId": "default", "availableModes": []}}})
        elif i is not None:
            send({"jsonrpc": "2.0", "id": i, "result": {}})


def run_mcp(server, cwd):
    """Le serveur MCP « cortex » lancé comme Vibe le lance : sa commande, ses arguments, le dossier de la séance."""
    if not server:
        return {"error": "pas de serveur cortex dans mcpServers"}
    env = dict(os.environ)
    for e in server.get("env") or []:
        env[e["name"]] = e["value"]
    proc = subprocess.Popen([server["command"], *server.get("args", [])], cwd=cwd, env=env, stdin=subprocess.PIPE,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    out = {}

    def call(n, method, params):
        proc.stdin.write(json.dumps({"jsonrpc": "2.0", "id": n, "method": method, "params": params}) + "\n")
        proc.stdin.flush()
        return json.loads(proc.stdout.readline())

    init = call(1, "initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "mcp", "version": "1"}})
    out["protocol"] = init.get("result", {}).get("protocolVersion")
    proc.stdin.write(json.dumps({"jsonrpc": "2.0", "method": "notifications/initialized"}) + "\n")
    out["tools"] = [t["name"] for t in call(2, "tools/list", {})["result"]["tools"]]
    r = call(3, "tools/call", {"name": "memory_search", "arguments": {"query": "accusés"}})
    out["search"] = r["result"]["content"][0]["text"]
    r = call(4, "tools/call", {"name": "memory_propose", "arguments": {"title": "Essai de Vibe", "body": "Vibe a trouvé la note.", "domains": ["essai"]}})
    out["propose"] = r["result"]["content"][0]["text"]
    proc.stdin.close()
    proc.wait(timeout=30)
    return out


# ---- claude-acp (le vrai) par libacp, sur le faux modèle ----

def claude_acp(python, base, proj, drive, env, cortex, fails):
    with socket.socket() as so:
        so.bind(("127.0.0.1", 0))
        port = so.getsockname()[1]
    flog = os.path.join(base, "fakeclaude.jsonl")
    fake = subprocess.Popen([sys.executable, "-I", os.path.join(ROOT, "tools", "cortex", "fakeclaude.py"), "--port", str(port),
                             "--log", flog], stderr=subprocess.DEVNULL)
    time.sleep(1)
    e = dict(env, ACPDRIVE_PROFILE="claude", ACPDRIVE_PROMPT="cortex-essai : cherche dans la mémoire",
             ACPDRIVE_LOG=os.path.join(base, "claude-acp.log"), PYTHONPATH=os.path.join(ROOT, "tools", "claude"),
             ANTHROPIC_API_KEY="sk-essai-factice", ANTHROPIC_BASE_URL=f"http://127.0.0.1:{port}",
             HTTPS_PROXY="http://127.0.0.1:9", HTTP_PROXY="http://127.0.0.1:9", NO_PROXY="127.0.0.1,localhost")
    for k in ("ANTHROPIC_AUTH_TOKEN", "CLAUDE_ACP_HOME", "https_proxy", "http_proxy"):
        e.pop(k, None)

    def turn(name, extra=None):
        before = sum(1 for _ in open(flog, encoding="utf-8")) if os.path.exists(flog) else 0
        r = subprocess.run([drive, proj, python, "-m", "claude_acp"], env=dict(e, **(extra or {})), capture_output=True,
                           text=True, timeout=300)
        reqs = []
        if os.path.exists(flog):
            with open(flog, encoding="utf-8") as f:
                reqs = [json.loads(l) for l in f][before:]
        reqs = [q for q in reqs if q.get("path", "").endswith("/v1/messages")]
        print(f"-- claude-acp, {name} :\n" + "\n".join(l for l in r.stdout.splitlines() if l.startswith(("tool:", "permission:", "text:", "turn_end", "CLAUDE_ACP_BRIEF", "error"))))
        if r.returncode != 0:
            fails.append(f"claude-acp ({name}) : code {r.returncode} {r.stdout.strip()[-300:]} {r.stderr.strip()[-300:]}")
        return r.stdout, reqs

    try:
        # sans « cortex setup claude-acp » : les outils (le serveur MCP de la séance), pas de briefing
        out, reqs = turn("sans setup")
        if not reqs or "cortex_memory_search" not in reqs[0].get("memory_tools", []):
            fails.append(f"claude-acp sans setup : pas d'outils cortex_* : {[q.get('memory_tools') for q in reqs]}")
        if any(q.get("system_brief") for q in reqs):
            fails.append("claude-acp sans « cortex setup claude-acp » : le briefing est quand même donné")
        if not any("perso:domains/wifi/broadcom.md" in r for q in reqs for r in q.get("results", [])):
            fails.append(f"claude-acp : memory_search n'a pas trouvé la note : {[q.get('results') for q in reqs]}")
        # avec : le briefing dans le prompt système, la proposition signée claude-acp
        subprocess.run([cortex, "setup", "claude-acp"], env=env, capture_output=True, text=True, check=True)
        out, reqs = turn("avec setup")
        if "CLAUDE_ACP_BRIEF=" + os.path.join(base, ".local", "claude-acp", "cortex-brief.md") not in out:
            fails.append(f"CLAUDE_ACP_BRIEF de libacp : {out[:400]!r}")
        if not reqs or not all(q.get("system_brief") for q in reqs):
            fails.append(f"claude-acp avec setup : le briefing n'est pas dans le prompt système : {[q.get('system_brief') for q in reqs]}")
        if not any(r.startswith("proposée") for q in reqs for r in q.get("results", [])):
            fails.append(f"claude-acp : memory_propose : {[q.get('results') for q in reqs]}")
        if "permission:" not in out:
            fails.append("claude-acp : memory_propose sans demande d'accord")
        review = subprocess.run([cortex, "review", "--user"], env=env, capture_output=True, text=True).stdout
        if "« Essai de Cortex » (claude-acp)" not in review:
            fails.append(f"À relire, claude-acp : {review.strip()!r}")
        # KORIN_CORTEX=0 : ni outils ni briefing
        out, reqs = turn("KORIN_CORTEX=0", {"KORIN_CORTEX": "0"})
        if any(q.get("memory_tools") or q.get("system_brief") for q in reqs):
            fails.append(f"claude-acp, KORIN_CORTEX=0 : {[(q.get('memory_tools'), q.get('system_brief')) for q in reqs]}")
    finally:
        fake.kill()


# ---- l'essai ----

def main():
    p = argparse.ArgumentParser()
    p.add_argument("--agent", help=argparse.SUPPRESS)
    p.add_argument("--cortex")
    p.add_argument("--acp-python", help="un Python avec le SDK anthropic : l'essai du vrai claude-acp")
    p.add_argument("--keep", action="store_true")
    a = p.parse_args()
    if a.agent:
        return agent(a.agent)
    if not a.cortex:
        sys.exit("acptest : --cortex CHEMIN")
    base = tempfile.mkdtemp(prefix="cortex-acp-")
    root = os.path.join(base, "racine")
    os.makedirs(os.path.join(root, "bin"))
    shutil.copy(os.path.abspath(a.cortex), os.path.join(root, "bin", "cortex"))
    put(os.path.join(root, "res", "agents", "vibe", "base.md"), "Tu es Vibe, sous Korin.\n")
    put(os.path.join(root, "res", "agents", "vibe", "AGENTS.md"), "# Korin\n")
    proj = os.path.join(base, "proj")
    os.makedirs(proj)
    mem = os.path.join(base, "mem")
    put(os.path.join(mem, "domains", "wifi", "broadcom.md"), "---\ntitle: Puce Broadcom\ntags: [pi]\n---\nLe RTO perd les accusés.\n")
    put(os.path.join(mem, "projects", "essai", "_summary.md"), f"---\ntype: summary\ntitle: Projet essai\npaths: [{json.dumps(proj)}]\n---\n{SUMMARY}\n")
    put(os.path.join(base, "home", "config.toml"), f"[[folder]]\nname = \"perso\"\npath = {json.dumps(mem)}\ninbox = true\n")
    drive = os.path.join(base, "acpdrive")
    L = os.path.join(ROOT, "src", "lib", "acp")
    cc = os.environ.get("CC", "cc")
    subprocess.run([cc, "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter", "-D_GNU_SOURCE", f"-DACP_SYS_ROOT=\"{root}\"",
                    f"-I{L}", os.path.join(L, "json.c"), os.path.join(L, "acp.c"), os.path.join(L, "home.c"),
                    os.path.join(ROOT, "tools", "cortex", "acpdrive.c"), "-o", drive], check=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("CORTEX", "KORIN_", "VIBE_"))}
    env.update(HOME=base, CORTEX_HOME=os.path.join(base, "home"))
    cortex = os.path.join(root, "bin", "cortex")
    fails = []

    def session(name, extra=None):
        rep = os.path.join(base, name)
        r = subprocess.run([drive, proj, sys.executable, "-I", os.path.abspath(__file__), "--agent", rep], env=dict(env, **(extra or {})),
                           capture_output=True, text=True, timeout=120)
        if r.returncode != 0:
            fails.append(f"acpdrive ({name}) : code {r.returncode} {r.stderr.strip()[:300]}")
        return r, (json.load(open(rep, encoding="utf-8")) if os.path.exists(rep) else {})

    # 1. Vibe pas choisi (cortex setup vibe pas fait) : le serveur MCP, pas le briefing
    _, r1 = session("report-sans.json")
    if not any(s.get("name") == "cortex" for s in r1.get("mcpServers") or []):
        fails.append(f"sans setup : pas de serveur cortex : {r1.get('mcpServers')}")
    if "Mémoire de l'utilisateur" in r1.get("base_prompt", ""):
        fails.append("sans « cortex setup vibe », le briefing est quand même donné")
    # 2. choisi : le briefing dans le prompt de base, le serveur, une recherche, une proposition
    subprocess.run([cortex, "setup", "vibe"], env=env, capture_output=True, text=True, check=True)
    r, rep = session("report.json")
    print(r.stdout.strip())
    servers = {s.get("name"): s for s in rep.get("mcpServers") or []}
    c = servers.get("cortex")
    if not c:
        fails.append(f"pas de serveur cortex dans mcpServers : {rep.get('mcpServers')}")
    elif c.get("command") != cortex or c.get("args") != ["mcp", "--agent", "vibe"]:
        fails.append(f"serveur cortex inattendu : {c}")
    env_seen = rep.get("env", {})
    if env_seen.get("CORTEX_AGENT") != "vibe":
        fails.append(f"CORTEX_AGENT de l'agent : {env_seen.get('CORTEX_AGENT')!r}")
    bp = rep.get("base_prompt", "")
    if not bp.startswith("Tu es Vibe") or "Mémoire de l'utilisateur (Cortex)" not in bp or SUMMARY not in bp:
        fails.append(f"le briefing n'est pas dans le prompt de base (KORIN_VIBE_BASE_PROMPT={env_seen.get('KORIN_VIBE_BASE_PROMPT')!r}) : {bp[:300]!r}")
    m = rep.get("mcp", {})
    if "perso:domains/wifi/broadcom.md" not in m.get("search", ""):
        fails.append(f"memory_search : {m}")
    if not m.get("propose", "").startswith("proposée"):
        fails.append(f"memory_propose : {m.get('propose')!r}")
    review = subprocess.run([cortex, "review", "--user"], env=env, capture_output=True, text=True).stdout
    if "« Essai de Vibe » (vibe)" not in review:
        fails.append(f"À relire : {review.strip()!r}")
    # 3. KORIN_CORTEX=0 : ni serveur ni briefing
    _, ro = session("report-off.json", {"KORIN_CORTEX": "0"})
    if any(s.get("name") == "cortex" for s in ro.get("mcpServers") or []) or "Cortex" in ro.get("base_prompt", "x Cortex"):
        fails.append(f"KORIN_CORTEX=0 : {ro.get('mcpServers')} {ro.get('base_prompt', '')[:200]!r}")
    if a.acp_python:
        claude_acp(a.acp_python, base, proj, drive, env, cortex, fails)
    print(f"À relire : {review.strip()}")
    for f in fails:
        print("ÉCHEC :", f)
    print("acptest :", "RÉUSSI" if not fails else f"{len(fails)} échec(s)")
    if a.keep:
        print(f"gardé : {base}")
    else:
        shutil.rmtree(base, ignore_errors=True)
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
