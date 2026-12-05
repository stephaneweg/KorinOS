#!/usr/bin/env python3
"""fakeclaude : un faux serveur de l'API Messages d'Anthropic, pour essayer Claude Code avec la mémoire (Cortex) sans
aucun vrai fournisseur ni aucune vraie clé (docs/etude/SECOND-CERVEAU.md §14.4).

    python3 -I tools/cortex/fakeclaude.py [--port 8098] [--host 127.0.0.1] [--log FICHIER] [--query MOTS]

Claude Code s'y branche par ANTHROPIC_BASE_URL=http://HOST:PORT et ANTHROPIC_API_KEY=n-importe-quoi (sous QEMU, la
machine invitée joint le PC en 10.0.2.2 : --host 0.0.0.0).

Le scénario, quand le premier message de l'utilisateur contient « cortex-essai » :
  0. si les outils MCP sont différés (Claude Code récent : ToolSearch), le modèle les charge par ToolSearch ;
  1. il appelle memory_search (query = --query) ;
  2. avec son résultat, il appelle memory_propose (une note « Essai de Cortex » qui cite le premier résultat) ;
  3. avec la réponse de la proposition, il conclut par un texte.
Quand il contient « c'est une consolidation » (la consigne « Consolider » de Cortex), même chemin, mais la proposition
est une fusion (« Consolidation : … », qui cite la note trouvée) et le texte final fait la liste de ce qui est proposé.
Quand le dernier message de l'utilisateur est la demande de clôture de l'app de Cortex (« La séance se termine »),
il répond par le bloc JSON de deux notes à garder (une sûre, une avec doute). Toute autre requête (titre de la
séance, vérifications) reçoit un court texte. count_tokens : un nombre fixe.

Le journal (--log, une ligne JSON par requête) dit pour chaque requête : le chemin, le modèle, les outils memory_*
offerts, si le briefing de Cortex (« Mémoire de l'utilisateur (Cortex) ») est dans le contexte, et le texte des
résultats d'outils, et lesquels des textes --find (répétable) y sont. Il n'écrit jamais les en-têtes d'authentification. Bibliothèque standard seule.
"""
import argparse
import http.server
import json
import sys
import threading

A = None
LOCK = threading.Lock()
BRIEF_MARK = "Mémoire de l'utilisateur (Cortex)"


def texts(content):
    """Tout le texte d'un contenu de message (chaîne ou blocs, résultats d'outils compris)."""
    if isinstance(content, str):
        return [content]
    out = []
    for b in content or []:
        if not isinstance(b, dict):
            continue
        if b.get("type") == "text":
            out.append(b.get("text", ""))
        elif b.get("type") == "tool_result":
            out.extend(texts(b.get("content")))
    return out


def tool_results(msg):
    """Les résultats d'outils d'un message : [(tool_use_id, texte, erreur)]."""
    res = []
    if isinstance(msg.get("content"), list):
        for b in msg["content"]:
            if isinstance(b, dict) and b.get("type") == "tool_result":
                res.append((b.get("tool_use_id", ""), "\n".join(texts(b.get("content"))), bool(b.get("is_error"))))
    return res


def tool_uses(messages):
    """L'outil appelé par chaque tool_use_id des réponses précédentes."""
    names = {}
    for m in messages:
        if m.get("role") == "assistant" and isinstance(m.get("content"), list):
            for b in m["content"]:
                if isinstance(b, dict) and b.get("type") == "tool_use":
                    names[b.get("id")] = b.get("name")
    return names


def decide(body):
    """La réponse du faux modèle : ("text", texte) ou ("tool", nom, entrée)."""
    tools = [t.get("name", "") for t in body.get("tools") or []]
    messages = body.get("messages") or []
    first = "\n".join(texts(messages[0].get("content"))) if messages else ""
    # les noms des outils : mcp__cortex__memory_search (Claude Code), cortex_memory_search (claude-acp, Vibe)
    search, propose = "mcp__cortex__memory_search", "mcp__cortex__memory_propose"
    if "cortex_memory_search" in tools:
        search, propose = "cortex_memory_search", "cortex_memory_propose"
    last = messages[-1] if messages else {}
    if last.get("role") == "user" and not tool_results(last) and "La séance se termine" in "\n".join(texts(last.get("content"))):
        notes = [
            {"title": "Essai de clôture de Cortex", "type": "decision", "body": "La clôture propose les notes à garder.",
             "projects": ["essai"], "tags": ["cortex"], "sure": True},
            {"title": "Une note douteuse", "type": "note", "body": "Peut-être utile.", "tags": ["essai"], "sure": False},
        ]
        return ("text", "Voici ce qui vaut d'être gardé :\n```json\n" + json.dumps(notes, ensure_ascii=False) + "\n```")
    consolidate = "c'est une consolidation" in first
    if "cortex-essai" not in first and not consolidate:
        return ("text", "ok")
    results = tool_results(messages[-1])
    called, text, err = "", "", False
    if results:
        tid, text, err = results[-1]
        called = tool_uses(messages).get(tid, "")
    # les outils MCP différés (Claude Code récent) : les charger par ToolSearch, comme un vrai modèle
    if search not in tools:
        if "ToolSearch" in tools and called != "ToolSearch" and search in json.dumps(messages, ensure_ascii=False):
            return ("tool", "ToolSearch", {"query": f"select:{search},{propose}", "max_results": 5})
        return ("text", "les outils de la mémoire ne sont pas offerts")
    if not results or called == "ToolSearch":
        return ("tool", search, {"query": A.query})
    if called == search:
        note = ""
        try:
            hits = json.loads(text)
            note = hits[0]["note"] if hits else ""
        except (ValueError, KeyError, TypeError, IndexError):
            pass
        if consolidate:
            return ("tool", propose, {
                "title": "Consolidation : fusion des notes d'essai",
                "body": f"Fusion proposée par la consolidation : garde le meilleur de {note or 'rien'}.",
                "domains": ["essai"], "tags": ["cortex"]})
        return ("tool", propose, {
            "title": "Essai de Cortex",
            "body": f"L'agent a cherché « {A.query} » dans la mémoire et trouvé {note or 'rien'}.",
            "domains": ["essai"], "tags": ["cortex"]})
    if consolidate:
        return ("text", "Proposé : 1 fusion (Consolidation : fusion des notes d'essai). Laissé : le reste, à jour.")
    return ("text", f"fini : {text.strip()[:200]}" + (" (erreur)" if err else ""))


def sse(handler, events):
    handler.send_response(200)
    handler.send_header("Content-Type", "text/event-stream")
    handler.send_header("Cache-Control", "no-cache")
    handler.send_header("Connection", "close")
    handler.end_headers()
    for name, data in events:
        handler.wfile.write(f"event: {name}\ndata: {json.dumps(data)}\n\n".encode())
    handler.wfile.flush()


def message(model, n, answer):
    if answer[0] == "tool":
        block = {"type": "tool_use", "id": f"toolu_essai_{n}", "name": answer[1], "input": answer[2]}
        stop = "tool_use"
    else:
        block = {"type": "text", "text": answer[1]}
        stop = "end_turn"
    return {"id": f"msg_essai_{n}", "type": "message", "role": "assistant", "model": model, "content": [block],
            "stop_reason": stop, "stop_sequence": None, "usage": {"input_tokens": 50, "output_tokens": 20}}


def stream_events(msg):
    head = dict(msg, content=[], stop_reason=None)
    ev = [("message_start", {"type": "message_start", "message": head})]
    b = msg["content"][0]
    if b["type"] == "tool_use":
        ev.append(("content_block_start", {"type": "content_block_start", "index": 0,
                                           "content_block": {"type": "tool_use", "id": b["id"], "name": b["name"], "input": {}}}))
        ev.append(("content_block_delta", {"type": "content_block_delta", "index": 0,
                                           "delta": {"type": "input_json_delta", "partial_json": json.dumps(b["input"])}}))
    else:
        ev.append(("content_block_start", {"type": "content_block_start", "index": 0, "content_block": {"type": "text", "text": ""}}))
        ev.append(("content_block_delta", {"type": "content_block_delta", "index": 0, "delta": {"type": "text_delta", "text": b["text"]}}))
    ev.append(("content_block_stop", {"type": "content_block_stop", "index": 0}))
    ev.append(("message_delta", {"type": "message_delta", "delta": {"stop_reason": msg["stop_reason"], "stop_sequence": None},
                                 "usage": {"output_tokens": 20}}))
    ev.append(("message_stop", {"type": "message_stop"}))
    return ev


COUNT = [0]


class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def reply(self, code, obj):
        data = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        self.log({"path": self.path, "method": "GET"})
        self.reply(200, {"data": [], "has_more": False})

    def do_HEAD(self):
        self.send_response(200)
        self.send_header("Content-Length", "0")
        self.end_headers()

    def do_POST(self):
        n = int(self.headers.get("Content-Length") or 0)
        raw = self.rfile.read(n)
        try:
            body = json.loads(raw or b"{}")
        except ValueError:
            body = {}
        path = self.path.split("?")[0]
        if path.endswith("/count_tokens"):
            self.log({"path": path})
            return self.reply(200, {"input_tokens": 1000})
        if not path.endswith("/v1/messages"):
            self.log({"path": path, "method": "POST"})
            return self.reply(404, {"type": "error", "error": {"type": "not_found_error", "message": path}})
        with LOCK:
            COUNT[0] += 1
            k = COUNT[0]
        everything = json.dumps(body, ensure_ascii=False)
        answer = decide(body)
        messages = body.get("messages") or []
        self.log({
            "n": k, "path": path, "model": body.get("model"), "stream": bool(body.get("stream")),
            "memory_tools": sorted(t.get("name", "") for t in body.get("tools") or [] if "memory_" in t.get("name", "")),
            "system_brief": BRIEF_MARK in json.dumps(body.get("system"), ensure_ascii=False),
            "tools": [t.get("name", "") for t in body.get("tools") or []], "deferred": sorted(t.get("name", "") for t in body.get("tools") or [] if t.get("defer_loading")),
            "mentions_cortex": "mcp__cortex" in everything,
            "brief": BRIEF_MARK in everything,
            "found": [s for s in A.find if s in everything],
            "results": [r[1][:400] for r in tool_results(messages[-1])] if messages else [],
            "answer": answer[1] if answer[0] == "tool" else "texte",
        })
        msg = message(body.get("model", "fake"), k, answer)
        if body.get("stream"):
            sse(self, stream_events(msg))
        else:
            self.reply(200, msg)

    def log(self, entry):
        if A.log:
            with LOCK, open(A.log, "a", encoding="utf-8") as f:
                f.write(json.dumps(entry, ensure_ascii=False) + "\n")


def main():
    global A
    p = argparse.ArgumentParser()
    p.add_argument("--port", type=int, default=8098)
    p.add_argument("--host", default="127.0.0.1")
    p.add_argument("--log")
    p.add_argument("--query", default="accusés")
    p.add_argument("--find", action="append", default=[], help="un texte dont le journal dit s'il est dans la requête")
    A = p.parse_args()
    srv = http.server.ThreadingHTTPServer((A.host, A.port), H)
    print(f"fakeclaude : http://{A.host}:{A.port}", file=sys.stderr, flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
