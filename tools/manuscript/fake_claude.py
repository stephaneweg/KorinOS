#!/usr/bin/env python3
# Un faux Claude Code pour le banc : le meme protocole (stream-json, outils MCP « sdk »), un scenario fixe par message.
import json, sys, time
def out(o): sys.stdout.write(json.dumps(o, ensure_ascii=False) + "\n"); sys.stdout.flush()
def read():
    l = sys.stdin.readline()
    if not l: sys.exit(0)
    return json.loads(l)
a = sys.argv
name = list(json.loads(a[a.index("--mcp-config") + 1])["mcpServers"])[0]
assert a[a.index("--tools") + 1] == "" and a[a.index("--allowedTools") + 1] == "mcp__%s__*" % name
n = 0
def rpc(method, params):
    global n
    n += 1
    out({"type": "control_request", "request_id": "r%d" % n, "request": {"subtype": "mcp_message", "server_name": name,
         "message": {"jsonrpc": "2.0", "id": n, "method": method, "params": params}}})
    r = read()
    assert r["type"] == "control_response" and r["response"]["request_id"] == "r%d" % n, r
    m = r["response"]["response"]["mcp_response"]
    assert m["id"] == n
    return m["result"]
def tool(t, **k):
    r = rpc("tools/call", {"name": t, "arguments": k})
    return r["content"][0]["text"], r.get("isError", False)
def say(t):
    out({"type": "stream_event", "event": {"type": "content_block_start"}})
    for i in range(0, len(t), 7):
        out({"type": "stream_event", "event": {"type": "content_block_delta", "delta": {"type": "text_delta", "text": t[i:i + 7]}}})
    out({"type": "assistant", "message": {"content": [{"type": "text", "text": t}]}})
r = read()
assert r["request"]["subtype"] == "initialize" and r["request"]["sdkMcpServers"] == [name]
rpc("initialize", {"protocolVersion": "2025-06-18"})
tools = rpc("tools/list", {})["tools"]
assert all(t["inputSchema"]["type"] == "object" and t["description"] for t in tools), tools
out({"type": "control_response", "response": {"subtype": "success", "request_id": "init", "response": {}}})
while True:
    m = read()
    if m["type"] != "user": continue
    p = m["message"]["content"][0]["text"]
    if "PANNE" in p: sys.stderr.write("plus de place\n"); sys.exit(3)
    if "LENT" in p:
        say("Je commence...")
        while read().get("request", {}).get("subtype") != "interrupt": pass
        out({"type": "result", "subtype": "error_during_execution", "is_error": True}); continue
    if "CONNEXION" in p: out({"type": "result", "subtype": "success", "is_error": True, "result": "Invalid API key"}); continue
    if p.startswith("[Entretien"):          # une question, une seule, et rien d'ecrit avant l'accord
        kind = p.split("]")[0]
        t, bad = tool("set_person", name="Bruno", role="frere"); assert bad == ("ranger" not in kind), t
        if "bilan" in kind: say("Bruno est le frere. Je rangerais cela dans sa fiche.")
        elif "ranger" in kind:
            t, bad = tool("insert_text", scene=1, text="Une phrase."); assert bad
            say("C'est range.")
        elif "SANS OUTIL" in p: say("Et pourquoi lui ?")
        else:
            t, bad = tool("ask_question", question="Que veut Bruno%s ?" % (" encore" if "Reponse :" in p else ""), choices=["La cle", "Partir", " "]); assert not bad, t
            t, bad = tool("ask_question", question="Et ensuite ?"); assert bad
    elif "<passage>" in p:                    # corriger le premier passage reference, puis une remarque
        q = p.split("<passage>\n")[1].split("\n</passage>")[0]
        sc = int(p.split("scene ")[1].split()[0])
        t, bad = tool("get_scene", scene=sc); assert not bad and q.split("\n")[0][:10] in t
        t, bad = tool("replace_text", scene=sc, old="ce passage n'existe pas", new="x"); assert bad
        t, bad = tool("replace_text", scene=sc, old=q, new=q.replace("gris", "verts") if "gris" in q else q + " Puis le silence."); assert not bad, t
        t, bad = tool("add_remark", scene=sc, quote="", text="La couleur des yeux change au chapitre 2."); assert not bad, t
        say("C'est corrigé : les yeux d'Élise sont **verts** dans ce passage. J'ai aussi laissé une remarque sur la scène.")
    else:
        t, bad = tool("get_outline"); assert not bad
        say("Le roman compte %d mots." % json.loads(t)["words"])
    out({"type": "result", "subtype": "success", "is_error": False, "result": ""})
